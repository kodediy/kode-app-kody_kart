/* SPDX-License-Identifier: GPL-3.0-or-later */
/**
 * @file hud.c
 * @brief hud_draw(): the place top left, the lap and time top right, big words in the middle.
 */
#include "hud.h"

#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>

#include "font.h"
#include "palette.h"
#include "render.h"

#define MAP_N    64                    /* the minimap is MAP_N x MAP_N pixels */
#define MAP_DIV  (TK_SIZE / MAP_N)     /* world texels per minimap pixel */
/* The Dot's bezel is thick and its corners round: nothing the player must read
 * goes nearer the edge than this (logical pixels; twice that on the glass). */
#define SAFE     16

#define MAP_X    SAFE
#define MAP_Y    (RD_H - MAP_N - SAFE)

/* What each minimap pixel is: 0 nothing, 1 road, 2 the road's edge, 3 the line. */
static uint8_t *s_map;   /* MAP_N * MAP_N: hud_minimap_memory()'s, or malloc'd at the first build */

void hud_minimap_memory(uint8_t *buf)
{
    s_map = buf;
}

uint32_t (*hud_clock_us)(void);
uint32_t hud_minimap_us;

void hud_minimap_build(const track_t *t)
{
    if ( !s_map )
    {
        s_map = malloc(MAP_N * MAP_N);
    }
    if ( !s_map )
    {
        return;
    }
    for ( int my = 0; MAP_N > my; my++ )
    {
        for ( int mx = 0; MAP_N > mx; mx++ )
        {
            /* Road if a fair share of the cell is road. */
            int road = 0, line = 0;
            for ( int y = my * MAP_DIV; (my + 1) * MAP_DIV > y; y += 2 )
            {
                for ( int x = mx * MAP_DIV; (mx + 1) * MAP_DIV > x; x += 2 )
                {
                    const uint8_t c = track_texel(t, x, y);
                    const tk_surface_t s = track_surface_of(c);
                    road += TK_ROAD == s || TK_CURB == s || TK_BOOST == s;
                    line += TK_C_CHECK_B == c || TK_C_CHECK_W == c;
                }
            }
            if ( line )
            {
                s_map[my * MAP_N + mx] = 3;
            }
            else if ( road * 4 >= (MAP_DIV / 2) * (MAP_DIV / 2) )
            {
                s_map[my * MAP_N + mx] = 1;
            }
            else
            {
                s_map[my * MAP_N + mx] = 0;
            }
        }
    }
    /* The edge: empty cells next to road. */
    for ( int my = 0; MAP_N > my; my++ )
    {
        for ( int mx = 0; MAP_N > mx; mx++ )
        {
            if ( s_map[my * MAP_N + mx] )
            {
                continue;
            }
            for ( int d = 0; 4 > d; d++ )
            {
                const int x = mx + (0 == d) - (1 == d), y = my + (2 == d) - (3 == d);
                if ( ((unsigned)x < MAP_N) && ((unsigned)y < MAP_N) && (s_map[y * MAP_N + x] & 1) )
                {
                    s_map[my * MAP_N + mx] = 2;
                    break;
                }
            }
        }
    }
}

static void dot(uint16_t *fb, int x, int y, int r, uint16_t c, uint16_t ring)
{
    for ( int dy = -r - 1; r + 1 >= dy; dy++ )
    {
        for ( int dx = -r - 1; r + 1 >= dx; dx++ )
        {
            const int X = x + dx, Y = y + dy, d2 = dx * dx + dy * dy;
            if ( (X < 0) || (Y < 0) || (X >= RD_W) || (Y >= RD_H) || ((r + 1) * (r + 1) < d2) )
            {
                continue;
            }
            if ( r * r >= d2 )
            {
                fb[Y * RD_W + X] = c;
            }
            else
            {
                fb[Y * RD_W + X] = ring;
            }
        }
    }
}

static void minimap(uint16_t *fb, const race_t *r, uint32_t now_ms)
{
    const uint16_t road = RGB565(0xE8E8EC), edge = RGB565(PAL_INK), line = RGB565(PAL_WHITE);
    for ( int my = 0; s_map && MAP_N > my; my++ )
    {
        for ( int mx = 0; MAP_N > mx; mx++ )
        {
            const uint8_t m = s_map[my * MAP_N + mx];
            if ( !m )
            {
                continue;
            }
            if ( 1 == m )
            {
                fb[(MAP_Y + my) * RD_W + MAP_X + mx] = road;
            }
            else if ( 2 == m )
            {
                fb[(MAP_Y + my) * RD_W + MAP_X + mx] = edge;
            }
            else
            {
                fb[(MAP_Y + my) * RD_W + MAP_X + mx] = line;
            }
        }
    }
    /* Rivals first, Kody on top, blinking. */
    for ( int i = r->n - 1; 0 <= i; i-- )
    {
        const racer_t *x = &r->r[i];
        if ( (0 == i) && ((now_ms / 250u) % 4u == 0u) )
        {
            continue;
        }
        const int px = MAP_X + (int)(x->k.x / MAP_DIV), py = MAP_Y + (int)(x->k.y / MAP_DIV);
        if ( 0 == i )
        {
            dot(fb, px, py, 2, RGB565(RD_CAST[x->who].fur[1]), RGB565(PAL_WHITE));
        }
        else
        {
            dot(fb, px, py, 1, RGB565(RD_CAST[x->who].fur[1]), RGB565(PAL_INK));
        }
    }
}

