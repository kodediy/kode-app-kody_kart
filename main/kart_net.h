/* SPDX-License-Identifier: GPL-3.0-or-later */
/**
 * @file kart_net.h
 * @brief Multiplayer on the Dot: the lobby and the race over kd_enlace, for kart_ao.c.
 *
 * kart_ao.c asks kn_on() and, while it holds, hands this the buttons and the race picture: kn_service() at the top
 * of every frame (the link's messages, the room), kn_race_frame() in place of race_step() while a race is on, and
 * kn_draw() for the screens around it. Everything it draws is a race_t with this Dot's kart as racer 0, so the HUD,
 * the camera, the sounds and the buzzes are the single player's own. The rules are net.c's; the screens lobby.c's.
 */
#ifndef KART_NET_H_
#define KART_NET_H_
#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "game.h"
#include "kart.h"
#include "race.h"
#include "track.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Once, from the AO: the track races are built on, and how a circuit is built (~0.7 s; blocks).
 * @param track The track.
 * @param load_circuit The load circuit.
 */
void kn_init(track_t *track, void (*load_circuit)(int circuit));

/** @brief The lobby takes the buttons, on HOST / JOIN (the console's way in). Warms the radio up. */
void kn_open(void);
/**
 * @brief The hub's CREATE (@p host) or JOIN: the radio comes up at once; the host's room starts on cup
 *     @p cup.
 * Closing the room, or the host leaving, goes back to the hub. @return what kart_ao plays.
 * @param host The host.
 * @param cup The cup.
 */
gm_action_t kn_open_as(bool host, int cup);
/**
 * @brief Multiplayer is on: the lobby or a race with friends.
 * @return The result.
 */
bool kn_on(void);

/** @brief The board is going home: close the room (or let a warm radio go) and give the C5 its band back. */
void kn_leaving(void);
/**
 * @brief A press while kn_on(). @return what kart_ao plays (GM_TICK a click, GM_CUP_OVER a fanfare,
 * GM_QUIT_RACE: multiplayer is over, back to the menu).
 * @param b The b.
 */
gm_action_t kn_press(gm_button_t b);

/** @brief Each frame, before kn_on(): an order from the cable (`function name="mp" arg=host|join|go|solo|leave`).
 *  @return as kn_press(). */
gm_action_t kn_console(void);

/** @brief Each frame, first: the link's messages and events, the room, a race that starts. */
void kn_service(void);
/**
 * @brief The screen to show now (GM_LOBBY, GM_RACE, GM_RESULTS, GM_CUP).
 * @return The result.
 */
gm_screen_t kn_screen(void);
/**
 * @brief A race is on to draw (the race, its results, the cup's standings).
 * @return The result.
 */
bool kn_racing(void);

/**
 * @brief This frame of the race with friends, in place of race_step(): @p view becomes what this Dot
 *     shows.
 * @param in this Dot's buttons (NULL: none; the race's end)
 * @return the ticks this Dot's kart advanced (the camera's steps).
 * @param view The view.
 * @param race_ev The race ev.
 * @param kart_ev The kart ev.
 * @param item_ev The item ev.
 */
int kn_race_frame(race_t *view, const kart_input_t *in, uint32_t *race_ev, uint32_t *kart_ev, uint32_t *item_ev);

/**
 * @brief The screens around the race: the lobby, the results' next step, the cup's standings.
 * @param fb The fb.
 * @param view The view.
 * @param now_ms The now ms.
 */
void kn_draw(uint16_t *fb, const race_t *view, uint32_t now_ms);

#ifdef __cplusplus
}
#endif

#endif /* KART_NET_H_ */
