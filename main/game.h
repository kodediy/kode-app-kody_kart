/* SPDX-License-Identifier: GPL-3.0-or-later */
/**
 * @file game.h
 * @brief The screens around the race: the cups, a cup's circuits, race, pause, results.
 *
 * Pure C: no SDK. Buttons go in (gm_button_t, presses only), an action comes
 * out for the adapter to carry out (start a race, open the lobby). The app
 * opens on the hub: the four cups as big badges and, under them, CREATE and
 * JOIN for a race with friends. A cup opens its screen (GM_MENU): GRAND PRIX
 * for all six, one of its circuits for a single race (or a time trial), and
 * the engine.
 */
#ifndef GAME_H_
#define GAME_H_
#pragma once

#include <stdint.h>

#include "copas.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef enum { GM_HUB = 0, GM_MENU, GM_RACE, GM_PAUSE, GM_RESULTS, GM_CUP, GM_LOBBY } gm_screen_t;
/** @brief A Grand Prix is every circuit in turn, for points; a single race is the menu's circuit; multiplayer
 *         opens the lobby (lobby.h), where the host chooses for everyone. */
typedef enum { GM_GRAND_PRIX = 0, GM_SINGLE, GM_TIME_TRIAL, GM_MULTI, GM_MODES } gm_mode_t;

#define GM_RACERS 6   /**< RACE_KARTS: the cup keeps everyone's points */
/** @brief The hub's cells: the cups 0..3 in a 2 x 2 grid, then CREATE and JOIN side by side. */
enum { GM_HUB_CREATE = 4, GM_HUB_JOIN = 5, GM_HUB_CELLS = 6 };
/** @brief A cup screen's cells: GRAND PRIX, its circuits in two rows (1..COPA_MAX), the engine. */
enum { GM_PICK_GP = 0, GM_PICK_ENGINE = COPA_MAX + 1, GM_PICK_CELLS };
/** @brief The engine cell's choices: 50/100/150cc races, then the same as time trials. */
#define GM_ENGINES 6
typedef enum { GM_B_UP = 0, GM_B_DOWN, GM_B_LEFT, GM_B_RIGHT, GM_B_TOP, GM_B_BOT, GM_B_TOUCH } gm_button_t;

/** @brief What the adapter must do after a press. */
typedef enum {
    GM_NONE = 0,
    GM_START,       /* a race with the menu's mode and engine */
    GM_RESUME,
    GM_QUIT_RACE,   /* back to the menu, the race abandoned */
    GM_TICK,        /* a menu move: a click */
    GM_CUP_OVER,    /* the Grand Prix's standings: a fanfare */
    GM_LOBBY_OPEN,  /* multiplayer, as the host: the lobby takes the buttons until it hands them back */
    GM_LOBBY_JOIN,  /* multiplayer, as a guest */
} gm_action_t;

typedef struct {
    uint8_t screen;   /* gm_screen_t */
    uint8_t mode;     /* gm_mode_t */
    uint8_t cc;       /* race_cc_t */
    uint8_t circuit;  /* index into TK_ALL */
    uint8_t round;    /* the Grand Prix's race: 0 .. copa_len() - 1 */
    uint8_t points[GM_RACERS];   /* the Grand Prix so far, by racer */
    uint8_t cup;      /* the cup on screen and the Grand Prix's: index into copas.h */
    uint8_t hub;      /* the hub's highlighted cell */
    uint8_t pick;     /* the cup screen's highlighted cell */
    uint8_t trial;    /* the cup screen's circuits start time trials */
} game_t;

/**
 * @brief Points for a place in a Grand Prix race.
 * @param place The place.
 * @return The result.
 */
int game_points(int place);

/**
 * @brief game init.
 * @param g The g.
 */
void game_init(game_t *g);

/**
 * @brief A button press on the current screen.
 * @param g The g.
 * @param b The b.
 * @return The result.
 */
gm_action_t game_press(game_t *g, gm_button_t b);

/**
 * @brief The race reached its end (the player crossed the line for good).
 * @param place every racer's place, @p racers of them (a Grand Prix scores them).
 * @param g The g.
 * @param racers The racers.
 */
void game_race_over(game_t *g, const uint8_t *place, int racers);

/**
 * @brief Which records a mode files under: 0 races, 1 time trials.
 * @param g The g.
 * @return The result.
 */
int game_record_mode(const game_t *g);

/**
 * @brief Whether this is the Grand Prix's last race: the cup's sixth.
 * @param g The g.
 * @return The result.
 */
int game_cup_last(const game_t *g);

/**
 * @brief game mode name.
 * @param m The m.
 * @return The result.
 */
const char *game_mode_name(gm_mode_t m);

/**
 * @brief The engine cell's choice now: 0..GM_ENGINES - 1.
 * @param g The g.
 * @return The result.
 */
int game_engine(const game_t *g);

/**
 * @brief The cup screen's highlighted cell, always one that this cup has.
 * @param g The g.
 * @return GM_PICK_GP, a circuit's number in the cup from 1, or GM_PICK_ENGINE.
 */
int game_pick(const game_t *g);

/**
 * @brief How many circuits the first of the cup screen's two rows shows.
 * @param len The cup's circuits.
 * @return The result.
 */
int game_pick_columns(int len);

#ifdef __cplusplus
}
#endif

#endif /* GAME_H_ */
