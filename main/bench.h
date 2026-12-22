/* SPDX-License-Identifier: GPL-3.0-or-later */
/**
 * @file bench.h
 * @brief The frame's profiler and the fixed benchmark's numbers.
 *
 * Pure C: no SDK. kart_ao.c times each stage of a frame (in microseconds,
 * from esp_timer) and hands them here once a frame with the frame's own
 * length; this keeps the sums, the worst, and every frame's length, and
 * turns them into fps: the average, the worst frame, and the 1 % low (the
 * fps of the frame at the 99th percentile of frame time).
 *
 * The benchmark (`function name="run_bench" arg=<1..28>`): that circuit at
 * 150cc, a fixed seed, Kody driven by the rivals' brain, measured for
 * BENCH_SECONDS from the GO. Same race, same moments, every run.
 */
#ifndef BENCH_H_
#define BENCH_H_
#pragma once

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define BENCH_SECONDS  30u
#define BENCH_SEED     0x4B4F4445u   /* "KODE": the benchmark's race is always this one */
#define BENCH_MAX      4096u         /* frames kept: 30 s at up to ~136 fps */

/** @brief A frame's stages, in the order they run. */
typedef enum {
    PF_UPD = 0,   /**< input, multiplayer, the race's steps, the race's flow, the camera */
    PF_SKY,       /**< rd_sky */
    PF_GND,       /**< rd_ground: the Mode 7 floor */
    PF_SPR,       /**< draw_things: karts, items, decor (sorted, scaled) */
    PF_WX,        /**< rd_weather: snow, leaves, the water's shimmer */
    PF_HUD,       /**< the HUD or the screen over the race, minimap included */
    PF_MAP,       /**< the minimap alone (inside PF_HUD) */
    PF_MISC,      /**< sound_frame, haptic, LED, the console's snapshot */
    PF_WAIT,      /**< waiting for the last flip to reach the glass */
    PF_UP,        /**< doubling the logical frame into the panel's back buffer */
    PF_POST,      /**< handing the flip to AO_Display */
    PF_YIELD,     /**< the tick of sleep that lets the idle task in */
    PF_N
} pf_stage_t;

typedef struct {
    uint64_t sum[PF_N];      /**< us, over the frames counted */
    uint32_t max[PF_N];
    uint32_t n;              /**< frames counted */
    uint64_t total_us;       /**< the frames' lengths, summed */
    uint32_t refreshes[3];   /**< frames that took 1, 2, 3+ of the panel's refreshes (16.8 ms) */
    uint32_t ft[BENCH_MAX];  /**< each frame's length, us (the first BENCH_MAX) */
} bench_t;

typedef struct {
    uint32_t frames;
    float    avg_fps;        /**< frames / time */
    float    p1_fps;         /**< 1 % low: 1e6 / the 99th percentile frame time */
    float    min_fps;        /**< 1e6 / the longest frame */
    float    ms[PF_N];       /**< mean ms a frame, per stage */
    float    max_ms[PF_N];
    uint32_t refreshes[3];
} bench_result_t;

/**
 * @brief bench reset.
 * @param b The b.
 */
void bench_reset(bench_t *b);

/**
 * @brief One frame: its stages (us) and its length (us, start to start).
 * @param b The b.
 * @param st The st.
 * @param frame_us The frame us.
 */
void bench_frame(bench_t *b, const uint32_t st[PF_N], uint32_t frame_us);

/**
 * @brief The numbers so far. Sorts a copy of the frame times on the stack's caller: @p scratch,
 *     BENCH_MAX words.
 * @param b The b.
 * @param out The out.
 * @param scratch The scratch.
 */
void bench_result(const bench_t *b, bench_result_t *out, uint32_t *scratch);

/** @brief The stages' short names, for the log. */
extern const char *const PF_NAMES[PF_N];

#ifdef __cplusplus
}
#endif

#endif /* BENCH_H_ */
