/* Host check for s2_dcf.h (circle-fit DC tracker): an FM carrier (|z| = 500, video-like deviation)
 * around a DC offset that steps by up to ~250 LSB every 1 ms (4 ms cycle), run through the hook's CP-offload
 * segmentation (<= 512 samples, cut at a step). The DC applied to each sample must stay close to the truth. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include "s2_dcf.h"

#define FS     15360000.0
#define N      (15360 * 40)   /* 40 ms */
#define STEP_N 15360          /* DC steps every 1 ms */

static uint32_t ring[2 * N];
static int16_t  tdc_i[N], tdc_q[N];

int main(void)
{
    srand(7);
    double ph = 0.0, video = 0.0;
    /* the radio re-programs its DC compensation every 1 ms subframe, in a 4 ms cycle */
    static const int cyc_i[4] = { 40, 190, -60, 110 }, cyc_q[4] = { -25, -180, 95, 30 };
    int dci = cyc_i[0], dcq = cyc_q[0];
    for (int k = 0; k < N; k++) {
        dci = cyc_i[(k / STEP_N) & 3]; dcq = cyc_q[(k / STEP_N) & 3];
        if (k % 976 == 0) video = (rand() / (double)RAND_MAX) * 2.0 - 1.0;   /* one level per line */
        double f = 0.4e6 + (video + 0.3 * sin(k * 0.02)) * 4.0e6;
        ph += 2.0 * M_PI * f / FS;
        int i = (int)lrint(500.0 * cos(ph)) + dci + rand() % 7 - 3;
        int q = (int)lrint(500.0 * sin(ph)) + dcq + rand() % 7 - 3;
        ring[2 * k]     = (uint32_t)(uint16_t)(int16_t)i | ((uint32_t)(uint16_t)(int16_t)q << 16);
        ring[2 * k + 1] = 0u;
        tdc_i[k] = (int16_t)dci; tdc_q[k] = (int16_t)dcq;
    }

    dcf_t st;
    dcf_reset(&st);
    int32_t dc_i_q10 = 0, dc_q_q10 = 0;
    uint32_t ma = 0u;
    long long err_sum = 0;
    int n_big = 0, n_cut = 0, cut_err_max = 0, counted = 0;
    for (int off = 0; off < N; ) {
        uint32_t len = (N - off > (int)DCF_TAKE) ? DCF_TAKE : (uint32_t)(N - off);
        uint32_t cut = 0u;
        uint32_t dc = dcf_update(ring + 2 * off, 2u, len, &st, &dc_i_q10, &dc_q_q10, &ma, &cut);
        if (cut) {
            len = cut;
            n_cut++;
            int s = ((off + (int)cut) / STEP_N) * STEP_N, e = abs(off + (int)cut - s);
            int e2 = abs(off + (int)cut - (s + STEP_N));
            if (e2 < e) e = e2;
            if (e > cut_err_max) cut_err_max = e;
        }
        int ai = (int16_t)(dc & 0xffffu), aq = (int16_t)(dc >> 16);
        for (uint32_t k = 0; k < len; k++) {
            int j = off + (int)k;
            if (j < 2 * STEP_N) continue;   /* lock-in */
            int e = abs(ai - tdc_i[j]) + abs(aq - tdc_q[j]);
            err_sum += e;
            n_big += (e > 20);
            counted++;
        }
        off += (int)len;
    }
    double mean_err = (double)err_sum / counted, big = 100.0 * n_big / counted;

    /* Baseline: the CP hook's mean tracker (16 probes per 8192-sample job, EMA 1/32) */
    long long b_sum = 0;
    int b_n = 0;
    int32_t bi = 0, bq = 0;
    for (int off = 0; off < N; off += 8192) {
        int len = (N - off > 8192) ? 8192 : N - off, si = 0, sq = 0;
        for (int k = 0; k < 16; k++) {
            uint32_t w = ring[2 * (off + k * (len / 16))];
            si += (int16_t)(w & 0xffffu); sq += (int16_t)(w >> 16);
        }
        bi += (((si / 16) << 10) - bi) >> 5; bq += (((sq / 16) << 10) - bq) >> 5;
        for (int k = 0; k < len; k++) {
            if (off + k < 2 * STEP_N) continue;
            b_sum += abs((bi >> 10) - tdc_i[off + k]) + abs((bq >> 10) - tdc_q[off + k]);
            b_n++;
        }
    }

    /* constant DC, 8-sample amplitude dips on the update probes but between find_step probes, segments of 516 samples (n % 8 == 4): no step, so no cut */
    int false_cuts = 0;
    {
        dcf_t s2; int32_t d_i = 100 << 10, d_q = -50 * 1024; uint32_t m2 = 0u;
        dcf_reset(&s2);
        for (int seg = 0; seg < 200; seg++) {
            for (int k = 0; k < 516; k++) {
                double a = (seg > 20 && (k & 63) >= 24 && (k & 63) < 32) ? 100.0 : 500.0;   /* dips only after the radius is learned */
                double f = 0.4e6 + sin((seg * 516 + k) * 0.02) * 3.0e6;
                ph += 2.0 * M_PI * f / FS;
                int i = (int)lrint(a * cos(ph)) + 100, q = (int)lrint(a * sin(ph)) - 50;
                ring[2 * k] = (uint32_t)(uint16_t)(int16_t)i | ((uint32_t)(uint16_t)(int16_t)q << 16);
            }
            uint32_t c2 = 0u;
            dcf_update(ring, 2u, 516u, &s2, &d_i, &d_q, &m2, &c2);
            false_cuts += (c2 != 0u);
        }
    }
    /* Blanking pulses (N3 ring dumps 2026-12-16): constant DC, |z| = 260, and at every 1 ms the receiver output
     * sits ~900 LSB off for 32 samples (14 samples at a half subframe), then returns to the old circle. Not a
     * step (the old tracker took it for one whenever a few more probes missed the radius gate): the DC applied to every sample must stay at the truth. Segments of 512 and of 384 samples, so the
     * pulses also land on segment ends. */
    int pulse_big = 0, pulse_n = 0;
    for (int pass = 0; pass < 2; pass++) {
        const uint32_t seg_len = pass ? 384u : 512u;
        dcf_t s3; int32_t d_i = 0, d_q = 0; uint32_t m3 = 0u;
        dcf_reset(&s3);
        for (int k = 0; k < N; k++) {
            double f = 0.4e6 + sin(k * 0.02) * 3.0e6 + ((k / 976) % 5 - 2) * 0.4e6;
            ph += 2.0 * M_PI * f / FS;
            int p1 = (k % STEP_N) >= 2439 && (k % STEP_N) < 2439 + 32;
            int p2 = (k % STEP_N) >= 7000 && (k % STEP_N) < 7000 + 14 && ((k / STEP_N) & 1);
            double a = 260.0 * (1.0 + 0.10 * sin(k * 0.011));   /* channel-filter ripple: some probes miss the gate */
            int i = (int)lrint(a * cos(ph)) + 20 + (p1 ? 900 : 0) + (p2 ? -450 : 0) + rand() % 7 - 3;
            int q = (int)lrint(a * sin(ph)) - 10 + (p1 ? -100 : 0) + (p2 ? 650 : 0) + rand() % 7 - 3;
            ring[2 * k] = (uint32_t)(uint16_t)(int16_t)i | ((uint32_t)(uint16_t)(int16_t)q << 16);
        }
        for (int off = 0; off < N; ) {
            uint32_t len = (N - off > (int)seg_len) ? seg_len : (uint32_t)(N - off);
            uint32_t cut = 0u;
            uint32_t dc = dcf_update(ring + 2 * off, 2u, len, &s3, &d_i, &d_q, &m3, &cut);
            if (cut) len = cut;
            int e = abs((int16_t)(dc & 0xffffu) - 20) + abs((int16_t)(dc >> 16) + 10);
            if (off >= 2 * STEP_N) { pulse_n += (int)len; if (e > 20) pulse_big += (int)len; }
            off += (int)len;
        }
    }
    int ok = mean_err < 8.0 && big < 5.0 && ma > 300u && ma < 340u && !false_cuts && pulse_big == 0;   /* |z|=500 -> (|I|+|Q|)/2 = 318 */
    printf("DCF circle fit: mean |err|=%.2f LSB (CP mean tracker: %.1f), >20 LSB on %.2f%% of samples, "
           "cuts=%d (max %d samples off a step), mean_abs=%u, false cuts at n%%8==4: %d, "
           "samples with a wrong DC after blanking pulses: %d of %d: %s\n",
           mean_err, (double)b_sum / b_n, big, n_cut, cut_err_max, ma, false_cuts, pulse_big, pulse_n,
           ok ? "PASS" : "FAIL");
    return ok ? 0 : 1;
}
