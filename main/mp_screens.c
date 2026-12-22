/* SPDX-License-Identifier: GPL-3.0-or-later */
/**
 * @file mp_screens.c
 * @brief Multiplayer's screens, in the menu's font, colours and layout.
 */
#include "mp_screens.h"

#include <stdbool.h>
#include <stdio.h>

#include "font.h"
#include "mp_cups.h"
#include "palette.h"
#include "render.h"
#include "screens.h"

#define SAFE 16

static uint16_t ink(void)
{
    return RGB565(PAL_INK);
}
static uint16_t white(void)
{
    return RGB565(PAL_WHITE);
}
static uint16_t yellow(void)
{
    return RGB565(PAL_YELLOW);
}
static uint16_t gray(void)
{
    return RGB565(PAL_WARM_GRAY);
}

/** @brief Darken rows y0..y1 to a third, as the menu does. */
static void shade(uint16_t *fb, int y0, int y1)
{
    int y_first = y0;
    if ( 0 > y_first )
    {
        y_first = 0;
    }
    for ( int y = y_first; (y < y1) && (RD_H > y); y++ )
    {
        for ( int x = 0; RD_W > x; x++ )
        {
            const uint16_t c = fb[y * RD_W + x];
            fb[y * RD_W + x] = (uint16_t)(((c >> 2) & 0x39E7) + ((c >> 3) & 0x18E3));
        }
    }
}

static void text(uint16_t *fb, int y, const char *s, int scale, uint16_t c)
{
    font_draw_centred(fb, RD_W, RD_H, RD_W / 2, y, s, scale, c, ink());
}

static void swatch(uint16_t *fb, int x, int y, int who)
{
    const uint16_t fur = RGB565(RD_CAST[who].fur[1]);
    for ( int dy = 0; 7 > dy; dy++ )
    {
        for ( int dx = 0; 7 > dx; dx++ )
        {
            fb[(y + dy) * RD_W + x + dx] = fur;
        }
    }
}

/** @brief A choice row: the label small, the value big, arrows blinking on the highlighted one. */
static void row(uint16_t *fb, int y, const char *label, const char *value, bool on, bool arrows, uint32_t now_ms)
{
    char buf[28];
    if ( label[0] )
    {
        text(fb, y, label, 1, gray());
    }
    if ( on && arrows && ((now_ms / 300u) % 2u == 0u) )
    {
        snprintf(buf, sizeof buf, "< %s >", value);
    }
    else
    {
        snprintf(buf, sizeof buf, "%s", value);
    }
    if ( on )
    {
        text(fb, y + 10, buf, 2, (yellow()));
    }
    else
    {
        text(fb, y + 10, buf, 2, (white()));
    }
}

