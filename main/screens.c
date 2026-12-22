/* SPDX-License-Identifier: GPL-3.0-or-later */
/**
 * @file screens.c
 * @brief The hub, a cup's screen, pause and results, in the HUD's font and colours.
 *
 * The logical frame is RD_W x RD_H, doubled on the glass: a font at scale 2 is 28 px there, the floor for
 * anything the player has to read; scale 1 is for hints. Nothing sits in the glass's round corners
 * (radius 57 here, 114 on the glass).
 */
#include "screens.h"

#include <math.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "copas.h"
#include "font.h"
#include "hud.h"
#include "palette.h"
#include "render.h"
#include "track.h"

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

/**
 * @brief @p v, or 0 when it is below 0: where a clipped loop starts.
 * @param v The first row or column wanted.
 * @return The first one on the glass.
 */
static int at_least_0(int v)
{
    if ( 0 > v )
    {
        return 0;
    }
    return v;
}

/** @brief Darken rows y0..y1 to a third: a panel the words stand out on. */
static void shade(uint16_t *fb, int y0, int y1)
{
    for ( int y = at_least_0(y0); (y < y1) && (RD_H > y); y++ )
    {
        for ( int x = 0; RD_W > x; x++ )
        {
            const uint16_t c = fb[y * RD_W + x];
            fb[y * RD_W + x] = (uint16_t)(((c >> 2) & 0x39E7) + ((c >> 3) & 0x18E3));
        }
    }
}

/** @brief A filled box. */
static void fill(uint16_t *fb, int x0, int y0, int w, int h, uint16_t c)
{
    for ( int y = at_least_0(y0); (y0 + h > y) && (RD_H > y); y++ )
    {
        for ( int x = at_least_0(x0); (x0 + w > x) && (RD_W > x); x++ )
        {
            fb[y * RD_W + x] = c;
        }
    }
}

/** @brief A @p t-pixel frame round a box. */
static void frame(uint16_t *fb, int x, int y, int w, int h, int t, uint16_t c)
{
    fill(fb, x, y, w, t, c);
    fill(fb, x, y + h - t, w, t, c);
    fill(fb, x, y, t, h, c);
    fill(fb, x + w - t, y, t, h, c);
}

/** @brief Darken a box to a third (a dimmed tile). */
static void dim(uint16_t *fb, int x0, int y0, int w, int h)
{
    for ( int y = y0; y0 + h > y && RD_H > y; y++ )
    {
        for ( int x = x0; x0 + w > x && RD_W > x; x++ )
        {
            const uint16_t c = fb[y * RD_W + x];
            fb[y * RD_W + x] = (uint16_t)(((c >> 2) & 0x39E7) + ((c >> 3) & 0x18E3));
        }
    }
}

static uint16_t panel(void)
{
    return RGB565(0x24242C);
}

void screens_badge(uint16_t *fb, int x, int y, int cup, int scale)
{
    static const rd_item_sprite_t BADGE[] = { RD_CUP_ACORN, RD_CUP_SUNFLOWER, RD_CUP_COMET, RD_CUP_KODE };
    rd_icon(fb, x, y, BADGE[(unsigned)cup % (sizeof BADGE / sizeof BADGE[0])], scale);
}

static void plot(uint16_t *fb, int x, int y, uint16_t c)
{
    if ( ((unsigned)x < RD_W) && ((unsigned)y < RD_H) )
    {
        fb[y * RD_W + x] = c;
    }
}

static void line(uint16_t *fb, int x0, int y0, int x1, int y1, uint16_t c)
{
    const int dx = abs(x1 - x0), dy = abs(y1 - y0);
    int n;
    if ( dx > dy )
    {
        n = dx;
    }
    else
    {
        n = dy;
    }
    for ( int i = 0; i <= n; i++ )
    {
        int x = x0, y = y0;
        if ( n )
        {
            x = x0 + (x1 - x0) * i / n;
            y = y0 + (y1 - y0) * i / n;
        }
        plot(fb, x, y, c);
    }
}