/** @brief The item in hand: a framed slot top centre; the roulette spins through the icons. */
static void item_slot(uint16_t *fb, const race_t *r, uint32_t now_ms)
{
    static const rd_item_sprite_t ICON[IT_COUNT] = {
        [IT_TURBO] = RD_TURBO, [IT_PEEL] = RD_PEEL, [IT_ACORN] = RD_ACORN, [IT_GOLDEN] = RD_GOLDEN,
    };
    const int S = 30, x0 = RD_W / 2 - S / 2, y0 = SAFE - 2;
    const uint16_t ink = RGB565(PAL_INK), rim = RGB565(PAL_WHITE), back = RGB565(0x2A2A30);
    for ( int y = 0; S > y; y++ )
    {
        for ( int x = 0; S > x; x++ )
        {
            const bool edge = 2 > x || 2 > y || S - 2 <= x || S - 2 <= y;
            const bool corner = (2 > x || S - 2 <= x) && (2 > y || S - 2 <= y);
            if ( corner )
            {
                continue;
            }
            if ( edge )
            {
                if ( (0 == x) || (0 == y) || (S - 1 == x) || (S - 1 == y) )
                {
                    fb[(y0 + y) * RD_W + x0 + x] = ink;
                }
                else
                {
                    fb[(y0 + y) * RD_W + x0 + x] = rim;
                }
            }
            else
            {
                fb[(y0 + y) * RD_W + x0 + x] = back;
            }
        }
    }
    const racer_t *me = &r->r[0];
    if ( IT_NONE == me->item )
    {
        return;
    }
    item_t shown = (item_t)me->item;
    if ( 0.0f < me->roll )
    {
        shown = (item_t)(IT_TURBO + (now_ms / 70u) % (IT_COUNT - 1));
    }
    int w, h;
    rd_icon_size(ICON[shown], &w, &h);
    int sc;
    if ( (w * 2 <= S - 6) && (h * 2 <= S - 6) )
    {
        sc = 2;
    }
    else
    {
        sc = 1;
    }
    rd_icon(fb, x0 + (S - w * sc) / 2, y0 + (S - h * sc) / 2, ICON[shown], sc);
    if ( 1 < me->stock )
    {
        char n[8];
        snprintf(n, sizeof n, "x%d", me->stock);
        font_draw(fb, RD_W, RD_H, x0 + S + 3, y0 + S - 8, n, 1, RGB565(PAL_WHITE), RGB565(PAL_INK));
    }
}

static const char *ordinal(int n)
{
    switch ( n )
    {
    case 1: return "ST";
    case 2: return "ND";
    case 3: return "RD";
    default: return "TH";
    }
}

void hud_time(char *out, size_t cap, float seconds)
{
    if ( !(0.0f < seconds) )
    {
        seconds = 0.0f;
    }   /* NaN too */
    unsigned cs = (unsigned)(seconds * 100.0f + 0.5f);
    if ( 59999u < cs )
    {
        cs = 59999u;
    }
    snprintf(out, cap, "%u:%02u.%02u", (cs / 6000u) % 10u, (cs / 100u) % 60u, cs % 100u);
}

