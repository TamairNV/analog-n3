/* test_cvbs.c - host tests with exact ground truth: a standard composite generator (525i / 625i half-line VBI)
 * at the levels measured on a real FPV link (sync 22 codes, burst + chroma at 0.6 x standard), optional FM noise
 * and 6 ms gap-fill holes, fed through a ring exactly as the daemon does.
 *   cc -O2 test_cvbs.c cvbs.c cvbs_sync.c cvbs_line.c cvbs_field.c -lm -o test_cvbs && ./test_cvbs */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "cvbs.h"
#include "cvbs_int.h"

#define RING (1u << 20)
static uint8_t ring[RING];
static int fails;
#define CHECK(c, ...) do { if (!(c)) { fails++; printf("  FAIL: " __VA_ARGS__); printf("\n"); } } while (0)

typedef struct {
    const cvbs_std_t *S;
    double fs, cnr_db, chroma_att;
    double hole_every_ms;          /* 0 = no holes */
    int    picture;                /* 0 bars/gradient/step, 1 moving bar */
    double long_hole_at_ms, long_hole_ms;   /* one long gap (radio or USB outage), 0 = none */
    double fade_every_ms, fade_ms, fade_cnr;   /* short deep fades (multipath in flight), 0 = none */
    double sync_codes, blank_codes;            /* 0 = 22 / -29; N3 radio: 50 / -34 (white near +127: wraps) */
    double zero_every_us;                      /* demod dead-zone runs of exact 0 (8..48 samples), 0 = none */
} gen_t;

static const float BARS[8][3] = { {.75f,.75f,.75f}, {.75f,.75f,0}, {0,.75f,.75f}, {0,.75f,0},
                                  {.75f,0,.75f}, {.75f,0,0}, {0,0,.75f}, {0,0,0} };
/* noise tests: bars clear of 0 and 1, so RGB clipping of the noise does not bias the measured colour */
static const float BARS_LOW[8][3] = { {.6f,.6f,.6f}, {.6f,.6f,.3f}, {.3f,.6f,.6f}, {.3f,.6f,.3f},
                                      {.6f,.3f,.6f}, {.6f,.3f,.3f}, {.3f,.3f,.6f}, {.3f,.3f,.3f} };
static const float (*bars)[3] = BARS;

/* reference picture at frame row fr (0 .. 2*rows-1), pixel x, field index f */
static void picture(const gen_t *g, int fr, int x, int f, float *y, float *u, float *v)
{
    int rows2 = 2 * g->S->active_rows;
    *u = *v = 0.0f;
    if (g->picture == 1) { *y = (x / 40 == f % 14 + 1) ? 0.9f : 0.1f; return; }   /* bar sweeping right, 40 px/field */
    if (g->picture == 3) { *y = 1.6f * (float)x / 640.0f; return; }             /* ramp 0 .. 160 IRE (over-bright camera) */
    if (g->picture == 2 && fr >= rows2 / 3 && x >= 320) {   /* OSD-like glyphs: white strokes, black outline, grey */
        const int cx = x % 12, cr = fr % 18;
        const int stroke = ((cx == 4 || cx == 5 || cx == 8 || cx == 9) && cr >= 3 && cr <= 14) ||
                           ((cr == 3 || cr == 4 || cr == 13 || cr == 14) && cx >= 4 && cx <= 9) || (cr == 8 && cx >= 4 && cx <= 9);
        int near = 0;
        for (int dy = -1; dy <= 1; dy++) for (int dx = -1; dx <= 1; dx++) {
            const int x2 = (cx + dx + 12) % 12, r2 = (cr + dy + 18) % 18;
            near |= ((x2 == 4 || x2 == 5 || x2 == 8 || x2 == 9) && r2 >= 3 && r2 <= 14) ||
                    ((r2 == 3 || r2 == 4 || r2 == 13 || r2 == 14) && x2 >= 4 && x2 <= 9) || (r2 == 8 && x2 >= 4 && x2 <= 9);
        }
        *y = stroke ? 0.95f : near ? 0.02f : 0.45f;
        return;
    }
    if (g->picture == 2 && fr >= rows2 / 3) {               /* textured orange (brick / grass-like): colour to keep */
        const unsigned hsh = (unsigned)(fr * 2654435761u) >> 28;
        *y = 0.55f + 0.2f * sinf(6.2831853f * ((float)x / 4.0f + (float)hsh / 16.0f));
        *u = -0.12f; *v = 0.16f;
        return;
    }
    if (fr < rows2 / 3) {
        const float *c = bars[x * 8 / 640];
        *y = 0.299f * c[0] + 0.587f * c[1] + 0.114f * c[2];
        *u = 0.492f * (c[2] - *y);
        *v = 0.877f * (c[0] - *y);
    } else if (x < 320) {
        *y = (fr & 1) ? 0.8f : 0.2f;                        /* odd frame rows bright: parity check */
    } else {
        *y = x < 480 ? 0.2f : 0.8f;                         /* step at x = 480: horizontal position */
    }
}