void screens_thumb(uint16_t *fb, int x, int y, int w, int h, int circuit, uint16_t colour)
{
    /* The circuit's closed Catmull-Rom spline through its control points, a few samples a span. */
    enum { STEPS = 6, MAXP = 64 * STEPS };
    const tk_def_t *d = TK_ALL[(unsigned)circuit % TK_CIRCUITS];
    const int n = d->n_pts;
    if ( 3 > n )
    {
        return;
    }
    static float px[MAXP], py[MAXP];
    int m = 0;
    float x0 = 1e9f, y0 = 1e9f, x1 = -1e9f, y1 = -1e9f;
    for ( int i = 0; i < n && m + STEPS <= MAXP; i++ )
    {
        const tk_pt_t a = d->pts[(i + n - 1) % n], b = d->pts[i], c = d->pts[(i + 1) % n], e = d->pts[(i + 2) % n];
        for ( int s = 0; STEPS > s; s++, m++ )
        {
            const float t = (float)s / STEPS, t2 = t * t, t3 = t2 * t;
            px[m] = 0.5f * (2 * b.x + (-a.x + c.x) * t + (2 * a.x - 5 * b.x + 4 * c.x - e.x) * t2 + (-a.x + 3 * b.x - 3 * c.x + e.x) * t3);
            py[m] = 0.5f * (2 * b.y + (-a.y + c.y) * t + (2 * a.y - 5 * b.y + 4 * c.y - e.y) * t2 + (-a.y + 3 * b.y - 3 * c.y + e.y) * t3);
            if ( px[m] < x0 )
            {
                x0 = px[m];
            }
            if ( px[m] > x1 )
            {
                x1 = px[m];
            }
            if ( py[m] < y0 )
            {
                y0 = py[m];
            }
            if ( py[m] > y1 )
            {
                y1 = py[m];
            }
        }
    }
    const float k = fminf((float)(w - 6) / fmaxf(x1 - x0, 1.0f), (float)(h - 6) / fmaxf(y1 - y0, 1.0f));
    const float ox = (float)x + 0.5f * ((float)w - (x1 - x0) * k), oy = (float)y + 0.5f * ((float)h - (y1 - y0) * k);
    for ( int i = 0; i < m; i++ )
    {
        const int j = (i + 1) % m;
        const int ax = (int)(ox + (px[i] - x0) * k), ay = (int)(oy + (py[i] - y0) * k);
        const int bx = (int)(ox + (px[j] - x0) * k), by = (int)(oy + (py[j] - y0) * k);
        line(fb, ax, ay, bx, by, colour);
        line(fb, ax + 1, ay, bx + 1, by, colour);   /* two pixels wide: four on the glass */
    }
    const int sx = (int)(ox + (px[0] - x0) * k), sy = (int)(oy + (py[0] - y0) * k);
    fill(fb, sx - 1, sy - 1, 4, 3, yellow());
}