void mp_screens_lobby(uint16_t *fb, const lobby_t *l, const char *status, uint32_t now_ms)
{
    shade(fb, 0, RD_H);
    const bool blink = (now_ms / 500u) % 2u == 0u;
    switch ( l->stage )
    {
    case LB_PICK:
        text(fb, 17, "MULTIPLAYER", 2, yellow());
        row(fb, 70, "", "HOST A RACE", 0 == l->pick, true, now_ms);
        row(fb, 104, "", "JOIN A RACE", 1 == l->pick, true, now_ms);
        text(fb, RD_H - SAFE - 20, "PAD: CHOOSE   TOP: GO", 1, white());
        text(fb, RD_H - SAFE - 8, "BOT: BACK", 1, gray());
        return;
    case LB_OPENING:
        text(fb, 17, "MULTIPLAYER", 2, yellow());
        if ( l->foreign )
        {
            text(fb, 74, "THE HOST HAS", 2, white());
            text(fb, 94, "ANOTHER VERSION", 2, white());
            text(fb, 126, "UPDATE KODY KART ON", 1, yellow());
            text(fb, 138, "BOTH KODES TO PLAY", 1, yellow());
            text(fb, 222, "BOT: BACK", 1, gray());
            return;
        }
        if ( l->host )
        {
            text(fb, 84, "OPENING", 2, white());
        }
        else
        {
            text(fb, 84, "LOOKING FOR", 2, white());
        }
        text(fb, 104, "A ROOM", 2, white());
        if ( blink )
        {
            text(fb, 126, "...", 2, yellow());
        }
        if ( l->host )
        {
            text(fb, 150, "YOUR FRIENDS PRESS JOIN", 1, gray());
        }
        else
        {
            text(fb, 150, "A FRIEND PRESSES CREATE", 1, gray());
        }
        if ( status && status[0] )
        {
            text(fb, 166, status, 1, yellow());
        }
        text(fb, 222, "BOT: GIVE UP", 1, gray());
        return;
    case LB_LOST:
        text(fb, 90, "THE HOST", 2, white());
        text(fb, 110, "LEFT", 2, white());
        text(fb, 222, "TOP: OK", 1, yellow());
        return;
    default:
        break;
    }
    /* The room: who is in (a swatch and a name each, yellow is me), what race, the engine, START. */
    const bool host = l->host;
    if ( host )
    {
        text(fb, 15, "YOUR ROOM", 2, yellow());
    }
    else
    {
        text(fb, 15, "FRIEND'S ROOM", 2, yellow());
    }
    for ( int s = 0; NET_PLAYERS > s; s++ )
    {
        const int x = 22 + (s % 2) * 92, y = 34 + (s / 2) * 17;
        if ( !((l->present >> s) & 1u) )
        {
            font_draw(fb, RD_W, RD_H, x + 14, y, "...", 2, gray(), ink());
            continue;
        }
        for ( int dy = 0; 12 > dy; dy++ )
        {
            for ( int dx = 0; 10 > dx; dx++ )
            {
                fb[(y + 1 + dy) * RD_W + x + dx] = RGB565(RD_CAST[s].fur[1]);
            }
        }
        if ( s == l->me )
        {
            font_draw(fb, RD_W, RD_H, x + 14, y, RD_CAST[s].name, 2, (yellow()), ink());
        }
        else
        {
            font_draw(fb, RD_W, RD_H, x + 14, y, RD_CAST[s].name, 2, (white()), ink());
        }
    }
    static const char *const CC[] = { "50CC", "100CC", "150CC" };
    const net_room_t *r = &l->room;
    char buf[32];
    const bool on_kind = host && LB_ROW_KIND == l->row, on_what = host && LB_ROW_WHAT == l->row;
    const char *kind;
    if ( r->cup_mode )
    {
        kind = "GRAND PRIX";
    }
    else
    {
        kind = "ONE RACE";
    }
    if ( on_kind && blink )
    {
        snprintf(buf, sizeof buf, "< %s >", kind);
    }
    else
    {
        snprintf(buf, sizeof buf, "%s", kind);
    }
    if ( on_kind )
    {
        text(fb, 90, buf, 2, (yellow()));
    }
    else
    {
        text(fb, 90, buf, 2, (white()));
    }
    /* The cup's badge, or the circuit's shape. */
    const int bx = RD_W / 2 - 30, by = 107, bw = 60, bh = 48;
    for ( int y = by; by + bh > y; y++ )
    {
        for ( int x = bx; bx + bw > x; x++ )
        {
            fb[y * RD_W + x] = RGB565(0x24242C);
        }
    }
    if ( r->cup_mode )
    {
        screens_badge(fb, RD_W / 2 - 24, by, r->cup, 2);
    }
    else
    {
        screens_thumb(fb, bx + 2, by + 3, bw - 4, bh - 6, r->circuit, white());
    }
    if ( on_what )
    {
        for ( int x = bx; bx + bw > x; x++ )
        {
            fb[by * RD_W + x] = fb[(by + bh - 1) * RD_W + x] = yellow();
        }
        for ( int y = by; by + bh > y; y++ )
        {
            fb[y * RD_W + bx] = fb[y * RD_W + bx + bw - 1] = yellow();
        }
        if ( blink )
        {
            font_draw(fb, RD_W, RD_H, bx - 20, by + 17, "<", 2, yellow(), ink());
            font_draw(fb, RD_W, RD_H, bx + bw + 10, by + 17, ">", 2, yellow(), ink());
        }
    }
    if ( r->cup_mode )
    {
        if ( on_what )
        {
            text(fb, 159, (mp_cup_name(r->cup)), 2, (yellow()));
        }
        else
        {
            text(fb, 159, (mp_cup_name(r->cup)), 2, (white()));
        }
    }
    else
    {
        if ( on_what )
        {
            text(fb, 159, (mp_circuit(r->circuit)->name), 2, (yellow()));
        }
        else
        {
            text(fb, 159, (mp_circuit(r->circuit)->name), 2, (white()));
        }
    }
    const bool on_cc = host && LB_ROW_CC == l->row;
    if ( on_cc && blink )
    {
        snprintf(buf, sizeof buf, "< %s >", CC[r->cc % 3]);
    }
    else
    {
        snprintf(buf, sizeof buf, "%s", CC[r->cc % 3]);
    }
    if ( on_cc )
    {
        text(fb, 177, buf, 2, (yellow()));
    }
    else
    {
        text(fb, 177, buf, 2, (white()));
    }
    int n = 0;
    for ( uint8_t m = l->present; m; m &= (uint8_t)(m - 1u) )
    {
        n++;
    }
    if ( host )
    {
        if ( 2 <= n )
        {
            if ( LB_ROW_START == l->row )
            {
                text(fb, 197, "> START! <", 2, (yellow()));
            }
            else
            {
                text(fb, 197, "START!", 2, (white()));
            }
        }
        else
        {
            if ( blink )
            {
                text(fb, 199, "WAITING FOR FRIENDS", 1, (white()));
            }
            else
            {
                text(fb, 199, "WAITING FOR FRIENDS", 1, (gray()));
            }
        }
        /* Alone: the keys and the network's name. With friends in: the keys, or what the host must know. */
        const bool say = status && status[0];
        if ( 2 > n )
        {
            text(fb, 211, "PAD: CHOOSE   TOP: GO", 1, white());
            if ( say )
            {
                text(fb, 222, status, 1, gray());
            }
            else
            {
                text(fb, 222, "BOT: CLOSE THE ROOM", 1, gray());
            }
        }
        else if ( say )
        {
            text(fb, 220, status, 1, yellow());
        }
        else
        {
            text(fb, 220, "PAD: CHOOSE   TOP: GO", 1, white());
        }
    }
    else
    {
        if ( NET_ROOM_RACING == r->racing )
        {
            if ( blink )
            {
                text(fb, 199, "A RACE IS ON: YOU'RE NEXT", 1, (white()));
            }
            else
            {
                text(fb, 199, "A RACE IS ON: YOU'RE NEXT", 1, (gray()));
            }
        }
        else
        {
            if ( blink )
            {
                text(fb, 199, "THE HOST CHOOSES", 1, (white()));
            }
            else
            {
                text(fb, 199, "THE HOST CHOOSES", 1, (gray()));
            }
        }
        text(fb, 222, "BOT: LEAVE", 1, gray());
    }
}

