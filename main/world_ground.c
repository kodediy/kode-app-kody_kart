/* SPDX-License-Identifier: GPL-3.0-or-later */
/**
 * @file world_ground.c
 * @brief The worlds' ground (worlds.h): the pattern beyond the walls, the marks on the road and the colours.
 */
#include <math.h>
#include <stdlib.h>

#include "worlds.h"

#define MASK (WORLD_TILE - 1)

static uint32_t hash2(int x, int y)
{
    uint32_t h = (uint32_t)x * 374761393u + (uint32_t)y * 668265263u;
    h = (h ^ (h >> 13)) * 1274126177u;
    return h ^ (h >> 16);
}

/** @brief One of the four running tones, from @p first on. */
static uint8_t run(int first, int at)
{
    return (uint8_t)(first + (at & 3));
}

/** @brief A wave of straight lines, @p period long, 0 to half of it and back. */
static int zigzag(int at, int period)
{
    const int u = ((at % period) + period) % period;
    if ( period / 2 < u )
    {
        return period - u;
    }
    return u;
}

static bool in_box(int x, int y, int x0, int y0, int w, int h)
{
    return (x0 <= x) && (x0 + w > x) && (y0 <= y) && (y0 + h > y);
}

/* ---- inside the Kode: a circuit board -------------------------------------- */

/** @brief A chip lying on the board: a black body, a dot at its corner, silver legs on two sides. */
static uint8_t board_chip(int x, int y, int x0, int y0, int w, int h)
{
    if ( in_box(x, y, x0, y0, w, h) )
    {
        const int dx = x - x0 - 5, dy = y - y0 - 5;
        if ( 5 >= dx * dx + dy * dy )
        {
            return TK_C_DECO2;
        }
        return TK_C_FOREST2;
    }
    if ( in_box(x, y, x0, y0 - 4, w, h + 8) && (2 > (x - x0) % 5) )
    {
        return TK_C_DECO2;
    }
    return TK_C_COUNT;
}

static uint8_t board(int x, int y)
{
    uint8_t c = board_chip(x, y, 14, 70, 45, 30);
    if ( TK_C_COUNT == c )
    {
        c = board_chip(x, y, 86, 18, 25, 20);
    }
    if ( TK_C_COUNT != c )
    {
        return c;
    }
    /* Two small parts, a tin end each side. */
    static const uint8_t SMD[][2] = { { 70, 52 }, { 100, 108 }, { 30, 20 } };
    for ( unsigned i = 0; sizeof SMD / sizeof SMD[0] > i; i++ )
    {
        if ( in_box(x, y, SMD[i][0], SMD[i][1], 14, 7) )
        {
            const int in = x - SMD[i][0];
            if ( (4 > in) || (10 <= in) )
            {
                return TK_C_DECO2;
            }
            return TK_C_FOREST2;
        }
    }
    /* Holes through the board, a copper ring round each. */
    const int cx = x >> 5, cy = y >> 5;
    const uint32_t hole = hash2(cx, cy + 31);
    if ( 0u != (hole & 3u) )
    {
        const int dx = (x & 31) - 8 - (int)(hole >> 4 & 15u), dy = (y & 31) - 8 - (int)(hole >> 9 & 15u);
        const int d2 = dx * dx + dy * dy;
        if ( 4 >= d2 )
        {
            return TK_C_FOREST2;
        }
        if ( 18 >= d2 )
        {
            return TK_C_DECO;
        }
    }
    /* Copper in bundles that run along, jog at 45 degrees and run on. */
    int jog = 0;
    if ( (24 <= x) && (56 > x) )
    {
        jog = x - 24;
    }
    else if ( (56 <= x) && (88 > x) )
    {
        jog = 32;
    }
    else if ( (88 <= x) && (120 > x) )
    {
        jog = 120 - x;
    }
    const int v = (y + jog) & MASK, lane = v >> 3;
    if ( (3 > (v & 7)) && (4u > (hash2(lane, 5) & 7u)) )
    {
        if ( 0u == (hash2(lane, 9) & 1u) )
        {
            return run(TK_C_FLOW1, (x >> 3) + lane);
        }
        return TK_C_DECO;
    }
    return TK_C_FOREST;
}