/* VBI pulse width (us) of half line h of the frame (0 = none); *vbi: no picture on this half line */
static double pulse(const gen_t *g, int h, int *vbi, int *field2)
{
    const int pal = g->S->id == CVBS_PAL;
    if (!pal) {
        *field2 = h >= 525 && h < 1049 - 0 ? (h >= 525) : 0;
        *field2 = h >= 525;
        if (h < 6 || (h >= 12 && h < 18) || (h >= 525 && h < 531) || (h >= 537 && h < 543)) { *vbi = 1; return 2.3; }
        if ((h >= 6 && h < 12) || (h >= 531 && h < 537)) { *vbi = 1; return 31.778 - 4.7; }
        *vbi = (h < 40) || (h >= 525 && h < 566);
    } else {
        *field2 = h >= 625 && h < 1245;
        if ((h >= 5 && h < 10) || (h >= 620 && h < 625) || (h >= 630 && h < 635) || h >= 1245) { *vbi = 1; return 2.35; }
        if (h < 5 || (h >= 625 && h < 630)) { *vbi = 1; return 32.0 - 4.7; }
        *vbi = (h < 44) || (h >= 620 && h < 670);
    }
    return (h & 1) ? 0.0 : 4.7;
}

/* composite at time t (s): blank 0, white 1 */
static float level(const gen_t *g, double t)
{
    const cvbs_std_t *S = g->S;
    const int pal = S->id == CVBS_PAL, nl = pal ? 625 : 525;
    const double TH = 1.0 / S->fh, hus = TH * 0.5e6;
    double hp = t / TH * 2.0;
    long hall = (long)floor(hp), frame = hall / (2 * nl);
    int h = (int)(hall - frame * 2 * nl);
    double u = (hp - hall) * hus;
    int vbi, f2;
    double w = pulse(g, h, &vbi, &f2);
    const double tip = -1.0 / S->span_ratio, e = 0.15;
    double low = 0.0;
    if (w > 0.0) {
        low = fmin((u + e / 2) / e, (w + e / 2 - u) / e);
        low = low < 0.0 ? 0.0 : (low > 1.0 ? 1.0 : low);
    }
    int vbn, f2n;
    if (pulse(g, (h + 1) % (2 * nl), &vbn, &f2n) > 0.0 && u > hus - e / 2) low = fmax(low, (u - (hus - e / 2)) / e);
    if (vbi) return (float)(low * tip);
    int line = h / 2 + 1;                                   /* frame line, 1-based */
    double ul = u + ((h & 1) ? hus : 0.0);
    double ph = 2.0 * M_PI * S->fsc * t;
    double sw = pal ? ((line & 1) ? 1.0 : -1.0) : 1.0;
    double a = g->chroma_att, lvl = 0.0;
    if (ul >= (pal ? 5.6 : 5.3) && ul < (pal ? 7.85 : 7.81)) {                 /* standard burst position */
        if (pal) lvl += a * S->burst_amp * (-sin(ph) + sw * cos(ph)) * M_SQRT1_2;
        else     lvl += a * -S->burst_amp * sin(ph);
    }
    int row = f2 ? line - (pal ? 336 : 284) : line - (pal ? 23 : 21);
    int par = f2;
    if (row >= 0 && row < S->active_rows && ul >= S->act_us0 && ul < S->act_us0 + S->act_us) {
        int x = (int)((ul - S->act_us0) / S->act_us * 640.0);
        float yy, uu, vv;
        picture(g, 2 * row + par, x, (int)(frame * 2 + f2), &yy, &uu, &vv);
        const double setup = pal ? 0.0 : 0.075;                   /* NTSC black at 7.5 IRE (setup), as cameras send */
        lvl += setup + (1.0 - setup) * (yy + a * (uu * sin(ph) + sw * vv * cos(ph)));
    }
    return (float)(lvl * (1.0 - low) + low * tip);
}

typedef struct { int fields, il, par_ok, par_seen; double conc;  int ahead; } run_t;