void hud_draw(uint16_t *fb, const race_t *r, uint32_t now_ms)
{
    const uint16_t ink = RGB565(PAL_INK), white = RGB565(PAL_WHITE), yellow = RGB565(PAL_YELLOW);
    const racer_t *me = &r->r[0];
    char buf[24];

    /* The place: big, yellow when on the podium; it flashes for a moment when it changes. */
    snprintf(buf, sizeof buf, "%d", me->place);
    const bool fresh = RACE_RUNNING == r->phase && r->clock - me->place_at < 0.6f && 1 < r->n;
    uint16_t pc;
    if ( fresh && (now_ms / 80u) % 2u )
    {
        pc = white;
    }
    else if ( 3 >= me->place )
    {
        pc = yellow;
    }
    else
    {
        pc = white;
    }
    if ( fresh )
    {
        font_draw(fb, RD_W, RD_H, SAFE, SAFE, buf, 4, pc, (RGB565(PAL_KODY_BLUE)));
    }
    else
    {
        font_draw(fb, RD_W, RD_H, SAFE, SAFE, buf, 4, pc, ink);
    }
    font_draw(fb, RD_W, RD_H, SAFE + font_width(buf, 4) + 2, SAFE, ordinal(me->place), 2, pc, ink);

    /* The lap and the race clock. */
    int lap;
    if ( 1 > me->lap )
    {
        lap = 1;
    }
    else if ( me->lap > r->laps )
    {
        lap = r->laps;
    }
    else
    {
        lap = me->lap;
    }
    snprintf(buf, sizeof buf, "LAP %d/%d", lap, r->laps);
    font_draw(fb, RD_W, RD_H, RD_W - SAFE - font_width(buf, 1), SAFE + 1, buf, 1, white, ink);
    if ( me->finished )
    {
        hud_time(buf, sizeof buf, me->finish_time);
    }
    else
    {
        hud_time(buf, sizeof buf, r->clock);
    }
    font_draw(fb, RD_W, RD_H, RD_W - SAFE - font_width(buf, 1), SAFE + 11, buf, 1, white, ink);

    uint32_t m0;
    if ( hud_clock_us )
    {
        m0 = hud_clock_us();
    }
    else
    {
        m0 = 0;
    }
    minimap(fb, r, now_ms);
    if ( hud_clock_us )
    {
        hud_minimap_us = hud_clock_us() - m0;
    }
    else
    {
        hud_minimap_us = 0;
    }
    item_slot(fb, r, now_ms);

    /* Seeds, bottom right: gold once full. */
    snprintf(buf, sizeof buf, "x%d", me->k.seeds);
    const int sw = font_width(buf, 2), sy = RD_H - SAFE - 14;
    if ( KART_SEEDS_MAX <= me->k.seeds )
    {
        rd_icon(fb, RD_W - SAFE - sw - 18, sy - 2, RD_GOLDEN, 2);
    }
    else
    {
        rd_icon(fb, RD_W - SAFE - sw - 18, sy - 2, RD_SEED, 2);
    }
    if ( KART_SEEDS_MAX <= me->k.seeds )
    {
        font_draw(fb, RD_W, RD_H, RD_W - SAFE - sw, sy, buf, 2, yellow, ink);
    }
    else
    {
        font_draw(fb, RD_W, RD_H, RD_W - SAFE - sw, sy, buf, 2, white, ink);
    }

    /* The countdown, then GO! for a second. */
    const int count = race_count(r);
    if ( 0 < count )
    {
        snprintf(buf, sizeof buf, "%d", count);
        font_draw_centred(fb, RD_W, RD_H, RD_W / 2, 56, buf, 7, white, ink);
        /* How to drive, while there is time to read it. */
        if ( !me->cpu )
        {
            font_draw_centred(fb, RD_W, RD_H, RD_W / 2, 114, "HOLD TOP = GAS", 2, yellow, ink);
            font_draw_centred(fb, RD_W, RD_H, RD_W / 2, 134, "UP+TURN=DRIFT  BOT=ITEM", 1, white, ink);
        }
    }
    else if ( (RACE_RUNNING == r->phase) && (1.0f > r->clock) )
    {
        font_draw_centred(fb, RD_W, RD_H, RD_W / 2, 56, "GO!", 6, yellow, ink);
    }

    /* The signs. */
    if ( race_wrong_way(r) && ((now_ms / 300u) % 2u == 0u) )
    {
        font_draw_centred(fb, RD_W, RD_H, RD_W / 2, 64, "WRONG WAY", 2, RGB565(PAL_RED), white);
    }
    if ( (me->lap == r->laps) && (1 < r->laps) && (r->clock - me->lap_t0 < 2.5f) && !me->finished )
    {
        font_draw_centred(fb, RD_W, RD_H, RD_W / 2, 64, "FINAL LAP", 3, yellow, ink);
    }
    /* The lap just done, for two seconds after the line. */
    if ( (2 <= me->lap) && !me->finished && (r->clock - me->lap_t0 < 2.0f) && (0.0f < me->last_lap) )
    {
        char t[12];
        hud_time(t, sizeof t, me->last_lap);
        snprintf(buf, sizeof buf, "LAP %s", t);
        const bool best = me->best_lap + 1e-3f >= me->last_lap;
        if ( me->lap == r->laps )
        {
            if ( best )
            {
                font_draw_centred(fb, RD_W, RD_H, RD_W / 2, 92, buf, 2, yellow, ink);
            }
            else
            {
                font_draw_centred(fb, RD_W, RD_H, RD_W / 2, 92, buf, 2, white, ink);
            }
        }
        else
        {
            if ( best )
            {
                font_draw_centred(fb, RD_W, RD_H, RD_W / 2, 64, buf, 2, yellow, ink);
            }
            else
            {
                font_draw_centred(fb, RD_W, RD_H, RD_W / 2, 64, buf, 2, white, ink);
            }
        }
    }
    if ( me->finished )
    {
        font_draw_centred(fb, RD_W, RD_H, RD_W / 2, 56, "FINISH!", 4, white, ink);
    }
}