/* ---- the city from above --------------------------------------------------- */

static uint8_t city(int x, int y)
{
    const int u = x & 63, v = y & 63;
    /* Streets, cars both ways. */
    if ( (12 > u) || (12 > v) )
    {
        if ( (12 > u) && (12 > v) )
        {
            return TK_C_DECO;
        }
        int along = y, across = u;
        if ( 12 > v )
        {
            along = x;
            across = v;
        }
        if ( (3 == across) || (4 == across) )
        {
            return run(TK_C_FLOW1, along >> 2);
        }
        if ( (8 == across) || (9 == across) )
        {
            return run(TK_C_FLOW1, 3 - (along >> 2));
        }
        return TK_C_DECO;
    }
    /* A roof: a lit edge, then windows, a pool or a landing pad. */
    const uint32_t h = hash2(x >> 6, (y >> 6) + 3);
    if ( (14 > u) || (62 <= u) || (14 > v) || (62 <= v) )
    {
        return TK_C_DECO2;
    }
    const int dx = u - 38, dy = v - 38;
    if ( 0u == (h & 3u) )
    {
        const int d2 = dx * dx + dy * dy;
        if ( ((225 > d2) && (169 < d2)) || ((2 > abs(dy)) && (7 > abs(dx))) || ((8 > abs(dy)) && (6 <= abs(dx)) && (8 > abs(dx))) )
        {
            return TK_C_FOREST2;
        }
        return TK_C_FOREST;
    }
    if ( (1u == (h & 3u)) && (12 > abs(dx)) && (8 > abs(dy)) )
    {
        return TK_C_WATER;
    }
    if ( (2 > (u % 6)) && (3 > (v % 7)) && (0u != (hash2(x / 6, y / 7) & 3u)) )
    {
        return TK_C_FOREST2;
    }
    return TK_C_FOREST;
}

/* ---- cells: the lava's cracks and the light on the sea floor ----------------- */

#define SEEDS 4   /* cells along each side of the tile */

/** @brief How far (x, y) is from the border between its two nearest cells, texels; the tile wraps. */
static float to_border(int x, int y, int salt, int *cell)
{
    const int size = WORLD_TILE / SEEDS;
    float d1 = 1e9f, d2 = 1e9f;
    for ( int j = -1; 1 >= j; j++ )
    {
        for ( int i = -1; 1 >= i; i++ )
        {
            const int cx = x / size + i, cy = y / size + j;
            const uint32_t h = hash2((cx + SEEDS) % SEEDS + salt, (cy + SEEDS) % SEEDS);
            const float dx = (float)(cx * size + 3 + (int)(h % (uint32_t)(size - 6)) - x);
            const float dy = (float)(cy * size + 3 + (int)((h >> 8) % (uint32_t)(size - 6)) - y);
            const float d = sqrtf(dx * dx + dy * dy);
            if ( d1 > d )
            {
                d2 = d1;
                d1 = d;
                *cell = (int)(h >> 16);
            }
            else if ( d2 > d )
            {
                d2 = d;
            }
        }
    }
    return 0.5f * (d2 - d1);
}

static uint8_t lava(int x, int y)
{
    int cell = 0;
    const float d = to_border(x, y, 40, &cell);
    if ( 1.9f > d )
    {
        return run(TK_C_FLOW1, (x + 2 * y) >> 4);
    }
    if ( 3.2f > d )
    {
        return TK_C_DECO;    /* the crack's hot lip */
    }
    if ( (0 == cell % 5) && (7.0f < d) )
    {
        return TK_C_DECO2;   /* a slab still red inside */
    }
    if ( 0u == (hash2(x >> 1, y >> 1) & 7u) )
    {
        return TK_C_FOREST2;
    }
    return TK_C_FOREST;
}