/* generate n samples, feed through ring + decoder; cb gets each closed field */
static run_t run(const gen_t *g, long n, void (*cb)(const cvbs_t *, int, void *), void *ctx)
{
    static int8_t sig[16 << 20];
    const double blank = g->blank_codes != 0 ? g->blank_codes : -29.0, sync = g->sync_codes > 0 ? g->sync_codes : 22.0,
                 gain = sync * g->S->span_ratio;
    double sig_n = g->cnr_db > 0 ? pow(10.0, -g->cnr_db / 20.0) / sqrt(2.0) : 0.0, phase = 0, pi_ = 1, pq_ = 0;
    unsigned seed = 12345;
    for (long k = 0; k < n; k++) {
        double code = blank + gain * level(g, 3e-3 + k / g->fs);
        if (sig_n > 0.0) {
            double sn = sig_n;
            if (g->fade_every_ms > 0) {
                double tf = fmod(k / g->fs * 1e3 + 11.0, g->fade_every_ms);
                if (tf < g->fade_ms) sn = pow(10.0, -g->fade_cnr / 20.0) / sqrt(2.0);
            }
            phase += M_PI * code / 127.0;
            double gn1, gn2;
            seed = seed * 1103515245u + 12345u; double r1 = ((seed >> 8) & 0xffffff) / 16777216.0 + 1e-9;
            seed = seed * 1103515245u + 12345u; double r2 = ((seed >> 8) & 0xffffff) / 16777216.0;
            gn1 = sqrt(-2 * log(r1)) * cos(2 * M_PI * r2); gn2 = sqrt(-2 * log(r1)) * sin(2 * M_PI * r2);
            double i = cos(phase) + sn * gn1, q = sin(phase) + sn * gn2;
            code = atan2(q * pi_ - i * pq_, i * pi_ + q * pq_) * 127.0 / M_PI;
            pi_ = i; pq_ = q;
        }
        long c = lround(code);
        if (g->zero_every_us > 0) {
            static long zr = 0, znext = 0;
            if (k == 0) { zr = 0; znext = (long)(g->zero_every_us * 1e-6 * g->fs); }
            if (zr > 0) { zr--; c = 0; }
            else if (k >= znext) {
                seed = seed * 1103515245u + 12345u;
                zr = 8 + (long)((seed >> 16) % 41u);
                znext = k + (long)(g->zero_every_us * 1e-6 * g->fs * (0.5 + ((seed >> 8) & 255) / 256.0));
                c = 0;
            }
        }
        if (g->sync_codes > 0) sig[k] = (int8_t)(uint8_t)(c & 255);   /* FM phase: wraps like the radio */
        else sig[k] = (int8_t)(c < -127 ? -127 : (c > 127 ? 127 : c));
    }
    cvbs_t *d = calloc(1, cvbs_sizeof());
    cvbs_cfg_t cfg = { (uint32_t)g->fs, CVBS_AUTO, CVBS_MODE_COLOR, CVBS_DEINT_BOB, 0, 1, 0 };
    cfg.sat_pct = 100;                   /* measure against the standard level */
    cvbs_init(d, &cfg);
    cvbs_span_t holes[64];
    int nh = 0;
    if (g->hole_every_ms > 0) {
        for (double t = 7.3e-3; t * g->fs + 0.006 * g->fs < n && nh < 64; t += g->hole_every_ms * 1e-3 * (0.8 + 0.4 * (nh % 3) / 2.0)) {
            holes[nh].s = (uint64_t)(t * g->fs); holes[nh].e = holes[nh].s + (uint64_t)(0.006 * g->fs); nh++;
        }
    }
    if (g->long_hole_ms > 0 && nh < 64) {          /* tests use it alone: the list stays sorted */
        holes[nh].s = (uint64_t)(g->long_hole_at_ms * 1e-3 * g->fs);
        holes[nh].e = holes[nh].s + (uint64_t)(g->long_hole_ms * 1e-3 * g->fs);
        nh++;
    }
    cvbs_view_t v = { ring, RING - 1, 0, 0, holes, 0 };
    run_t r = {0};
    int last_par = -1;
    for (long off = 0; off < n; off += 16384) {
        long m = n - off < 16384 ? n - off : 16384;
        uint8_t fill = (uint8_t)cvbs_fill_byte(d);
        for (long i = 0; i < m; i++) {
            uint64_t p = (uint64_t)(off + i);
            uint8_t b = (uint8_t)sig[off + i];
            for (int k = 0; k < nh; k++) if (p >= holes[k].s && p < holes[k].e) { b = fill; break; }
            ring[p & (RING - 1)] = b;
        }
        v.wr = (uint64_t)(off + m);
        v.n_holes = 0;
        for (int k = 0; k < nh; k++) if (holes[k].s < v.wr) v.n_holes = k + 1;
        for (int it = 0; it < 64 && cvbs_need(d) <= v.wr; it++) {
            cvbs_out_t o;
            cvbs_step(d, &v, &o);
            if (cvbs_need(d) > v.wr + (uint64_t)(g->fs / 4)) r.ahead++;   /* the daemon's "[desync]" condition */
            if (o.field_done) {
                int rows, par;
                cvbs_field(d, &rows, &par);
                r.fields++;
                if (last_par >= 0) { r.par_seen++; r.par_ok += par != last_par; }
                last_par = par;
                if (cb) cb(d, r.fields, ctx);
            }
            if (o.rows_to == o.rows_from && !o.field_done) break;
        }
    }
    r.il = cvbs_stats(d)->interlaced;
    r.conc = r.fields ? (double)cvbs_stats(d)->rows_concealed / (r.fields * g->S->active_rows) : 0.0;
    free(d);
    return r;
}

