/* SPDX-License-Identifier: GPL-3.0-or-later */
/**
 * @file game.c
 * @brief game_press(): which screen a press leads to.
 *
 * Hub: the pad moves over the four cups (2 x 2) and CREATE / JOIN under them; TOP opens the cup, or the lobby.
 * Cup: UP/DOWN/LEFT/RIGHT move over GRAND PRIX, the six circuits (3 x 2) and the engine; LEFT/RIGHT on the
 * engine change it; TOP starts the Grand Prix or that circuit's race (a time trial with a TRIAL engine); BOT
 * goes back to the hub. Race: a touch pauses (BOT is the item there). Pause: TOP resumes, BOT gives up.
 * Results: TOP races again (in a Grand Prix: the next circuit, then the cup's standings), BOT goes to the cup.
 * Cup's standings: any press, the cup. BOT held is kodeOS's home, everywhere.
 */
#include "game.h"

#include <string.h>

#include "copas.h"
#include "race.h"
#include "track.h"

void game_init(game_t *g)
{
    *g = (game_t)
    {
        .screen = GM_HUB, .mode = GM_GRAND_PRIX, .cc = RACE_100CC
    }
    ;
}

const char *game_mode_name(gm_mode_t m)
{
    if ( GM_MULTI == m )
    {
        return "MULTIPLAYER";
    }
    else if ( GM_TIME_TRIAL == m )
    {
        return "TIME TRIAL";
    }
    else if ( GM_SINGLE == m )
    {
        return "SINGLE RACE";
    }
    else
    {
        return "GRAND PRIX";
    }
}

int game_points(int place)
{
    static const uint8_t P[GM_RACERS + 1] = { 0, 9, 6, 4, 3, 2, 1 };
    if ( (1 <= place) && (GM_RACERS >= place) )
    {
        return P[place];
    }
    else
    {
        return 0;
    }
}

int game_record_mode(const game_t *g)
{
    if ( GM_TIME_TRIAL == g->mode )
    {
        return 1;
    }
    else
    {
        return 0;
    }
}

int game_cup_last(const game_t *g)
{
    return g->round + 1 >= copa_len(g->cup);
}

int game_engine(const game_t *g)
{
    if ( g->trial )
    {
        return 3 + g->cc % 3;
    }
    else
    {
        return 0 + g->cc % 3;
    }
}

/** @brief The Grand Prix of the cup on screen, from its first circuit with no points. */
static gm_action_t start_cup(game_t *g)
{
    g->mode = GM_GRAND_PRIX;
    g->round = 0;
    g->circuit = (uint8_t)copa_circuit(g->cup, 0);
    memset(g->points, 0, sizeof g->points);
    g->screen = GM_RACE;
    return GM_START;
}

static gm_action_t hub_press(game_t *g, gm_button_t b)
{
    const int c = g->hub % GM_HUB_CELLS;
    switch ( b )
    {
    case GM_B_UP: g->hub = (uint8_t)((c + GM_HUB_CELLS - 2) % GM_HUB_CELLS); return GM_TICK;
    case GM_B_DOWN: g->hub = (uint8_t)((c + 2) % GM_HUB_CELLS); return GM_TICK;
    case GM_B_LEFT:
    case GM_B_RIGHT: g->hub = (uint8_t)(c ^ 1); return GM_TICK;
    case GM_B_TOP:
    case GM_B_TOUCH:
        if ( (GM_HUB_CREATE == c) || (GM_HUB_JOIN == c) )
        {
            g->mode = GM_MULTI;
            g->screen = GM_LOBBY;
            if ( GM_HUB_CREATE == c )
            {
                return GM_LOBBY_OPEN;
            }
            else
            {
                return GM_LOBBY_JOIN;
            }
        }
        if ( copa_count() > c )
        {
            g->cup = (uint8_t)(c);
        }
        else
        {
            g->cup = (uint8_t)(0);
        }
        g->pick = GM_PICK_GP;
        g->screen = GM_MENU;
        return GM_TICK;
    default:
        return GM_NONE;   /* BOT: held, it is home */
    }
}

int game_pick(const game_t *g)
{
    const int c = g->pick % GM_PICK_CELLS;
    if ( (GM_PICK_ENGINE != c) && (copa_len(g->cup) < c) )
    {
        return GM_PICK_GP;
    }
    return c;
}

int game_pick_columns(int len)
{
    if ( 6 < len )
    {
        return 4;
    }
    return 3;
}