void screens_hub(uint16_t *fb, const game_t *g, uint32_t now_ms)
{
    shade(fb, 0, RD_H);
    /* KODY in Kody's blue, KART in yellow: the title's two colours. */
    const int wk = font_width("KODY ", 2), wt = wk + font_width("KART", 2);
    font_draw(fb, RD_W, RD_H, RD_W / 2 - wt / 2, 15, "KODY", 2, RGB565(PAL_KODY_BLUE), white());
    font_draw(fb, RD_W, RD_H, RD_W / 2 - wt / 2 + wk, 15, "KART", 2, yellow(), ink());
    const int sel = g->hub % GM_HUB_CELLS;
    int cups;
    if ( copa_count() < 4 )
    {
        cups = copa_count();
    }
    else
    {
        cups = 4;
    }
    for ( int c = 0; 4 > c; c++ )
    {
        const int x = 12 + (c % 2) * 93, y = 36 + (c / 2) * 60, w = 88, h = 57;
        fill(fb, x, y, w, h, panel());
        if ( c >= cups )
        {
            continue;
        }
        const bool on = c == sel;
        int bob;
        if ( on )
        {
            bob = (int)((now_ms / 160u) % 4u);
        }
        else
        {
            bob = 0;
        }
        if ( (1 == bob) || (2 == bob) )
        {
            screens_badge(fb, x + (w - 48) / 2, y + 4 - 1, c, 2);
        }
        else
        {
            screens_badge(fb, x + (w - 48) / 2, y + 4 - 0, c, 2);
        }
        if ( on )
        {
            frame(fb, x, y, w, h, 2, yellow());
        }
        else
        {
            dim(fb, x, y, w, h);
        }
    }
    const char *name;
    if ( sel < cups )
    {
        name = copa_name(sel);
    }
    else if ( GM_HUB_CREATE == sel )
    {
        name = "HOST A RACE";
    }
    else
    {
        name = "JOIN A FRIEND";
    }
    if ( name )
    {
        if ( sel < cups )
        {
            font_draw_centred(fb, RD_W, RD_H, RD_W / 2, 160, name, 2, (yellow()), ink());
        }
        else
        {
            font_draw_centred(fb, RD_W, RD_H, RD_W / 2, 160, name, 2, (white()), ink());
        }
    }
    else
    {
        if ( sel < cups )
        {
            font_draw_centred(fb, RD_W, RD_H, RD_W / 2, 160, "", 2, (yellow()), ink());
        }
        else
        {
            font_draw_centred(fb, RD_W, RD_H, RD_W / 2, 160, "", 2, (white()), ink());
        }
    }
    font_draw_centred(fb, RD_W, RD_H, RD_W / 2, 181, "WITH FRIENDS", 1, RGB565(PAL_WARM_GRAY), ink());
    static const char *const MP[] = { "CREATE", "JOIN" };
    for ( int i = 0; 2 > i; i++ )
    {
        const int x = 14 + i * 91, y = 191, w = 86, h = 22;
        const bool on = GM_HUB_CREATE + i == sel;
        if ( on )
        {
            fill(fb, x, y, w, h, (yellow()));
        }
        else
        {
            fill(fb, x, y, w, h, (panel()));
        }
        if ( on )
        {
            font_draw_centred(fb, RD_W, RD_H, x + w / 2, y + 4, MP[i], 2, (ink()), (yellow()));
        }
        else
        {
            font_draw_centred(fb, RD_W, RD_H, x + w / 2, y + 4, MP[i], 2, (white()), (ink()));
        }
    }
    font_draw_centred(fb, RD_W, RD_H, RD_W / 2, 222, "PAD: CHOOSE  TOP: GO", 1, white(), ink());
}