/* ---------------------------------------------------------------- checks on each field */

typedef struct { const gen_t *g; int checked; double bar_err, grad_err, step_x; int nstep; double cgain, chue; int nc; double js, jss; int jn, jtorn; double gs, gss; int gn; double osd_c; int osd_n; double tex_c; int tex_n; } chk_t;

typedef struct { long n, dark; double sum_hi; long nhi; double sat; } bright_ctx_t;
static void bright_cb(const cvbs_t *d, int idx, void *ctx)
{
    bright_ctx_t *b = (bright_ctx_t *)ctx;
    if (idx < 6) return;
    int rows, par;
    const uint32_t *fb = cvbs_field(d, &rows, &par);
    for (int y = 10; y < rows - 10; y++)
        for (int x = 500; x < 620; x++) {          /* ramp 125 .. 155 IRE */
            uint32_t p = fb[y * 640 + x];
            int Y = (int)(0.299 * (p >> 16 & 255) + 0.587 * (p >> 8 & 255) + 0.114 * (p & 255));
            b->n++; b->dark += Y < 180; b->sum_hi += Y; b->nhi++;
            {   /* false colour (the wrap's chroma-band garbage read as colour: magenta blotches in the DVR) */
                const double r = (p >> 16 & 255), gg = (p >> 8 & 255), bb = (p & 255);
                const double mx = r > gg ? (r > bb ? r : bb) : (gg > bb ? gg : bb), mn = r < gg ? (r < bb ? r : bb) : (gg < bb ? gg : bb);
                b->sat += (mx - mn) / 255.0;
            }
        }
}

typedef struct { uint8_t (*ref)[640 * 300]; int mode; double snow, err; long n; } fade_ctx_t;
static void fade_cb(const cvbs_t *d, int idx, void *ctx)
{
    fade_ctx_t *f = (fade_ctx_t *)ctx;
    if (idx < 6) return;
    int rows, par;
    const uint32_t *fb = cvbs_field(d, &rows, &par);
    if (rows > 300) rows = 300;
    for (int y = 4; y < rows - 4; y++)
        for (int x = 16; x < 624; x++) {
            uint32_t p = fb[y * 640 + x];
            int Y = (int)(0.299 * (p >> 16 & 255) + 0.587 * (p >> 8 & 255) + 0.114 * (p & 255));
            if (f->mode == 0) { f->ref[par & 1][y * 640 + x] = (uint8_t)Y; continue; }
            int e = abs(Y - f->ref[par & 1][y * 640 + x]);
            f->snow += e > 40; f->err += e; f->n++;
        }
}

static void px(uint32_t p, float *r, float *gg, float *b) { *r = (p >> 16 & 255) / 255.0f; *gg = (p >> 8 & 255) / 255.0f; *b = (p & 255) / 255.0f; }

