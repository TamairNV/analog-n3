/* test_cvbs_weak.c - weak-signal colour killer: colour holds at 8 dB CNR, none at 4-6 dB (no color on noise).
 *   cc -O2 test_cvbs_weak.c cvbs.c cvbs_sync.c cvbs_line.c cvbs_field.c -lm -o test_cvbs_weak && ./test_cvbs_weak */
#define main test_cvbs_main
#include "test_cvbs.c"
#undef main

typedef struct { int on, n; } col_t;
static void col_cb(const cvbs_t *d, int idx, void *ctx)
{
    col_t *c = (col_t *)ctx;
    if (idx < 12) return;                 /* settle: burst reference and agree averages */
    c->n++;
    if (d->color_on) c->on++;
}

static col_t colour_at(const cvbs_std_t *S, double cnr)
{
    gen_t g = { S, 15.36e6, cnr, 0.6, 0, 0 };
    bars = BARS_LOW;
    col_t c = { 0, 0 };
    run(&g, (long)(0.6 * 15.36e6), col_cb, &c);
    return c;
}

int main(void)
{
    const cvbs_std_t *S[2] = { &CVBS_STD_NTSC_M, &CVBS_STD_PAL_BG };
    const char *name[2] = { "NTSC", "PAL" };
    for (int p = 0; p < 2; p++) {
        col_t lo = colour_at(S[p], 4.0), hi = colour_at(S[p], 8.0);
        printf("%s weak colour: 4 dB %d/%d, 8 dB %d/%d\n", name[p], lo.on, lo.n, hi.on, hi.n);
        CHECK(lo.on == 0, "%s: colour on noise at 4 dB (%d/%d)", name[p], lo.on, lo.n);
        CHECK(hi.n > 8 && hi.on * 10 >= hi.n * 8, "%s: colour off at 8 dB (%d/%d)", name[p], hi.on, hi.n);
    }
    printf(fails ? "cvbs weak: %d FAILED\n" : "cvbs weak: ALL PASS\n", fails);
    return fails != 0;
}