void screens_menu(uint16_t *fb, const game_t *g, const records_t *rec, uint32_t now_ms)
{
    shade(fb, 0, RD_H);
    const char *cup_name = copa_name(g->cup);
    if ( cup_name )
    {
        font_draw_centred(fb, RD_W, RD_H, RD_W / 2, 17, cup_name, 2, yellow(), ink());
    }
    else
    {
        font_draw_centred(fb, RD_W, RD_H, RD_W / 2, 17, "", 2, yellow(), ink());
    }
    const int sel = game_pick(g), races = copa_len(g->cup), cols = game_pick_columns(races);
    const bool blink = (now_ms / 300u) % 2u == 0u;
    /* GRAND PRIX: the cup's badge and the words, a pill. */
    {
        const bool on = GM_PICK_GP == sel;
        if ( on )
        {
            fill(fb, 20, 36, 165, 24, (yellow()));
        }
        else
        {
            fill(fb, 20, 36, 165, 24, (panel()));
        }
        screens_badge(fb, 24, 36, g->cup, 1);
        if ( on )
        {
            font_draw_centred(fb, RD_W, RD_H, 20 + 24 + (165 - 24) / 2, 41, "GRAND PRIX", 2, (ink()), (yellow()));
        }
        else
        {
            font_draw_centred(fb, RD_W, RD_H, 20 + 24 + (165 - 24) / 2, 41, "GRAND PRIX", 2, (white()), (ink()));
        }
    }
    /* The circuits: their shapes, numbered in the cup's order, a shorter second row in the middle. */
    const int pitch = (189 + 3) / cols;
    for ( int i = 0; i < races; i++ )
    {
        int x = 8 + (i % cols) * pitch;
        if ( cols <= i )
        {
            x += (2 * cols - races) * pitch / 2;
        }
        const int y = 66 + (i / cols) * 52, w = pitch - 3, h = 49;
        const bool on = i + 1 == sel;
        fill(fb, x, y, w, h, panel());
        const int k = copa_circuit(g->cup, i);
        if ( 0 <= k )
        {
            if ( on )
            {
                screens_thumb(fb, x + 2, y + 4, w - 4, h - 6, k, (white()));
            }
            else
            {
                screens_thumb(fb, x + 2, y + 4, w - 4, h - 6, k, (RGB565(0x8A8A92)));
            }
        }
        char num[12];
        snprintf(num, sizeof num, "%d", i + 1);
        if ( on )
        {
            font_draw(fb, RD_W, RD_H, x + 3, y + 3, num, 1, (yellow()), ink());
        }
        else
        {
            font_draw(fb, RD_W, RD_H, x + 3, y + 3, num, 1, (RGB565(PAL_WARM_GRAY)), ink());
        }
        if ( on )
        {
            frame(fb, x, y, w, h, 2, yellow());
        }
    }
    /* What the highlighted cell is: a circuit's name and record, the Grand Prix's six races, the engine. */
    char buf[32];
    if ( (1 <= sel) && (races >= sel) )
    {
        const int k = copa_circuit(g->cup, sel - 1);
        if ( 0 <= k )
        {
            font_draw_centred(fb, RD_W, RD_H, RD_W / 2, 172, (TK_ALL[k]->name), 2, white(), ink());
        }
        else
        {
            font_draw_centred(fb, RD_W, RD_H, RD_W / 2, 172, "", 2, white(), ink());
        }
        int m;
        if ( g->trial )
        {
            m = 1;
        }
        else
        {
            m = 0;
        }
        uint32_t best;
        if ( 0 <= k )
        {
            best = rec->best_race_cs[k % REC_CIRCUITS][m][g->cc % REC_CCS];
        }
        else
        {
            best = 0;
        }
        if ( best )
        {
            char t[12];
            hud_time(t, sizeof t, (float)best / 100.0f);
            snprintf(buf, sizeof buf, "RECORD %s", t);
            font_draw_centred(fb, RD_W, RD_H, RD_W / 2, 190, buf, 1, yellow(), ink());
        }
        else
        {
            if ( g->trial )
            {
                font_draw_centred(fb, RD_W, RD_H, RD_W / 2, 190, "A TIME TRIAL", 1,
                                  RGB565(PAL_WARM_GRAY), ink());
            }
            else
            {
                font_draw_centred(fb, RD_W, RD_H, RD_W / 2, 190, "A SINGLE RACE", 1,
                                  RGB565(PAL_WARM_GRAY), ink());
            }
        }
    }
    else if ( GM_PICK_GP == sel )
    {
        snprintf(buf, sizeof buf, "ALL %d RACES FOR POINTS", races);
        font_draw_centred(fb, RD_W, RD_H, RD_W / 2, 178, buf, 1, white(), ink());
    }
    static const char *const ENGINE[GM_ENGINES] = { "50CC", "100CC", "150CC", "50CC TRIAL", "100CC TRIAL", "150CC TRIAL" };
    const bool on = GM_PICK_ENGINE == sel;
    if ( on && blink )
    {
        snprintf(buf, sizeof buf, "< %s >", ENGINE[game_engine(g)]);
    }
    else
    {
        snprintf(buf, sizeof buf, "%s", ENGINE[game_engine(g)]);
    }
    if ( on )
    {
        font_draw_centred(fb, RD_W, RD_H, RD_W / 2, 204, buf, 2, (yellow()), ink());
    }
    else
    {
        font_draw_centred(fb, RD_W, RD_H, RD_W / 2, 204, buf, 2, (white()), ink());
    }
    font_draw_centred(fb, RD_W, RD_H, RD_W / 2, 226, "TOP: GO   BOT: BACK", 1, RGB565(PAL_WARM_GRAY), ink());
}

void screens_pause(uint16_t *fb)
{
    shade(fb, 0, RD_H);
    font_draw_centred(fb, RD_W, RD_H, RD_W / 2, 80, "PAUSED", 4, white(), ink());
    font_draw_centred(fb, RD_W, RD_H, RD_W / 2, 130, "TOP: RACE ON", 2, yellow(), ink());
    font_draw_centred(fb, RD_W, RD_H, RD_W / 2, 150, "BOT: GIVE UP", 2, white(), ink());
}

