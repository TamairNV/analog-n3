/* test_dvr_mp4.c - host tests for the 1920x1080 DVR NV12 converter (no device). */
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <time.h>
#include "dvr_mp4.h"

static int fails;
#define CHECK(c, ...) do { if (!(c)) { fails++; printf("  FAIL: " __VA_ARGS__); printf("\n"); } } while (0)

static void fill_red(dvr_u32 *src, dvr_u32 n)
{
    for (dvr_u32 i = 0u; i < n; i++) src[i] = 0xffff0000u; /* ARGB: R=255 */
}

static void test_1080p_wide(void)
{
    static dvr_u32 src[640u * 480u];
    static dvr_u8 nv12[DVR_HW_NV12_BYTES];
    fill_red(src, 640u * 480u);
    memset(nv12, 0, sizeof nv12);
    dvr_argb_to_nv12_1080p(src, 480u, 1, nv12);
    CHECK(nv12[0] == 82u, "16:9 Y(0,0) = %u (want 82)", nv12[0]);
    CHECK(nv12[2] == 82u && nv12[3] == 82u, "16:9 3x horizontal replication");
    CHECK(nv12[1920u * 1079u + 1919u] == 82u, "16:9 last Y = %u", nv12[1920u * 1079u + 1919u]);
    const dvr_u8 *uv = nv12 + 1920u * 1080u;
    CHECK(uv[0] == 90u && uv[1] == 240u, "16:9 UV = %u,%u (want 90,240)", uv[0], uv[1]);
    CHECK(uv[1919u] == 240u, "16:9 last UV byte");
    CHECK(uv[1920u * 539u + 0] == 90u, "16:9 last UV row");
}

static void test_1080p_43(void)
{
    static dvr_u32 src[640u * 480u];
    static dvr_u8 nv12[DVR_HW_NV12_BYTES];
    fill_red(src, 640u * 480u);
    memset(nv12, 0, sizeof nv12);
    dvr_argb_to_nv12_1080p(src, 480u, 0, nv12);
    CHECK(nv12[0] == 16u && nv12[239u] == 16u, "4:3 left pillar Y=16");
    CHECK(nv12[240u] == 82u && nv12[1679u] == 82u, "4:3 content Y=82");
    CHECK(nv12[1680u] == 16u && nv12[1919u] == 16u, "4:3 right pillar Y=16");
    CHECK(nv12[1920u * 1079u + 240u] == 82u, "4:3 bottom content row");
    const dvr_u8 *uv = nv12 + 1920u * 1080u;
    CHECK(uv[0] == 128u && uv[1] == 128u && uv[239u] == 128u, "4:3 left pillar UV=128");
    CHECK(uv[240u] == 90u && uv[241u] == 240u, "4:3 content UV = %u,%u", uv[240u], uv[241u]);
    CHECK(uv[1679u] == 240u, "4:3 right content UV");
    CHECK(uv[1680u] == 128u && uv[1681u] == 128u, "4:3 right pillar UV=128");
}

static void test_geometry(void)
{
    static dvr_u32 src[640u * 480u];
    static dvr_u8 nv12[DVR_HW_NV12_BYTES];
    memset(src, 0, sizeof src);
    for (dvr_u32 y = 0u; y < 480u; y++) src[y * 640u + 5u] = 0xffffffffu; /* white column x=5 */
    memset(nv12, 0, sizeof nv12);
    dvr_argb_to_nv12_1080p(src, 480u, 1, nv12);
    CHECK(nv12[14u] == 16u && nv12[15u] == 235u && nv12[16u] == 235u && nv12[17u] == 235u && nv12[18u] == 16u,
          "wide: source x=5 maps to dest x=15..17");
    memset(nv12, 0, sizeof nv12);
    dvr_argb_to_nv12_1080p(src, 480u, 0, nv12);
    /* 4:3: dx*4/9 == 5 for dx = 12..13 (240+12 = 252, 253) */
    CHECK(nv12[251u] == 16u && nv12[252u] == 235u && nv12[253u] == 235u && nv12[254u] == 16u,
          "4:3: source x=5 maps to dest x=252..253");
}

static double bench(double *ms)
{
    static dvr_u32 src[640u * 480u];
    static dvr_u8 nv12[DVR_HW_NV12_BYTES];
    fill_red(src, 640u * 480u);
    struct timespec a, b;
    clock_gettime(CLOCK_MONOTONIC, &a);
    for (int i = 0; i < 20; i++) dvr_argb_to_nv12_1080p(src, 480u, i & 1, nv12);
    clock_gettime(CLOCK_MONOTONIC, &b);
    *ms = ((double)(b.tv_sec - a.tv_sec) * 1000.0 + (double)(b.tv_nsec - a.tv_nsec) / 1e6) / 20.0;
    return *ms;
}

int main(void)
{
    test_1080p_wide();
    test_1080p_43();
    test_geometry();
    double ms = 0.0;
    bench(&ms);
    printf("test_dvr_mp4: %s (1920x1080 NV12 convert %.2f ms/frame on host)\n",
           fails ? "FAILED" : "OK", ms);
    return fails != 0;
}