static uint8_t sea_floor(int x, int y)
{
    int cell = 0;
    const float d = to_border(x, y, 77, &cell);
    /* Gardens of coral, round heads of three sizes. */
    static const uint8_t HEADS[][3] = { { 22, 30, 9 }, { 34, 38, 6 }, { 92, 84, 11 }, { 78, 94, 6 }, { 104, 98, 5 }, { 60, 118, 5 } };
    for ( unsigned i = 0; sizeof HEADS / sizeof HEADS[0] > i; i++ )
    {
        const int dx = x - HEADS[i][0], dy = y - HEADS[i][1], r = HEADS[i][2], d2 = dx * dx + dy * dy;
        if ( r * r >= d2 )
        {
            if ( ((r - 2) * (r - 2) < d2) || (0 == ((dx * dx + 3 * dy * dy) >> 3) % 3) )
            {
                return TK_C_DECO;
            }
            return TK_C_DECO2;
        }
    }
    if ( 1.1f > d )
    {
        return run(TK_C_FLOW1, (x - y) >> 4);   /* the light through the waves */
    }
    /* Ripples in the sand. */
    const int bend = (int)lrintf(3.0f * sinf((float)x * (2.0f * (float)M_PI * 2.0f / WORLD_TILE)));
    if ( 2 > ((y + bend + WORLD_TILE) & 7) )
    {
        return TK_C_FOREST2;
    }
    return TK_C_FOREST;
}

void world_tile(int theme, uint8_t *tile)
{
    for ( int y = 0; WORLD_TILE > y; y++ )
    {
        for ( int x = 0; WORLD_TILE > x; x++ )
        {
            uint8_t c;
            switch ( theme )
            {
            case TK_THEME_KODE: c = board(x, y); break;
            case TK_THEME_NEON: c = city(x, y); break;
            case TK_THEME_VOLCANO: c = lava(x, y); break;
            default: c = sea_floor(x, y); break;
            }
            tile[y * WORLD_TILE + x] = c;
        }
    }
}

uint8_t world_road(const tk_def_t *d, int s, int o)
{
    const int a = abs(o), hw = d->half_w;
    switch ( d->theme )
    {
    case TK_THEME_KODE:
        /* The road is a bus: a pair of copper lines each side, pulses running on the inner ones. */
        if ( hw - 5 == a )
        {
            return TK_C_LANE;
        }
        if ( hw - 8 == a )
        {
            return run(TK_C_GLOW1, s / 10);
        }
        break;
    case TK_THEME_NEON:
        /* A wet street: a broken line down the middle, the signs' light lying on the water. */
        if ( (0 == o) && (12 > s % 28) )
        {
            return TK_C_LINE;
        }
        if ( 0u == hash2(s / 11 + o * 3, o) % 6u )
        {
            const int patch = (int)(hash2(s / 46, (0 < o) + 2) % 5u);
            if ( 2 > patch )
            {
                return TK_C_LANE;
            }
            if ( 2 == patch )
            {
                return run(TK_C_GLOW1, s / 11);
            }
        }
        break;
    case TK_THEME_VOLCANO:
        /* Slabs of cooled lava, the heat still in their joints. */
        if ( ((s % 26) == ((13 + o * o / 20) % 26)) || ((0 == (o + 60) % 15) && (0u != (hash2(s / 26, o) & 1u))) )
        {
            if ( 0u == (hash2(s / 26, o / 5) & 3u) )
            {
                return run(TK_C_GLOW1, s / 13 + o / 6);
            }
            return TK_C_LANE;
        }
        break;
    default:
        /* Flat stones and the ripples' light over them. */
        {
            const int w = zigzag(3 * s + 7 * o, 90) / 4;
            if ( 0 == (s + w + 900) % 19 )
            {
                return run(TK_C_GLOW1, s / 19 + o / 7);
            }
            if ( (0 == (s + 2 * o + 90) % 31) && (0u != (hash2(s / 31, o / 9) & 3u)) )
            {
                return TK_C_LANE;
            }
        }
        break;
    }
    return TK_C_COUNT;
}