void screens_results(uint16_t *fb, const race_t *r, const game_t *g, uint32_t news, uint32_t now_ms)
{
    const bool cup = GM_GRAND_PRIX == g->mode;
    const bool blink = (now_ms / 250u) % 2u == 0u;
    shade(fb, 0, RD_H);
    const racer_t *me = &r->r[0];
    static const char *const ORD[] = { "", "1ST", "2ND", "3RD", "4TH", "5TH", "6TH" };
    char buf[32], t[12];
    if ( 1 == r->n )
    {
        /* A time trial: the clock is the result, then every lap. */
        font_draw_centred(fb, RD_W, RD_H, RD_W / 2, SAFE + 2, "TIME TRIAL", 2, white(), ink());
        hud_time(t, sizeof t, me->finish_time);
        font_draw_centred(fb, RD_W, RD_H, RD_W / 2, SAFE + 22, t, 4, yellow(), ink());
        hud_time(t, sizeof t, me->best_lap);
        snprintf(buf, sizeof buf, "BEST LAP %s", t);
        font_draw_centred(fb, RD_W, RD_H, RD_W / 2, 90, buf, 1, white(), ink());
        if ( (news & REC_NEW_RACE) && blink )
        {
            font_draw_centred(fb, RD_W, RD_H, RD_W / 2, 110, "NEW RECORD!", 2, yellow(), ink());
        }
        else if ( (news & REC_NEW_LAP) && blink )
        {
            font_draw_centred(fb, RD_W, RD_H, RD_W / 2, 110, "NEW BEST LAP!", 2, yellow(), ink());
        }
        if ( (now_ms / 500u) % 2u == 0u )
        {
            font_draw_centred(fb, RD_W, RD_H, RD_W / 2, RD_H - SAFE - 26, "TOP: AGAIN", 2, yellow(), ink());
        }
        font_draw_centred(fb, RD_W, RD_H, RD_W / 2, RD_H - SAFE - 8, "BOT: MENU", 1, white(), ink());
        return;
    }
    if ( 3 >= me->place )
    {
        font_draw_centred(fb, RD_W, RD_H, RD_W / 2, SAFE + 2, ORD[me->place], 5, (yellow()), ink());
    }
    else
    {
        font_draw_centred(fb, RD_W, RD_H, RD_W / 2, SAFE + 2, ORD[me->place], 5, (white()), ink());
    }
    /* Everyone in their place: a coloured dot, the name, the time (or still racing). */
    for ( int p = 1; p <= r->n; p++ )
    {
        for ( int i = 0; i < r->n; i++ )
        {
            const racer_t *x = &r->r[i];
            if ( x->place != p )
            {
                continue;
            }
            int y;
            if ( cup )
            {
                y = 74 + (p - 1) * 17;
            }
            else
            {
                y = 66 + (p - 1) * 17;
            }
            const bool mine = 0 == i;
            if ( x->finished )
            {
                hud_time(t, sizeof t, x->finish_time);
            }
            else
            {
                snprintf(t, sizeof t, "--:--.--");
            }
            if ( cup )
            {
                snprintf(buf, sizeof buf, "%d %-5s %s +%d", p, RD_CAST[x->who].name, t, game_points(p));
            }
            else
            {
                snprintf(buf, sizeof buf, "%d %-5s %s", p, RD_CAST[x->who].name, t);
            }
            int left = 48;   /* each table is as wide as its lines: in the middle */
            if ( cup )
            {
                left = 39;
            }
            const uint16_t fur = RGB565(RD_CAST[x->who].fur[1]);
            for ( int dy = 0; 7 > dy; dy++ )
            {
                for ( int dx = 0; 7 > dx; dx++ )
                {
                    fb[(y + dy) * RD_W + left + dx] = fur;
                }
            }
            if ( mine )
            {
                font_draw(fb, RD_W, RD_H, left + 12, y, buf, 1, (yellow()), ink());
            }
            else
            {
                font_draw(fb, RD_W, RD_H, left + 12, y, buf, 1, (white()), ink());
            }
        }
    }
    if ( 0.0f < me->best_lap )
    {
        hud_time(t, sizeof t, me->best_lap);
        snprintf(buf, sizeof buf, "BEST LAP %s", t);
        font_draw_centred(fb, RD_W, RD_H, RD_W / 2, 176, buf, 1, white(), ink());
    }
    if ( (news & REC_NEW_RACE) && blink )
    {
        font_draw_centred(fb, RD_W, RD_H, RD_W / 2, 190, "NEW RECORD!", 2, yellow(), ink());
    }
    else if ( (news & REC_NEW_LAP) && blink )
    {
        font_draw_centred(fb, RD_W, RD_H, RD_W / 2, 190, "NEW BEST LAP!", 2, yellow(), ink());
    }
    if ( cup )
    {
        const char *name = copa_name(g->cup);
        if ( name )
        {
            snprintf(buf, sizeof buf, "%s  RACE %d/%d", name, g->round + 1, copa_len(g->cup));
        }
        else
        {
            snprintf(buf, sizeof buf, "%s  RACE %d/%d", "GRAND PRIX", g->round + 1, copa_len(g->cup));
        }
        font_draw_centred(fb, RD_W, RD_H, RD_W / 2, 59, buf, 1, RGB565(PAL_WARM_GRAY), ink());
    }
    const char *next;
    if ( !cup )
    {
        next = "TOP: AGAIN";
    }
    else if ( game_cup_last(g) )
    {
        next = "TOP: STANDINGS";
    }
    else
    {
        next = "TOP: NEXT RACE";
    }
    if ( (now_ms / 500u) % 2u == 0u )
    {
        font_draw_centred(fb, RD_W, RD_H, RD_W / 2, RD_H - SAFE - 26, next, 2, yellow(), ink());
    }
    font_draw_centred(fb, RD_W, RD_H, RD_W / 2, RD_H - SAFE - 8, "BOT: MENU", 1, white(), ink());
}

