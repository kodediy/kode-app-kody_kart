/* SPDX-License-Identifier: GPL-3.0-or-later */
/**
 * @file screens.h
 * @brief The screens drawn over the race picture: the hub, a cup, pause, results.
 *
 * Pure C: no SDK. Each draws into the logical frame on top of whatever the
 * race camera painted (the hub and a cup's screen over a demo race).
 */
#ifndef SCREENS_H_
#define SCREENS_H_
#pragma once

#include <stdint.h>

#include "game.h"
#include "race.h"
#include "records.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief The hub: the four cups' badges (2 x 2), the highlighted one's name, CREATE and JOIN.
 * @param fb The fb.
 * @param g The g.
 * @param now_ms The now ms.
 */
void screens_hub(uint16_t *fb, const game_t *g, uint32_t now_ms);
/**
 * @brief A cup: GRAND PRIX, its six circuits as track-shape thumbnails, the engine.
 * @param fb The fb.
 * @param g The g.
 * @param rec The rec.
 * @param now_ms The now ms.
 */
void screens_menu(uint16_t *fb, const game_t *g, const records_t *rec, uint32_t now_ms);
/**
 * @brief Cup @p cup's badge, @p scale screen pixels a sprite pixel (24 x 24 sprite pixels), top-left
 *     at (x, y).
 * @param fb The fb.
 * @param x The x.
 * @param y The y.
 * @param cup The cup.
 * @param scale The scale.
 */
void screens_badge(uint16_t *fb, int x, int y, int cup, int scale);
/**
 * @brief Circuit @p circuit's shape (TK_ALL index) fitted in the box, in @p colour, its start a yellow
 *     dot.
 * @param fb The fb.
 * @param x The x.
 * @param y The y.
 * @param w The w.
 * @param h The h.
 * @param circuit The circuit.
 * @param colour The colour.
 */
void screens_thumb(uint16_t *fb, int x, int y, int w, int h, int circuit, uint16_t colour);
/**
 * @brief screens pause.
 * @param fb The fb.
 */
void screens_pause(uint16_t *fb);
/**
 * @brief screens cup.
 * @param fb The fb.
 * @param g The g.
 * @param now_ms The now ms.
 */
void screens_cup(uint16_t *fb, const game_t *g, uint32_t now_ms);
/**
 * @brief screens results.
 * @param news REC_NEW_* from this race
 * @param fb The fb.
 * @param r The r.
 * @param g The g.
 * @param now_ms The now ms.
 */
void screens_results(uint16_t *fb, const race_t *r, const game_t *g, uint32_t news, uint32_t now_ms);

#ifdef __cplusplus
}
#endif

#endif /* SCREENS_H_ */
