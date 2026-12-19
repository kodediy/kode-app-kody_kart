/* SPDX-License-Identifier: GPL-3.0-or-later */
/**
 * @file hud.h
 * @brief What is written over the race: place, lap, time, the countdown, signs.
 *
 * Pure C: no SDK. Reads the race; draws into the logical frame.
 */
#ifndef HUD_H_
#define HUD_H_
#pragma once

#include <stddef.h>
#include <stdint.h>

#include "race.h"
#include "track.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief The HUD over the race, @p now_ms for blinking.
 * @param fb The fb.
 * @param r The r.
 * @param now_ms The now ms.
 */
void hud_draw(uint16_t *fb, const race_t *r, uint32_t now_ms);

/**
 * @brief Where the minimap's 64 x 64 bytes live (PSRAM on the Dot: the internal RAM
 * it would take is what lets the frame stay internal). Before the first build;
 * without it the first build mallocs them.
 * @param buf The buf.
 */
void hud_minimap_memory(uint8_t *buf);

/**
 * @brief Shrink the circuit into the minimap. Call once per track.
 * @param t The t.
 */
void hud_minimap_build(const track_t *t);

/**
 * @brief The profiler's clock (us), set by the adapter; NULL (the host) times nothing.
 * @param void The void.
 * @return The result.
 */
extern uint32_t (*hud_clock_us)(void);
/** @brief The minimap's time in the last hud_draw(), us (bench.h's PF_MAP). */
extern uint32_t hud_minimap_us;

/**
 * @brief "1:23.45" (at most 9:59.99).
 * @param out The out.
 * @param cap The cap.
 * @param seconds The seconds.
 */
void hud_time(char *out, size_t cap, float seconds);

#ifdef __cplusplus
}
#endif

#endif /* HUD_H_ */
