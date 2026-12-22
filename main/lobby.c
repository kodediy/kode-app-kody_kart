/* SPDX-License-Identifier: GPL-3.0-or-later */
/**
 * @file lobby.c
 * @brief lobby_press(): multiplayer's screens, as the buttons move through them.
 *
 * Pick: UP/DOWN choose HOST or JOIN, TOP goes, BOT back to the menu. Opening: BOT gives up. Room (host): UP/DOWN
 * move between rows, LEFT/RIGHT change cup or single race, which cup or circuit, the engine; TOP starts once a
 * friend is in. Room (guest): watch, BOT leaves. Results (host): TOP the next race of the cup, its standings, or
 * back to the room; BOT the room. Standings (host): any press, the room. Lost: any press, HOST / JOIN.
 */
#include "lobby.h"

#include <string.h>

#include "mp_cups.h"
#include "race.h"

static int people(uint8_t mask)
{
    int n = 0;
    for ( ; mask; mask &= (uint8_t)(mask - 1u) )
    {
        n++;
    }
    return n;
}

void lobby_init(lobby_t *l)
{
    memset(l, 0, sizeof *l);
    l->stage = LB_PICK;
    l->room.cup_mode = 1;
    l->room.cc = RACE_100CC;
    l->room.people = 1;
    l->row = LB_ROW_START;
}

void lobby_linked(lobby_t *l, uint8_t me)
{
    l->me = me;
    l->stage = LB_ROOM;
    if ( l->host )
    {
        l->room.people = l->present = 1;
        l->room.racing = NET_ROOM_OPEN;
    }
}

lb_action_t lobby_present(lobby_t *l, uint8_t present)
{
    present |= 1u;   /* the host is always there, as far as its own room goes */
    if ( present == l->present )
    {
        return LB_NONE;
    }
    l->present = present;
    if ( !l->host )
    {
        return LB_NONE;
    }
    if ( NET_ROOM_RACING != l->room.racing )
    {
        l->room.people = present;
    }
    return LB_ROOM_CHANGED;
}

void lobby_room(lobby_t *l, const net_room_t *room)
{
    if ( l->host )
    {
        return;
    }
    l->room = *room;
    l->present = room->people;
    /* Not from OPENING: the room opens once the link says which person I am (lobby_linked). */
    if ( (NET_ROOM_OPEN == room->racing) && (LB_PICK != l->stage) && (LB_OPENING != l->stage) && (LB_LOST != l->stage) )
    {
        l->stage = LB_ROOM;
    }
    if ( (NET_ROOM_STANDINGS == room->racing) && (LB_RESULTS == l->stage || LB_RACE == l->stage) )
    {
        l->stage = LB_STANDINGS;
    }
}

int lobby_circuit(const lobby_t *l)
{
    if ( l->room.cup_mode )
    {
        return mp_cup_circuit(l->room.cup, l->room.round);
    }
    else
    {
        return l->room.circuit;
    }
}

bool lobby_cup_last(const lobby_t *l)
{
    return !l->room.cup_mode || l->room.round + 1 >= mp_cup_len(l->room.cup);
}

void lobby_begin(lobby_t *l, bool next_round)
{
    if ( next_round )
    {
        l->room.round++;
        l->room.people = (uint8_t)(l->present | 1u);   /* who is here races: who left is not, who came back is */
    }
    else
    {
        l->room.round = 0;
        memset(l->room.points, 0, sizeof l->room.points);
        l->room.people = l->present | 1u;
    }
    l->room.racing = NET_ROOM_RACING;
    l->room.race_id++;
    l->can_next = 0;
}

void lobby_racing(lobby_t *l)
{
    l->stage = LB_RACE;
    l->can_next = 0;
}

void lobby_race_over(lobby_t *l)
{
    if ( LB_RACE == l->stage )
    {
        l->stage = LB_RESULTS;
    }
}

void lobby_score(lobby_t *l, const uint8_t *place, int racers)
{
    if ( !l->host || l->can_next )
    {
        return;
    }
    l->can_next = 1;
    if ( !l->room.cup_mode )
    {
        return;
    }   /* the host keeps the cup's points; the guests hear them with the room */
    for ( int i = 0; i < racers && RACE_KARTS > i; i++ )
    {
        l->room.points[i] = (uint8_t)(l->room.points[i] + game_points(place[i]));
    }
}

gm_screen_t lobby_screen(const lobby_t *l)
{
    switch ( l->stage )
    {
    case LB_RACE: return GM_RACE;
    case LB_RESULTS: return GM_RESULTS;
    case LB_STANDINGS: return GM_CUP;
    default: return GM_LOBBY;
    }
}

