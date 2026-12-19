/* SPDX-License-Identifier: GPL-3.0-or-later */
/**
 * @file mp_screens.h
 * @brief Multiplayer's screens: host or join, the room, the cup's standings, the results' next step.
 *
 * Pure C: no SDK. Drawn over the race picture like screens.h's, in the same font and colours.
 */
#ifndef MP_SCREENS_H_
#define MP_SCREENS_H_
#pragma once

#include <stdint.h>

#include "lobby.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief The lobby's stages before and between races. @p status: a line from the link (the room's
 *     name, a fault).
 * @param fb The fb.
 * @param l The l.
 * @param status The status.
 * @param now_ms The now ms.
 */
void mp_screens_lobby(uint16_t *fb, const lobby_t *l, const char *status, uint32_t now_ms);
/**
 * @brief Over the race's results: what the host can do next, or that a guest waits for it.
 * @param fb The fb.
 * @param l The l.
 * @param now_ms The now ms.
 */
void mp_screens_results_note(uint16_t *fb, const lobby_t *l, uint32_t now_ms);
/**
 * @brief The cup's standings, by slot, this Dot's racer highlighted.
 * @param fb The fb.
 * @param l The l.
 * @param now_ms The now ms.
 */
void mp_screens_cup(uint16_t *fb, const lobby_t *l, uint32_t now_ms);

#ifdef __cplusplus
}
#endif

#endif /* MP_SCREENS_H_ */
