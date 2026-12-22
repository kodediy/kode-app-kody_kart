/* SPDX-License-Identifier: GPL-3.0-or-later */
/**
 * @file lobby.h
 * @brief Multiplayer's screens and choices: host or join, the room, the race, the results, the cup.
 *
 * Pure C: no SDK, no radio. Buttons go in (gm_button_t), an action comes out for kart_net.c to carry out on the
 * link (open it, tell the room, start a race). What the host chose travels as a net_room_t, so a guest's lobby is
 * the host's, read-only. The cup is a (cup, round) pair read through mp_cups.h.
 */
#ifndef LOBBY_H_
#define LOBBY_H_
#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "game.h"
#include "net.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    LB_PICK = 0,     /**< HOST A RACE / JOIN A RACE */
    LB_OPENING,      /**< the radio coming up: the host's network, or the guest looking for one */
    LB_ROOM,         /**< who is in, what race: the host chooses, the guests watch */
    LB_RACE,         /**< racing */
    LB_RESULTS,      /**< the race's places (and the cup's points) */
    LB_STANDINGS,    /**< the cup's end */
    LB_LOST,         /**< the host is gone */
} lb_stage_t;

typedef enum { LB_ROW_KIND = 0, LB_ROW_WHAT, LB_ROW_CC, LB_ROW_START, LB_ROWS } lb_row_t;

typedef enum {
    LB_NONE = 0,
    LB_TICK,         /**< a move: a click */
    LB_OPEN_HOST,    /**< bring the radio up as the host */
    LB_OPEN_JOIN,    /**< ...as a guest */
    LB_CLOSE,        /**< the link closed, back to HOST / JOIN */
    LB_LEAVE,        /**< the link closed, back to the game's menu */
    LB_ROOM_CHANGED, /**< host: the room changed, tell everyone */
    LB_GO,           /**< host: a race starts (the room's circuit, or the cup's round) */
    LB_TO_STANDINGS, /**< host: the cup is over, tell everyone */
    LB_TO_ROOM,      /**< host: back to the room, tell everyone */
} lb_action_t;

typedef struct {
    uint8_t    stage;      /**< lb_stage_t */
    uint8_t    host;       /**< this Dot hosts */
    uint8_t    pick;       /**< LB_PICK's highlighted choice: 0 host, 1 join */
    uint8_t    row;        /**< lb_row_t, the host's highlighted row in the room */
    uint8_t    me;         /**< my slot (racer index): 0 the host */
    uint8_t    present;    /**< a bit per Dot on the link now */
    uint8_t    can_next;   /**< host, results: everyone is home (or it has waited long enough) */
    uint8_t    foreign;    /**< guest: the room that answered runs another version of the game: not in it */
    net_room_t room;       /**< the host's choices and the cup's points */
} lobby_t;

/**
 * @brief lobby init.
 * @param l The l.
 */
void lobby_init(lobby_t *l);

/**
 * @brief A button press.
 * @param l The l.
 * @param b The b.
 * @return The result.
 */
lb_action_t lobby_press(lobby_t *l, gm_button_t b);

/**
 * @brief The link is up: the host's room opens, or the guest is in as slot @p me.
 * @param l The l.
 * @param me The me.
 */
void lobby_linked(lobby_t *l, uint8_t me);
/**
 * @brief Who is on the link (a bit per slot). Host: the room's people follow; @return LB_ROOM_CHANGED
 *     if they moved.
 * @param l The l.
 * @param present The present.
 */
lb_action_t lobby_present(lobby_t *l, uint8_t present);
/**
 * @brief Guest: the host's room. Follows it to the room or the standings.
 * @param l The l.
 * @param room The room.
 */
void lobby_room(lobby_t *l, const net_room_t *room);

/**
 * @brief The circuit of the race to run now: the cup's round, or the single race's circuit (an index
 *     into TK_ALL).
 * @param l The l.
 * @return The result.
 */
int lobby_circuit(const lobby_t *l);
/**
 * @brief Whether the cup's race now is its last.
 * @param l The l.
 * @return The result.
 */
bool lobby_cup_last(const lobby_t *l);

/**
 * @brief Host: the room's next race begins (round 0 from the room, the next round from the results).
 * @param l The l.
 * @param next_round The next round.
 */
void lobby_begin(lobby_t *l, bool next_round);
/**
 * @brief A race began: the race screen.
 * @param l The l.
 */
void lobby_racing(lobby_t *l);
/**
 * @brief The race is over for this Dot: the results.
 * @param l The l.
 */
void lobby_race_over(lobby_t *l);
/**
 * @brief Host: everyone is home (or the wait is over): in a cup, the points from @p place (by slot);
 *     TOP goes on.
 * @param l The l.
 * @param place The place.
 * @param racers The racers.
 */
void lobby_score(lobby_t *l, const uint8_t *place, int racers);

/**
 * @brief The game screen to draw for this stage (GM_LOBBY, GM_RACE, GM_RESULTS, GM_CUP).
 * @param l The l.
 * @return The result.
 */
gm_screen_t lobby_screen(const lobby_t *l);

#ifdef __cplusplus
}
#endif

#endif /* LOBBY_H_ */