void mp_screens_results_note(uint16_t *fb, const lobby_t *l, uint32_t now_ms)
{
    if ( l->room.cup_mode )
    {
        /* The results' cup line counts a single player's Grand Prix: this cup's own name and length instead. */
        char buf[32];
        for ( int i = 0; 3 > i; i++ )
        {
            shade(fb, 57, 68);
        }
        snprintf(buf, sizeof buf, "%s  RACE %d/%d", mp_cup_name(l->room.cup), l->room.round + 1, mp_cup_len(l->room.cup));
        text(fb, 59, buf, 1, gray());
    }
    /* Over the results' own hints, which are a single player's. */
    shade(fb, RD_H - SAFE - 30, RD_H);
    shade(fb, RD_H - SAFE - 30, RD_H);
    const bool blink = (now_ms / 500u) % 2u == 0u;
    if ( !l->host )
    {
        if ( blink )
        {
            text(fb, RD_H - SAFE - 22, "THE HOST GOES ON", 1, (white()));
        }
        else
        {
            text(fb, RD_H - SAFE - 22, "THE HOST GOES ON", 1, (gray()));
        }
        text(fb, RD_H - SAFE - 8, "BOT: LEAVE", 1, gray());
        return;
    }
    if ( !l->can_next )
    {
        if ( blink )
        {
            text(fb, RD_H - SAFE - 22, "WAITING FOR EVERYONE", 1, (white()));
        }
        else
        {
            text(fb, RD_H - SAFE - 22, "WAITING FOR EVERYONE", 1, (gray()));
        }
    }
    else
    {
        const char *next;
        if ( !l->room.cup_mode )
        {
            next = "TOP: TO THE ROOM";
        }
        else if ( lobby_cup_last(l) )
        {
            next = "TOP: STANDINGS";
        }
        else
        {
            next = "TOP: NEXT RACE";
        }
        if ( blink )
        {
            text(fb, RD_H - SAFE - 26, next, 2, yellow());
        }
    }
    text(fb, RD_H - SAFE - 8, "BOT: ROOM", 1, gray());
}