static int g_verbose;
static void check_field(const cvbs_t *d, int idx, void *ctx)
{
    chk_t *c = (chk_t *)ctx;
    if (idx < (c->g->hole_every_ms > 0 ? 8 : 4)) return;     /* settle (ACC, levels; 4-field concealment history) */
    int rows, par;
    const uint32_t *fb = cvbs_field(d, &rows, &par);
    c->checked++;
    if (g_verbose && idx == 6) {
        for (int b = 0; b < 8; b++) {
            float r, gg, bb; px(fb[20 * 640 + b * 80 + 40], &r, &gg, &bb);
            printf("    bar %d got %.2f %.2f %.2f want %.2f %.2f %.2f\n", b, r, gg, bb, bars[b][0], bars[b][1], bars[b][2]);
        }
        for (int y = rows / 3 + 6; y < rows; y += 30) {
            float r, gg, bb; px(fb[y * 640 + 160], &r, &gg, &bb);
            printf("    row %3d par %d Y %.3f want %.3f\n", y, par, 0.299f * r + 0.587f * gg + 0.114f * bb, 0.1f + 0.8f * (float)(2 * y + par) / (float)(2 * rows));
        }
        const cvbs_stats_t *st = cvbs_stats(d);
        printf("    sync %.2f blank %.2f burst %.2f L %.3f\n", st->sync_h, st->blank, st->burst, st->line_len);
    }
    for (int b = 0; b < 8; b++) {                           /* bar centres, rows 10..30 */
        float er = 0;
        for (int y = 10; y < 30; y++) {
            float r, gg, bb;
            px(fb[y * 640 + b * 80 + 40], &r, &gg, &bb);
            er += fabsf(r - bars[b][0]) + fabsf(gg - bars[b][1]) + fabsf(bb - bars[b][2]);
        }
        er /= 20 * 3;
        if (er > c->bar_err) c->bar_err = er;
    }
    for (int y = rows / 3 + 6; y < rows - 4; y += 7) {      /* frame row 2y + par: dark if even, bright if odd */
        float acc = 0;
        for (int x = 120; x < 200; x++) { float r, gg, bb; px(fb[y * 640 + x], &r, &gg, &bb); acc += 0.299f * r + 0.587f * gg + 0.114f * bb; }
        float want = par ? 0.8f : 0.2f, e = fabsf(acc / 80 - want);
        if (e > c->grad_err) c->grad_err = e;
        if (g_verbose > 1 && e > 0.3f) printf("    field %d par %d row %d pattern %.2f (want %.2f) cuts %u\n", idx, par, y, acc / 80, want, cvbs_stats(d)->cuts);
    }
    {   /* chroma: decoded U/V of the 6 coloured bars vs truth -> gain and hue error (least squares, complex) */
        double nr = 0, ni = 0, dd = 0;
        for (int b = 1; b < 7; b++) {
            float y0 = 0.299f * bars[b][0] + 0.587f * bars[b][1] + 0.114f * bars[b][2];
            double tu = 0.492 * (bars[b][2] - y0), tv = 0.877 * (bars[b][0] - y0), du = 0, dv = 0;
            for (int x = b * 80 + 30; x < b * 80 + 50; x++) {
                float r, gg, bb; px(fb[20 * 640 + x], &r, &gg, &bb);
                float yy = 0.299f * r + 0.587f * gg + 0.114f * bb;
                du += 0.492 * (bb - yy) / 20; dv += 0.877 * (r - yy) / 20;
            }
            nr += du * tu + dv * tv; ni += dv * tu - du * tv; dd += tu * tu + tv * tv;
        }
        c->cgain += sqrt(nr * nr + ni * ni) / dd; c->chue += atan2(ni, nr) * 180 / M_PI; c->nc++;
    }
    if (c->g->picture == 2) {   /* false colour on the OSD glyph area (should be 0) */
        for (int yy = rows / 3 + 5; yy < rows - 5; yy++)
            for (int x = 330; x < 630; x++) {
                float r, gg, bb; px(fb[yy * 640 + x], &r, &gg, &bb);
                float Y = 0.299f * r + 0.587f * gg + 0.114f * bb, U = 0.492f * (bb - Y), V = 0.877f * (r - Y);
                c->osd_c += sqrt(U * U + V * V); c->osd_n++;
            }
        for (int yy = rows / 3 + 5; yy < rows - 5; yy++)
            for (int x = 20; x < 300; x++) {
                float r, gg, bb; px(fb[yy * 640 + x], &r, &gg, &bb);
                float Y = 0.299f * r + 0.587f * gg + 0.114f * bb, U = 0.492f * (bb - Y), V = 0.877f * (r - Y);
                c->tex_c += sqrt(U * U + V * V) / 0.2f; c->tex_n++;   /* truth |UV| = 0.2 */
            }
    }
    {   /* grid timing error at the newest fit point vs the generator's true line start (sweep) */
        const double Lsec = 1.0 / c->g->S->fh, tsec = d->ga / c->g->fs + 3e-3;
        double ph = fmod(tsec, Lsec) / Lsec;
        if (ph > 0.5) ph -= 1.0;
        const double e = ph * Lsec * c->g->fs;   /* samples */
        c->gs += e; c->gss += e * e; c->gn++;
    }
    for (int y0 = rows / 3 + 3; y0 + 32 <= rows - 3; y0 += 32) {   /* step position per 8-row block (area estimate):
                                                                  * per-row pixel noise averages out, timing errors
                                                                  * of the grid (strip-wise) stay */
        double area = 0;
        for (int yy = y0; yy < y0 + 32; yy++)
            for (int x = 440; x < 520; x++) { float r, gg, bb; px(fb[yy * 640 + x], &r, &gg, &bb); area += (gg - 0.2) / 0.6; }
        double pos = 520.0 - area / 32.0, e = pos - 480.0;
        c->js += e; c->jss += e * e; c->jn++; c->jtorn += fabs(e) > 1.0;
    }
    int y = rows - 10;                                      /* 50 % crossing of the step */
    for (int x = 440; x < 520; x++) {
        float r0, g0, b0, r1, g1, b1;
        px(fb[y * 640 + x], &r0, &g0, &b0);
        px(fb[y * 640 + x + 1], &r1, &g1, &b1);
        if (g0 < 0.5f && g1 >= 0.5f) { c->step_x += x + (0.5f - g0) / (g1 - g0) + 0.5f; c->nstep++; break; }
    }
}