#define CUP_X 53   /* the standings, 99 pixels wide, in the middle */

void screens_cup(uint16_t *fb, const game_t *g, uint32_t now_ms)
{
    shade(fb, 0, RD_H);
    const char *name = copa_name(g->cup);
    if ( name )
    {
        font_draw_centred(fb, RD_W, RD_H, RD_W / 2, SAFE + 2, name, 2, yellow(), ink());
    }
    else
    {
        font_draw_centred(fb, RD_W, RD_H, RD_W / 2, SAFE + 2, "GRAND PRIX", 2, yellow(), ink());
    }
    font_draw_centred(fb, RD_W, RD_H, RD_W / 2, SAFE + 20, "GRAND PRIX", 1, RGB565(PAL_WARM_GRAY), ink());
    /* Order by points; ties keep the racer's number. */
    int order[GM_RACERS];
    for ( int i = 0; GM_RACERS > i; i++ )
    {
        order[i] = i;
    }
    for ( int i = 1; GM_RACERS > i; i++ )
    {
        for ( int j = i; 0 < j && g->points[order[j]] > g->points[order[j - 1]]; j-- )
        {
            const int t = order[j];
            order[j] = order[j - 1];
            order[j - 1] = t;
        }
    }
    char buf[32];
    int mine = 0;
    for ( int p = 0; GM_RACERS > p; p++ )
    {
        const int i = order[p], y = 104 + p * 17;
        if ( 0 == i )
        {
            mine = p + 1;
        }
        snprintf(buf, sizeof buf, "%d %-5s %3d PTS", p + 1, RD_CAST[i].name, g->points[i]);
        const uint16_t fur = RGB565(RD_CAST[i].fur[1]);
        for ( int dy = 0; 7 > dy; dy++ )
        {
            for ( int dx = 0; 7 > dx; dx++ )
            {
                fb[(y + dy) * RD_W + CUP_X + dx] = fur;
            }
        }
        if ( 0 == i )
        {
            font_draw(fb, RD_W, RD_H, CUP_X + 12, y, buf, 1, (yellow()), ink());
        }
        else
        {
            font_draw(fb, RD_W, RD_H, CUP_X + 12, y, buf, 1, (white()), ink());
        }
    }
    /* The trophy: a golden seed for the winner, bobbing. */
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
        font_draw_centred(fb, RD_W, RD_H, RD_W / 2, 214, "KODY WINS THE CUP!", 1, yellow(), ink());
    }
    else
    {
        static const char *const ORD[] = { "", "1ST", "2ND", "3RD", "4TH", "5TH", "6TH" };
        snprintf(buf, sizeof buf, "KODY IS %s", ORD[mine]);
        if ( 3 >= mine )
        {
            font_draw_centred(fb, RD_W, RD_H, RD_W / 2, 64, buf, 2, (yellow()), ink());
        }
        else
        {
            font_draw_centred(fb, RD_W, RD_H, RD_W / 2, 64, buf, 2, (white()), ink());
        }
    }
    font_draw_centred(fb, RD_W, RD_H, RD_W / 2, RD_H - SAFE - 8, "TOP: MENU", 1, white(), ink());
}