static lb_action_t room_press(lobby_t *l, gm_button_t b)
{
    if ( !l->host )
    {
        if ( GM_B_BOT != b )
        {
            return LB_NONE;
        }
        l->stage = LB_PICK;
        return LB_CLOSE;
    }
    net_room_t *r = &l->room;
    switch ( b )
    {
    case GM_B_UP: l->row = (uint8_t)((l->row + LB_ROWS - 1) % LB_ROWS); return LB_TICK;
    case GM_B_DOWN: l->row = (uint8_t)((l->row + 1) % LB_ROWS); return LB_TICK;
    case GM_B_LEFT:
    case GM_B_RIGHT: {
        int d;
        if ( GM_B_RIGHT == b )
        {
            d = 1;
        }
        else
        {
            d = -1;
        }
        if ( LB_ROW_KIND == l->row )
        {
            r->cup_mode = (uint8_t)!r->cup_mode;
        }
        else if ( (LB_ROW_WHAT == l->row) && r->cup_mode )
        {
            const int n = mp_cup_count();
            r->cup = (uint8_t)((r->cup + n + d) % n);
        }
        else if ( LB_ROW_WHAT == l->row )
        {
            const int n = mp_circuit_count();
            r->circuit = (uint8_t)((r->circuit + n + d) % n);
        }
        else if ( LB_ROW_CC == l->row )
        {
            r->cc = (uint8_t)((r->cc + 3 + d) % 3);
        }
        else
        {
            return LB_NONE;
        }
        return LB_ROOM_CHANGED;
    }
    case GM_B_TOP:
    case GM_B_TOUCH:
        if ( people(l->present) < 2 )
        {
            return LB_NONE;
        }   /* a race needs a friend: alone, the menu has races */
        lobby_begin(l, false);
        return LB_GO;
    case GM_B_BOT:
        l->stage = LB_PICK;
        return LB_CLOSE;
    default:
        return LB_NONE;
    }
}

static lb_action_t results_press(lobby_t *l, gm_button_t b)
{
    if ( !l->host )
    {
        if ( GM_B_BOT != b )
        {
            return LB_NONE;
        }
        l->stage = LB_PICK;
        return LB_CLOSE;
    }
    if ( GM_B_BOT == b )
    {
        l->stage = LB_ROOM;
        l->room.racing = NET_ROOM_OPEN;
        l->room.people = l->present;
        return LB_TO_ROOM;
    }
    if ( (GM_B_TOP != b) && (GM_B_TOUCH != b) )
    {
        return LB_NONE;
    }
    if ( !l->can_next )
    {
        return LB_NONE;
    }
    if ( !l->room.cup_mode )
    {
        l->stage = LB_ROOM;
        l->room.racing = NET_ROOM_OPEN;
        l->room.people = l->present;
        return LB_TO_ROOM;
    }
    if ( lobby_cup_last(l) )
    {
        l->stage = LB_STANDINGS;
        l->room.racing = NET_ROOM_STANDINGS;
        return LB_TO_STANDINGS;
    }
    lobby_begin(l, true);
    return LB_GO;
}

lb_action_t lobby_press(lobby_t *l, gm_button_t b)
{
    switch ( l->stage )
    {
    case LB_PICK:
        if ( (GM_B_UP == b) || (GM_B_DOWN == b) )
        {
            l->pick = (uint8_t)!l->pick;
            return LB_TICK;
        }
        if ( (GM_B_TOP == b) || (GM_B_TOUCH == b) )
        {
            l->host = 0 == l->pick;
            l->stage = LB_OPENING;
            l->present = 0;
            l->foreign = 0;
            if ( l->host )
            {
                return LB_OPEN_HOST;
            }
            else
            {
                return LB_OPEN_JOIN;
            }
        }
        if ( GM_B_BOT == b )
        {
            return LB_LEAVE;
        }
        return LB_NONE;
    case LB_OPENING:
        if ( GM_B_BOT != b )
        {
            return LB_NONE;
        }
        l->stage = LB_PICK;
        return LB_CLOSE;
    case LB_ROOM:
        return room_press(l, b);
    case LB_RESULTS:
        return results_press(l, b);
    case LB_STANDINGS:
        if ( !l->host || (GM_B_TOP != b && GM_B_BOT != b && GM_B_TOUCH != b) )
        {
            return LB_NONE;
        }
        l->stage = LB_ROOM;
        l->room.racing = NET_ROOM_OPEN;
        l->room.people = l->present;
        return LB_TO_ROOM;
    case LB_LOST:
        if ( (GM_B_TOP != b) && (GM_B_BOT != b) && (GM_B_TOUCH != b) )
        {
            return LB_NONE;
        }
        l->stage = LB_PICK;
        return LB_CLOSE;
    default:
        return LB_NONE;   /* racing: BOT is the item, a touch does not pause a race with friends */
    }
}