static void test_standard(const char *name, const cvbs_std_t *S, double cnr, double holes)
{
    bars = cnr > 0 ? BARS_LOW : BARS;
    gen_t g = { S, 15.36e6, cnr, 0.6, holes, 0 };
    chk_t c = { &g, 0, 0, 0, 0, 0, 0, 0, 0 };
    run_t r = run(&g, (long)(0.25 * 15.36e6), check_field, &c);
    double sx = c.nstep ? c.step_x / c.nstep : -1;
    printf("%-22s fields %2d il %d par %d/%d conc %4.1f%%  bars %.3f  chroma gain %.3f hue %+5.1f deg  parity-rows %.3f  step x %.2f\n",
           name, r.fields, r.il, r.par_ok, r.par_seen, 100 * r.conc, c.bar_err, c.nc ? c.cgain / c.nc : 0, c.nc ? c.chue / c.nc : 0, c.grad_err, sx);
    double want_fields = 0.25 * (S->id == CVBS_PAL ? 50.0 : 59.94);
    CHECK(r.fields >= want_fields - 4, "%s: %d fields (want ~%.0f)", name, r.fields, want_fields);
    CHECK(r.il == 1 && r.par_ok == r.par_seen, "%s: interlace/parity", name);
    CHECK(c.bar_err < (cnr > 0 ? 0.15 : 0.04), "%s: colour bars off by %.3f", name, c.bar_err);   /* noise: RGB clipping bias */
    CHECK(c.grad_err < 0.12, "%s: frame-row parity pattern off by %.3f", name, c.grad_err);
    CHECK(c.nc && fabs(c.cgain / c.nc - 1.0) < (cnr > 0 ? 0.12 : 0.04) && fabs(c.chue / c.nc) < 3.0, "%s: chroma gain %.3f hue %.1f", name, c.cgain / c.nc, c.chue / c.nc);
    CHECK(fabs(sx - 480.0) < 1.0, "%s: horizontal step at %.2f (want 480)", name, sx);
}

/* moving bar + holes: concealed rows must follow the motion (newest field), never a black band */
typedef struct { int checked; double worst; } mv_t;
static void check_motion(const cvbs_t *d, int idx, void *ctx)
{
    mv_t *m = (mv_t *)ctx;
    if (idx < 6) return;
    int rows, par;
    const uint32_t *fb = cvbs_field(d, &rows, &par);
    int f = idx - 1;                                         /* not exact: compare row profiles instead */
    (void)f;
    double worst = 0;
    for (int y = 0; y < rows; y += 3) {                      /* every row has the bar somewhere: one bright run */
        int bright = 0;
        for (int x = 0; x < 640; x++) bright += ((fb[y * 640 + x] >> 8) & 255) > 128;
        double e = fabs(bright - 40.0) / 40.0;
        if (e > worst) worst = e;
    }
    if (worst > m->worst) {
        m->worst = worst;
        FILE *f = fopen("/private/tmp/claude-501/s/009525546031/scratchpad/motion_worst.ppm", "wb");
        if (f) {
            fprintf(f, "P6 640 %d 255\n", rows);
            for (int i = 0; i < 640 * rows; i++) { uint8_t c3[3] = { fb[i] >> 16, fb[i] >> 8, fb[i] }; fwrite(c3, 1, 3, f); }
            fclose(f);
        }
        if (g_verbose) printf("    motion worst %.2f at field %d\n", worst, idx);
    }
    m->checked++;
}

/* long gap: fields wholly inside it may repeat the last picture for at most 2 fields, then go dark (a frozen
 * picture during an outage looks like live video to the pilot) */
typedef struct { uint32_t conc_prev; int full, held; } fz_t;
static void check_freeze(const cvbs_t *d, int idx, void *ctx)
{
    fz_t *z = (fz_t *)ctx;
    int rows, par;
    const uint32_t *fb = cvbs_field(d, &rows, &par);
    const uint32_t conc = cvbs_stats(d)->rows_concealed, dc = conc - z->conc_prev;
    z->conc_prev = conc;
    if (idx < 4 || (int)dc < rows) return;                   /* only fields with every row concealed */
    long bright = 0;
    for (int i = 0; i < 640 * rows; i++) bright += ((fb[i] >> 8) & 255) > 128;
    z->full++;
    z->held += bright > 640L * rows / 40;                    /* the bar (40 of 640 px) still on screen */
    if (g_verbose) printf("    field %d all concealed, bright %ld\n", idx, bright);
}

