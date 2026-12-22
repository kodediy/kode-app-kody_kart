/* SPDX-License-Identifier: GPL-3.0-or-later */
/**
 * @file ghost.h
 * @brief A time trial's ghost: a race recorded as positions, played back at
 *        the same clock.
 *
 * Pure C: no SDK. GHOST_HZ samples a second, a texel/8 position and a byte
 * of heading each, enough for 3 laps of any circuit (GHOST_MAX). Playback
 * interpolates between samples.
 */
#ifndef GHOST_H_
#define GHOST_H_
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define GHOST_HZ   15
#define GHOST_MAX  2400      /**< 160 s at GHOST_HZ */
#define GHOST_VERSION 1
/** Ghosts kept on the Dot, ~8 KB each: the khal_nvs partition is 64 KB and kodeOS's too,
 *  so not one per circuit but the circuits raced against most lately. */
#define GHOST_SLOTS 3

typedef struct {
    int16_t x, y;            /**< texels x 8 */
    uint8_t a;               /**< heading, 256ths of a turn */
    uint8_t z;               /**< height, texels x 4: the byte that padded a sample until 1.4.0, always 0 then */
} ghost_sample_t;

typedef struct {
    uint16_t version;
    uint8_t  circuit, cc;
    uint16_t n;              /**< samples kept */
    uint32_t time_cs;        /**< the race it recorded; 0 = empty */
    ghost_sample_t s[GHOST_MAX];
} ghost_t;

/** @brief Bytes worth saving: the header and the samples kept, not the room after them. */
#define GHOST_BYTES(g) (offsetof(ghost_t, s) + (size_t)(g)->n * sizeof(ghost_sample_t))

/**
 * @brief Read @p circuit's saved ghost into @p g. @return false when there is none.
 * @param g The g.
 * @param circuit The circuit.
 */
bool ghost_load(ghost_t *g, int circuit);

/**
 * @brief Save @p g as its circuit's ghost.
 * @param g The g.
 * @return The result.
 */
bool ghost_save(const ghost_t *g);

/**
 * @brief The saved ghosts, most lately used first: put @p circuit first in
 * @p lru (@p n circuits, room for @p cap), and move every circuit past
 * GHOST_SLOTS to @p evicted (room for @p cap) for its ghost to be erased.
 * @return how many circuits @p lru holds now (at most GHOST_SLOTS).
 * @param lru The lru.
 * @param n The n.
 * @param cap The cap.
 * @param circuit The circuit.
 * @param evicted The evicted.
 * @param n_evicted The n evicted.
 */
int ghost_lru_touch(uint8_t *lru, int n, int cap, int circuit, uint8_t *evicted, int *n_evicted);

/**
 * @brief An empty ghost for @p circuit at @p cc.
 * @param g The g.
 * @param circuit The circuit.
 * @param cc The cc.
 */
void ghost_start(ghost_t *g, int circuit, int cc);

/**
 * @brief Record the kart at race clock @p t (seconds): kept when a sample is due.
 * @param g The g.
 * @param t The t.
 * @param x The x.
 * @param y The y.
 * @param z The height.
 * @param angle The angle.
 */
void ghost_add(ghost_t *g, float t, float x, float y, float z, float angle);

/**
 * @brief Where the ghost is at @p t. @return false before its first or after its last sample.
 * @param g The g.
 * @param t The t.
 * @param x The x.
 * @param y The y.
 * @param z How high.
 * @param angle The angle.
 */
bool ghost_at(const ghost_t *g, float t, float *x, float *y, float *z, float *angle);

#ifdef __cplusplus
}
#endif

#endif /* GHOST_H_ */
