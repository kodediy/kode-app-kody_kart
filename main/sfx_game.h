/* SPDX-License-Identifier: GPL-3.0-or-later */
/**
 * @file sfx_game.h
 * @brief What the race and the menus sound like: the game's events and state
 *        turned into sfx.h effects and the engine. Pure C, tested on the host.
 */
#ifndef SFX_GAME_H_
#define SFX_GAME_H_
#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "race.h"
#include "sfx.h"

#ifdef __cplusplus
extern "C" {
#endif

/** @brief What the last frame looked like, so edges can be told from levels. */
typedef struct {
    uint8_t screen;   /**< gm_screen_t of the last frame */
    uint8_t item;     /**< the player's item in hand last frame: what a use used */
    bool    trick;    /**< a pirouette is in the air: its landing is a turbo */
} sfx_game_t;

/**
 * @brief sfx game init.
 * @param g The g.
 */
void sfx_game_init(sfx_game_t *g);

/**
 * @brief One frame: the effects for this frame's events and the engine's state.
 * @param screen gm_screen_t. The race sounds only on GM_RACE; the engine also
 * falls silent on the pause.
 * @param race_ev, kart_ev, item_ev What happened since the last frame (race.h).
 * @param g The g.
 * @param s The s.
 * @param r The r.
 * @param kart_ev The kart ev.
 * @param item_ev The item ev.
 */
void sfx_game_frame(sfx_game_t *g, sfx_t *s, int screen, const race_t *r, uint32_t race_ev, uint32_t kart_ev,
                    uint32_t item_ev);

/**
 * @brief A press in the menus, after game_press() answered @p action
 * (gm_action_t) and left the game on @p screen_after.
 * @param g The g.
 * @param s The s.
 * @param action The action.
 * @param screen_after The screen after.
 */
void sfx_game_menu(sfx_game_t *g, sfx_t *s, int action, int screen_after);

#ifdef __cplusplus
}
#endif

#endif /* SFX_GAME_H_ */