int main(int argc, char **argv)
{
    if (argc > 1 && !strcmp(argv[1], "sweep")) {           /* weak-signal sweep at the N3's 10.24 MSPS: lock and line jitter */
        const double cn[] = { 20, 16, 13, 11, 10, 9, 8, 7 };
        for (int i = 0; i < 8; i++) {
            gen_t g = { &CVBS_STD_NTSC_M, 10.24e6, cn[i], 0.6, 0, 0 };
            chk_t c = { &g, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 };
            run_t r = run(&g, (long)(0.5 * 10.24e6), check_field, &c);
            double m = c.jn ? c.js / c.jn : 0, sd = c.jn ? sqrt(c.jss / c.jn - m * m) : 0;
            double gm = c.gn ? c.gs / c.gn : 0, gsd = c.gn ? sqrt(c.gss / c.gn - gm * gm) : 0;
            printf("CNR %4.1f dB  fields %2d conc %5.1f%%  step rms %5.2f px  grid rms %5.2f px (%d)\n",
                   cn[i], r.fields, 100 * r.conc, sd, gsd * 640.0 / (52.6e-6 * g.fs), c.gn);
        }
        return 0;
    }
    if (argc > 1 && !strcmp(argv[1], "bright")) {          /* white past +127 on the N3's FM scale */
        const double cn[] = { 0, 30, 22 };
        int bad = 0;
        for (int i = 0; i < 3; i++) {
            gen_t g = { &CVBS_STD_NTSC_M, 10.24e6, cn[i], 0.6, 0, 3 };
            g.sync_codes = 50; g.blank_codes = -34;
            static bright_ctx_t bc; bc.n = bc.dark = 0; bc.sum_hi = 0; bc.nhi = 0; bc.sat = 0;
            run_t r = run(&g, (long)(0.4 * 10.24e6), bright_cb, &bc);
            printf("CNR %4.1f fields %2d: >100 IRE area: dark garbage %.3f%%, mean Y %.1f, false colour %.3f\n", cn[i], r.fields,
                   bc.n ? 100.0 * bc.dark / bc.n : 0, bc.nhi ? bc.sum_hi / bc.nhi : 0, bc.n ? bc.sat / bc.n : 0);
            bad += bc.n && bc.dark * 100 > bc.n;
        }
        return bad != 0;
    }
    if (argc > 1 && !strcmp(argv[1], "dropout")) {         /* long fades to nothing: re-lock attempts on noise */
        int bad = 0;
        for (int i = 0; i < 12; i++) {
            static const double fe[12] = { 300, 370, 440, 510, 97, 131, 53, 77, 211, 41, 160, 29 };
            static const double fm[12] = { 60, 100, 140, 180, 9, 14, 6, 11, 25, 5, 40, 3 };
            static const double fc[12] = { -6, -6, -6, -6, 2, 3, 1, 4, 2.5, 0, 3.5, 1.5 };
            gen_t g = { &CVBS_STD_NTSC_M, 10.24e6, 22, 0.6, 0, 0, 0, 0, fe[i], fm[i], fc[i] };
            run_t r = run(&g, (long)(1.4 * 10.24e6), NULL, NULL);
            printf("fades %3.0f ms every %3.0f ms at %4.1f dB: fields %3d desync-ahead %d\n", g.fade_ms, g.fade_every_ms, g.fade_cnr, r.fields, r.ahead);
            bad += r.ahead;
        }
        return bad != 0;
    }
    if (argc > 1 && !strcmp(argv[1], "fade")) {            /* snow from short deep fades vs a clean decode */
        static uint8_t ref[2][640 * 300];
        static fade_ctx_t fc;
        gen_t g0 = { &CVBS_STD_NTSC_M, 10.24e6, 0, 0.6, 0, 0 };
        fc.ref = ref; fc.mode = 0;
        run(&g0, (long)(0.25 * 10.24e6), fade_cb, &fc);
        for (int z = 0; z < 3; z++) {                       /* dead-zone zero runs (no fades) */
            const double ze[3] = { 1400, 300, 80 };
            gen_t g = { &CVBS_STD_NTSC_M, 10.24e6, 22, 0.6, 0, 0, 0, 0, 0, 0, 0, 0, 0, ze[z] };
            fc.mode = 1; fc.snow = 0; fc.err = 0; fc.n = 0;
            run_t r = run(&g, (long)(0.6 * 10.24e6), fade_cb, &fc);
            printf("zero runs every %4.0f us: fields %2d conc %5.1f%%  snow px %6.3f%%  mean err %5.2f\n",
                   ze[z], r.fields, 100 * r.conc, fc.n ? 100.0 * fc.snow / fc.n : 0, fc.n ? fc.err / fc.n : 0);
        }
        const double fl[][3] = { { 0, 0, 0 }, { 40, 2, 4 }, { 40, 3, 2 }, { 25, 4, 0.5 }, { 60, 1.5, 3 } };
        for (int i = 0; i < 5; i++) {
            gen_t g = { &CVBS_STD_NTSC_M, 10.24e6, 22, 0.6, 0, 0, 0, 0, fl[i][0], fl[i][1], fl[i][2] };
            fc.mode = 1; fc.snow = 0; fc.err = 0; fc.n = 0;
            run_t r = run(&g, (long)(0.6 * 10.24e6), fade_cb, &fc);
            printf("fade every %2.0f ms for %.1f ms at %3.1f dB: fields %2d conc %5.1f%%  snow px %6.3f%%  mean err %5.2f\n",
                   fl[i][0], fl[i][1], fl[i][2], r.fields, 100 * r.conc, fc.n ? 100.0 * fc.snow / fc.n : 0, fc.n ? fc.err / fc.n : 0);
        }
        return 0;
    }
    if (argc > 1 && !strcmp(argv[1], "aa")) {             /* same link (noise density) at 10.24 vs 15.36 MSPS (N3 CP) */
        static uint8_t ref[2][640 * 300];
        static fade_ctx_t fc;
        const double fss[2] = { 10.24e6, 15.36e6 }, cn[4] = { 30, 20, 15, 12 };   /* CNR in 10.24 MHz */
        for (int f = 0; f < 2; f++) {
            gen_t g0 = { &CVBS_STD_NTSC_M, fss[f], 0, 0.6, 0, 0 };
            fc.ref = ref; fc.mode = 0;
            run(&g0, (long)(0.25 * fss[f]), fade_cb, &fc);
            for (int i = 0; i < 4; i++) {
                gen_t g = { &CVBS_STD_NTSC_M, fss[f], cn[i] - 10.0 * log10(fss[f] / 10.24e6), 0.6, 0, 0 };
                fc.mode = 1; fc.snow = 0; fc.err = 0; fc.n = 0;
                run_t r = run(&g, (long)(0.4 * fss[f]), fade_cb, &fc);
                printf("fs %5.2f MSPS CNR %4.1f dB (in 10.24 MHz): fields %2d conc %4.1f%%  mean err %5.2f  snow px %6.3f%%\n",
                       fss[f] / 1e6, cn[i], r.fields, 100 * r.conc, fc.n ? fc.err / fc.n : 0, fc.n ? 100.0 * fc.snow / fc.n : 0);
            }
        }
        return 0;
    }
    if (argc > 1 && !strcmp(argv[1], "osd")) {             /* cross-colour on OSD glyphs vs chroma kept on bars */
        const double cn[] = { 0, 20 };
        for (int i = 0; i < 2; i++) {
            gen_t g = { &CVBS_STD_NTSC_M, 10.24e6, cn[i], 0.6, 0, 2 };
            chk_t c = { &g, 0 };
            bars = cn[i] > 0 ? BARS_LOW : BARS;
            run_t r = run(&g, (long)(0.3 * 10.24e6), check_field, &c);
            printf("CNR %4.1f  fields %2d  OSD false colour %.4f  textured colour kept %.3f  bar chroma gain %.3f\n", cn[i], r.fields,
                   c.osd_n ? c.osd_c / c.osd_n : 0, c.tex_n ? c.tex_c / c.tex_n : 0, c.nc ? c.cgain / c.nc : 0);
        }
        return 0;
    }
    g_verbose = argc > 1 ? atoi(argv[1]) : 0;
    if (g_verbose) setvbuf(stdout, 0, _IONBF, 0);
    test_standard("NTSC clean", &CVBS_STD_NTSC_M, 0, 0);
    test_standard("NTSC holes 6ms/35ms", &CVBS_STD_NTSC_M, 0, 35);
    test_standard("NTSC CNR 20 dB", &CVBS_STD_NTSC_M, 20, 0);
    test_standard("PAL clean", &CVBS_STD_PAL_BG, 0, 0);
    test_standard("PAL holes 6ms/35ms", &CVBS_STD_PAL_BG, 0, 35);
    test_standard("PAL CNR 20 dB", &CVBS_STD_PAL_BG, 20, 0);
    {
        gen_t g = { &CVBS_STD_NTSC_M, 15.36e6, 0, 0.6, 30, 1 };
        mv_t m = {0, 0};
        run_t r = run(&g, (long)(0.3 * 15.36e6), check_motion, &m);
        printf("%-26s fields %2d conc %4.1f%%  worst bar-width error %.2f\n", "NTSC motion + holes", r.fields, 100 * r.conc, m.worst);
        CHECK(m.worst < 0.6, "motion concealment (held one field): bar width off by %.2f", m.worst);
    }
    {
        gen_t g = { &CVBS_STD_NTSC_M, 15.36e6, 0, 0.6, 0, 1, 150.0, 200.0 };
        fz_t z = {0, 0, 0};
        run_t r = run(&g, (long)(0.5 * 15.36e6), check_freeze, &z);
        printf("%-26s fields %2d all-concealed %d, still showing the picture %d\n", "NTSC 200 ms outage", r.fields, z.full, z.held);
        CHECK(z.full >= 8, "outage: only %d fully concealed fields", z.full);
        CHECK(z.held <= 2, "outage: last picture held for %d fields (want <= 2)", z.held);
    }
    printf(fails ? "cvbs: %d FAILED\n" : "cvbs: ALL PASS\n", fails);
    return fails != 0;
}