/** @brief Where the pad goes from cell @p c of a cup screen of @p len circuits: GP on top, two rows, the engine. */
static int pick_move(int c, int len, gm_button_t b)
{
    const int cols = game_pick_columns(len);
    int first = 1, n = cols;   /* the row's first cell and how many it has */
    if ( cols < c )
    {
        first = cols + 1;
        n = len - cols;
    }
    const bool circuit = (GM_PICK_GP != c) && (GM_PICK_ENGINE != c);
    switch ( b )
    {
    case GM_B_UP:
        if ( GM_PICK_GP == c )
        {
            return GM_PICK_ENGINE;
        }
        if ( GM_PICK_ENGINE == c )
        {
            return cols + (len - cols + 1) / 2;
        }
        if ( cols >= c )
        {
            return GM_PICK_GP;
        }
        return c - cols;
    case GM_B_DOWN:
        if ( GM_PICK_GP == c )
        {
            return 2;
        }
        if ( GM_PICK_ENGINE == c )
        {
            return GM_PICK_GP;
        }
        if ( cols < c )
        {
            return GM_PICK_ENGINE;
        }
        if ( c + cols > len )
        {
            return len;
        }
        return c + cols;
    case GM_B_LEFT:
        if ( circuit )
        {
            return first + (c - first + n - 1) % n;
        }
        return c;
    case GM_B_RIGHT:
        if ( circuit )
        {
            return first + (c - first + 1) % n;
        }
        return c;
    default: return c;
    }
}

static void engine_step(game_t *g, int d)
{
    const int e = (game_engine(g) + GM_ENGINES + d) % GM_ENGINES;
    g->trial = (uint8_t)(3 <= e);
    g->cc = (uint8_t)(e % 3);
}

static gm_action_t menu_press(game_t *g, gm_button_t b)
{
    const int c = game_pick(g);
    switch ( b )
    {
    case GM_B_UP:
    case GM_B_DOWN:
        g->pick = (uint8_t)pick_move(c, copa_len(g->cup), b);
        return GM_TICK;
    case GM_B_LEFT:
    case GM_B_RIGHT:
        if ( GM_PICK_ENGINE == c )
        {
            if ( GM_B_RIGHT == b )
            {
                engine_step(g, 1);
            }
            else
            {
                engine_step(g, -1);
            }
        }
        else if ( GM_PICK_GP == c )
        {
            return GM_NONE;
        }
        else
        {
            g->pick = (uint8_t)pick_move(c, copa_len(g->cup), b);
        }
        return GM_TICK;
    case GM_B_TOP:
    case GM_B_TOUCH:
        if ( GM_PICK_ENGINE == c )
        {
            engine_step(g, 1);
            return GM_TICK;
        }
        if ( GM_PICK_GP == c )
        {
            return start_cup(g);
        }
        if ( g->trial )
        {
            g->mode = GM_TIME_TRIAL;
        }
        else
        {
            g->mode = GM_SINGLE;
        }
        g->circuit = (uint8_t)copa_circuit(g->cup, c - 1);
        g->screen = GM_RACE;
        return GM_START;
    case GM_B_BOT:
        g->screen = GM_HUB;
        return GM_TICK;
    default:
        return GM_NONE;
    }
}

gm_action_t game_press(game_t *g, gm_button_t b)
{
    switch ( g->screen )
    {
    case GM_HUB:
        return hub_press(g, b);
    case GM_MENU:
        return menu_press(g, b);
    case GM_RACE:
        if ( GM_B_TOUCH == b )
        {
            g->screen = GM_PAUSE;
            return GM_TICK;
        }
        return GM_NONE;
    case GM_PAUSE:
        if ( (GM_B_TOP == b) || (GM_B_TOUCH == b) )
        {
            g->screen = GM_RACE;
            return GM_RESUME;
        }
        if ( GM_B_BOT == b )
        {
            g->screen = GM_MENU;
            return GM_QUIT_RACE;
        }
        return GM_NONE;
    case GM_RESULTS:
        if ( (GM_B_TOP == b) && (GM_GRAND_PRIX == g->mode) )
        {
            if ( game_cup_last(g) )
            {
                g->screen = GM_CUP;
                return GM_CUP_OVER;
            }
            g->round++;
            g->circuit = (uint8_t)copa_circuit(g->cup, g->round);
            g->screen = GM_RACE;
            return GM_START;
        }
        if ( GM_B_TOP == b )
        {
            g->screen = GM_RACE;
            return GM_START;
        }
        if ( GM_B_BOT == b )
        {
            g->screen = GM_MENU;
            return GM_QUIT_RACE;
        }
        return GM_NONE;
    case GM_CUP:
        if ( (GM_B_TOP == b) || (GM_B_BOT == b) || (GM_B_TOUCH == b) )
        {
            g->screen = GM_MENU;
            return GM_QUIT_RACE;
        }
        return GM_NONE;
    default:
        return GM_NONE;
    }
}

void game_race_over(game_t *g, const uint8_t *place, int racers)
{
    if ( (GM_RACE != g->screen) && (GM_PAUSE != g->screen) )
    {
        return;
    }
    g->screen = GM_RESULTS;
    if ( GM_GRAND_PRIX != g->mode )
    {
        return;
    }
    for ( int i = 0; i < racers && GM_RACERS > i; i++ )
    {
        g->points[i] = (uint8_t)(g->points[i] + game_points(place[i]));
    }
}
