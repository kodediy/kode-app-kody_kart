/* SPDX-License-Identifier: GPL-3.0-or-later */
/**
 * @file sfx_game.c
 * @brief The game's moments as sounds.
 */
#include "sfx_game.h"

#include <math.h>

#include "game.h"

void sfx_game_init(sfx_game_t *g)
{
    g->screen = GM_HUB;
    g->item = IT_NONE;
    g->trick = false;
}

static sfx_id_t finish_jingle(int place)
{
    if ( 1 == place )
    {
        return SFX_WIN;
    }
    if ( 3 >= place )
    {
        return SFX_PODIUM;
    }
    return SFX_FINISHED;
}

static sfx_id_t use_sound(uint8_t item)
{
    switch ( item )
    {
    case IT_TURBO: return SFX_TURBO_ITEM;
    case IT_PEEL: return SFX_PEEL_DROP;
    case IT_ACORN: return SFX_ACORN_THROW;
    case IT_GOLDEN: return SFX_STAR;
    default: return SFX_NONE;
    }
}

static void post(sfx_t *s, sfx_id_t id)
{
    if ( SFX_NONE != id )
    {
        (void)sfx_post(s, id);
    }
}

void sfx_game_frame(sfx_game_t *g, sfx_t *s, int screen, const race_t *r, uint32_t re, uint32_t ke, uint32_t ie)
{
    sfx_engine_t e = { 0 };
    const racer_t *x = &r->r[0];
    const bool mine = !x->cpu;   /* the demo behind the title is silent */
    if ( (GM_RACE == screen) && mine )
    {
        /* The race: every moment that happened this frame, the mixer plays them together. */
        if ( re & RACE_EV_COUNT )
        {
            post(s, SFX_COUNT);
        }
        if ( re & RACE_EV_GO )
        {
            post(s, SFX_GO);
        }
        if ( re & RACE_EV_ROCKET )
        {
            post(s, SFX_ROCKET);
        }
        if ( re & RACE_EV_STALL )
        {
            post(s, SFX_STALL);
        }
        if ( re & RACE_EV_FINISH )
        {
            post(s, finish_jingle(x->place));
        }
        else if ( re & RACE_EV_FINAL_LAP )
        {
            post(s, SFX_FINAL_LAP);
        }
        else if ( re & RACE_EV_LAP )
        {
            post(s, SFX_LAP);
        }
        if ( re & RACE_EV_OVERTAKE )
        {
            post(s, SFX_PASS);
        }
        if ( re & RACE_EV_BUMP )
        {
            post(s, SFX_BUMP);
        }
        if ( ke & KART_EV_WALL )
        {
            post(s, SFX_WALL);
        }
        if ( ke & (KART_EV_HOP | KART_EV_JUMP) )
        {
            post(s, SFX_HOP);
        }
        if ( ke & KART_EV_ORANGE )
        {
            post(s, SFX_ORANGE);
        }
        else if ( ke & KART_EV_BLUE )
        {
            post(s, SFX_BLUE);
        }
        if ( ke & KART_EV_TRICK )
        {
            g->trick = true;
        }
        const bool spun = (ke & KART_EV_LAND) && g->trick;   /* a pirouette landed: its turbo sounds like the others */
        if ( ke & (KART_EV_LAND | KART_EV_JUMP) )
        {
            g->trick = (ke & KART_EV_TRICK) && !(ke & KART_EV_LAND);
        }
        if ( (ke & (KART_EV_MINITURBO | KART_EV_SLIP)) || spun )
        {
            post(s, SFX_MINITURBO);
        }
        if ( ke & KART_EV_PAD )
        {
            post(s, SFX_PAD);
        }
        if ( ie & ITEM_EV_BOX )
        {
            post(s, SFX_ROULETTE);
        }
        if ( ie & ITEM_EV_GOT )
        {
            post(s, SFX_GOT);
        }
        if ( ie & ITEM_EV_SEED )
        {
            post(s, SFX_SEED);
        }
        if ( ie & ITEM_EV_USE )
        {
            post(s, use_sound(g->item));
        }
        if ( ie & ITEM_EV_STRUCK )
        {
            post(s, SFX_ACORN_HIT);
        }
        if ( ie & ITEM_EV_HIT )
        {
            post(s, SFX_SPIN);
        }
    }
    if ( (GM_RACE == screen) && mine )
    {
        /* The engine: a level, not an event. The pause and every other screen silence it. */
        const kart_t *k = &x->k;
        const float top = race_stats((race_cc_t)r->cc).top;
        e.on = true;
        if ( 0.0f < top )
        {
            e.speed = fabsf(k->speed) / top;
        }
        else
        {
            e.speed = 0.0f;
        }
        e.boost = 0.0f < k->boost;
        e.star = 0.0f < k->star;
        e.drift = 0 != k->drift;
        e.charge = (int8_t)kart_charge_level(k);
        e.rough = (TK_GRASS == k->surface || TK_SAND == k->surface) && 0.0f >= k->hop && 0.15f < e.speed;
        e.air = 0.0f < k->hop;
    }
    sfx_engine(s, &e);
    g->item = x->item;
    g->screen = (uint8_t)screen;
}

void sfx_game_menu(sfx_game_t *g, sfx_t *s, int action, int screen_after)
{
    switch ( action )
    {
    case GM_TICK:
        if ( (GM_HUB == screen_after) || (GM_PAUSE == screen_after) )
        {
            post(s, SFX_MENU_BACK);
        }   /* a cup -> the hub, the pause */
        else if ( (GM_HUB == g->screen) && (GM_MENU == screen_after) )
        {
            post(s, SFX_MENU_SELECT);
        }
        else
        {
            post(s, SFX_MENU_MOVE);
        }
        break;
    case GM_START:
    case GM_RESUME: post(s, SFX_MENU_SELECT); break;
    case GM_QUIT_RACE: post(s, SFX_MENU_BACK); break;
    case GM_CUP_OVER: post(s, SFX_TROPHY); break;
    default: break;
    }
    g->screen = (uint8_t)screen_after;
}