uint8_t world_verge(const tk_def_t *d, int s, int o)
{
    const int in = abs(o) - d->half_w;   /* texels in from the road */
    bool mark;
    switch ( d->theme )
    {
    case TK_THEME_KODE:   /* the white print on the board: a line, and the pads of what was never soldered */
        mark = (d->verge - 3 == in) || ((5 <= in) && (8 >= in) && (2 > s % 7) && (0u == hash2(s / 42, 0 < o) % 3u));
        break;
    case TK_THEME_NEON:   /* paving stones */
        mark = (0 == s % 9) || (0 == in % 6);
        break;
    case TK_THEME_VOLCANO:   /* embers in the ash */
        mark = 0u == hash2(s, o) % 23u;
        break;
    default:   /* ripples, a shell here and there */
        mark = (0 == (s + zigzag(in, 10)) % 10) || (0u == hash2(s / 2, o / 2) % 97u);
        break;
    }
    if ( mark )
    {
        return TK_C_VERGE;
    }
    return TK_C_COUNT;
}

/** @brief A world's colours; what it leaves at 0 stays as in the park. */
static const uint32_t COLOURS[TK_THEMES - TK_THEME_KODE][TK_C_COUNT] = {
    [TK_THEME_KODE - TK_THEME_KODE] = {
        [TK_C_ASPHALT] = 0x20262E, [TK_C_ASPHALT2] = 0x272E37, [TK_C_LINE] = 0xF6C860,
        [TK_C_CURB_R] = 0xF0A020, [TK_C_CURB_W] = 0xFFF0C0,
        [TK_C_GRASS] = 0x0F8A5C, [TK_C_GRASS2] = 0x0C7E54, [TK_C_VERGE] = 0xD8F0DC,
        [TK_C_SAND] = 0xB8C0C8, [TK_C_SAND2] = 0x98A2AC,   /* solder */
        [TK_C_WALL_R] = 0xF2B33A, [TK_C_WALL_W] = 0x14181C,   /* a row of gold pins */
        [TK_C_SHORE] = 0x0A5A3E, [TK_C_FOREST] = 0x07523A, [TK_C_FOREST2] = 0x101418,
        [TK_C_DECO] = 0xC8842C, [TK_C_DECO2] = 0xC4CCD4,
        [TK_C_FLOW1] = 0xC8842C, [TK_C_FLOW2] = 0xE8A840, [TK_C_FLOW3] = 0xFFF4B8, [TK_C_FLOW4] = 0xE8A840,
        [TK_C_LANE] = 0x8A6428,
        [TK_C_GLOW1] = 0x1E5A60, [TK_C_GLOW2] = 0x2A9AA0, [TK_C_GLOW3] = 0x7CFFF0, [TK_C_GLOW4] = 0x2A9AA0,
    },
    [TK_THEME_NEON - TK_THEME_KODE] = {
        [TK_C_ASPHALT] = 0x262A40, [TK_C_ASPHALT2] = 0x2E334C, [TK_C_LINE] = 0xFFD84A,
        [TK_C_CURB_R] = 0xFF3FA4, [TK_C_CURB_W] = 0xF4F0FF,
        [TK_C_GRASS] = 0x5A5880, [TK_C_GRASS2] = 0x525076, [TK_C_VERGE] = 0x3E3C60,
        [TK_C_SAND] = 0x3A8C9C, [TK_C_SAND2] = 0x8CE4F0,   /* a deep puddle */
        [TK_C_WALL_R] = 0x20E0D8, [TK_C_WALL_W] = 0x0E6A86,
        [TK_C_SHORE] = 0x2C2850, [TK_C_FOREST] = 0x241A48, [TK_C_FOREST2] = 0xFFC95A,
        [TK_C_WATER] = 0x1890C8, [TK_C_WATER2] = 0x58D8FF,
        [TK_C_DECO] = 0x100E22, [TK_C_DECO2] = 0xD03A98,
        [TK_C_FLOW1] = 0x100E22, [TK_C_FLOW2] = 0x100E22, [TK_C_FLOW3] = 0xFFE9A8, [TK_C_FLOW4] = 0xE8344A,
        [TK_C_LANE] = 0x8A2E78,
        [TK_C_GLOW1] = 0x1E6C88, [TK_C_GLOW2] = 0x2890A8, [TK_C_GLOW3] = 0x38B8C8, [TK_C_GLOW4] = 0x2890A8,
    },
    [TK_THEME_VOLCANO - TK_THEME_KODE] = {
        [TK_C_ASPHALT] = 0x5E5458, [TK_C_ASPHALT2] = 0x665C60, [TK_C_LINE] = 0xE8D8C8,
        [TK_C_CURB_R] = 0xFF7A1A, [TK_C_CURB_W] = 0x2A1E22,
        [TK_C_GRASS] = 0x8C7468, [TK_C_GRASS2] = 0x826A5E, [TK_C_VERGE] = 0xE87838,   /* ash */
        [TK_C_SAND] = 0xC83A14, [TK_C_SAND2] = 0xFF9A2C,   /* hot gravel */
        [TK_C_WALL_R] = 0x3A2A2E, [TK_C_WALL_W] = 0xFFB040,
        [TK_C_SHORE] = 0x3E2A2A, [TK_C_FOREST] = 0x2C2024, [TK_C_FOREST2] = 0x382A2E,
        [TK_C_WATER] = 0xFF6A14, [TK_C_WATER2] = 0xFFC83C,   /* a lake of lava */
        [TK_C_DECO] = 0x9C2A10, [TK_C_DECO2] = 0x4E2420,
        [TK_C_FLOW1] = 0xE8400C, [TK_C_FLOW2] = 0xFF6A14, [TK_C_FLOW3] = 0xFFB62C, [TK_C_FLOW4] = 0xFF6A14,
        [TK_C_LANE] = 0x40363A,
        [TK_C_GLOW1] = 0x8A3018, [TK_C_GLOW2] = 0xB84418, [TK_C_GLOW3] = 0xE86A1C, [TK_C_GLOW4] = 0xB84418,
    },
    [TK_THEME_SEA - TK_THEME_KODE] = {
        [TK_C_ASPHALT] = 0x5A7CA8, [TK_C_ASPHALT2] = 0x6486B2, [TK_C_LINE] = 0xE8FFF8,
        [TK_C_CURB_R] = 0xFF7A68, [TK_C_CURB_W] = 0xFFF4E4,
        [TK_C_GRASS] = 0xD8D49C, [TK_C_GRASS2] = 0xCECA90, [TK_C_VERGE] = 0xF0ECBC,
        [TK_C_SAND] = 0x3C8A5C, [TK_C_SAND2] = 0x58AE74,   /* weed */
        [TK_C_WALL_R] = 0xE85A8C, [TK_C_WALL_W] = 0xFFD0C4,   /* a hedge of coral */
        [TK_C_SHORE] = 0x3AA49C, [TK_C_FOREST] = 0x1C7C96, [TK_C_FOREST2] = 0x24889E,
        [TK_C_WATER] = 0x0E3C6C, [TK_C_WATER2] = 0x1C5A90,   /* the deep */
        [TK_C_DECO] = 0xB44CB0, [TK_C_DECO2] = 0xFF9470,
        [TK_C_FLOW1] = 0x2890A4, [TK_C_FLOW2] = 0x48B0BC, [TK_C_FLOW3] = 0x90E8DC, [TK_C_FLOW4] = 0x48B0BC,
        [TK_C_LANE] = 0x46648E,
        [TK_C_GLOW1] = 0x5488A6, [TK_C_GLOW2] = 0x6CA4BC, [TK_C_GLOW3] = 0x90C8D4, [TK_C_GLOW4] = 0x6CA4BC,
    },
};

uint32_t world_colour(int theme, int c)
{
    return COLOURS[theme - TK_THEME_KODE][c];
}

uint32_t world_haze(int theme)
{
    static const uint32_t HAZE[] = { 0x3E8C74, 0x6A3488, 0xA04028, 0x3CA0B8 };
    return HAZE[theme - TK_THEME_KODE];
}