#define CUP_X 53   /* the standings, 99 pixels wide, in the middle */

void mp_screens_cup(uint16_t *fb, const lobby_t *l, uint32_t now_ms)
{
    shade(fb, 0, RD_H);
    text(fb, SAFE + 2, mp_cup_name(l->room.cup), 2, yellow());
    int order[RACE_KARTS];
    for ( int i = 0; RACE_KARTS > i; i++ )
    {
        order[i] = i;
    }
    for ( int i = 1; RACE_KARTS > i; i++ )
    {
        for ( int j = i; 0 < j && l->room.points[order[j]] > l->room.points[order[j - 1]]; j-- )
        {
            const int t = order[j];
            order[j] = order[j - 1];
            order[j - 1] = t;
        }
    }
    char buf[32];
    int mine = 0;
    bool friends = false, rivals = false;
    for ( int p = 0; RACE_KARTS > p; p++ )
    {
        const int i = order[p], y = 100 + p * 16;
        if ( i == l->me )
        {
            mine = p + 1;
        }
        const bool friend = (l->room.people >> i) & 1u;
        rivals = rivals || !friend;
        if ( friend && (i != l->me) )
        {
            friends = true;
            snprintf(buf, sizeof buf, "%d %-5s %3d PTS%s", p + 1, RD_CAST[i].name, l->room.points[i], " *");
        }
        else
        {
            snprintf(buf, sizeof buf, "%d %-5s %3d PTS%s", p + 1, RD_CAST[i].name, l->room.points[i], "");
        }
        swatch(fb, CUP_X, y, i);
        if ( i == l->me )
        {
            font_draw(fb, RD_W, RD_H, CUP_X + 12, y, buf, 1, (yellow()), ink());
        }
        else
        {
            font_draw(fb, RD_W, RD_H, CUP_X + 12, y, buf, 1, (white()), ink());
        }
    }
    if ( 1 == mine )
    {
        const int bob = (int)((now_ms / 120u) % 4u);
        if ( 3 == bob )
        {
            rd_icon(fb, RD_W / 2 - 14, 50 + 1, RD_GOLDEN, 4);
        }
        else
        {
            rd_icon(fb, RD_W / 2 - 14, 50 + bob, RD_GOLDEN, 4);
        }
        text(fb, 212, "YOU WIN THE CUP!", 1, yellow());
    }
    else
    {
        static const char *const ORD[] = { "", "1ST", "2ND", "3RD", "4TH", "5TH", "6TH" };
        snprintf(buf, sizeof buf, "YOU ARE %s", ORD[mine]);
        if ( 3 >= mine )
        {
            text(fb, 64, buf, 2, (yellow()));
        }
        else
        {
            text(fb, 64, buf, 2, (white()));
        }
    }
    if ( friends && rivals )
    {
        text(fb, 200, "* A FRIEND", 1, gray());   /* all six people: nothing to tell apart */
    }
    if ( l->host )
    {
        text(fb, RD_H - SAFE - 8, "TOP: ROOM", 1, white());
    }
    else
    {
        text(fb, RD_H - SAFE - 8, "THE HOST GOES ON", 1, white());
    }
}
