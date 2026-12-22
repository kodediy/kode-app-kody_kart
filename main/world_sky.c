/* SPDX-License-Identifier: GPL-3.0-or-later */
/**
 * @file world_sky.c
 * @brief The worlds' skies (worlds.h), pixel by pixel: the horizon's landmark in the middle of the panorama, two
 *        layers of skyline round it. Drawn once a circuit into the panorama (render.c), so it may take its time.
 */
#include <math.h>
#include <stdlib.h>

#include "worlds.h"

static uint32_t hash2(int x, int y)
{
    uint32_t h = (uint32_t)x * 374761393u + (uint32_t)y * 668265263u;
    h = (h ^ (h >> 13)) * 1274126177u;
    return h ^ (h >> 16);
}

/** @brief @p a towards @p b, @p f 0 to 1. */
static uint32_t blend(uint32_t a, uint32_t b, float f)
{
    const float k = fminf(1.0f, fmaxf(0.0f, f));
    uint32_t out = 0;
    for ( int sh = 0; 16 >= sh; sh += 8 )
    {
        const float ca = (float)(a >> sh & 255u), cb = (float)(b >> sh & 255u);
        out |= (uint32_t)(ca + (cb - ca) * k + 0.5f) << sh;
    }
    return out;
}

/** @brief Three stops from the top to the horizon. */
static uint32_t gradient(uint32_t top, uint32_t mid, uint32_t low, float down)
{
    if ( 0.5f > down )
    {
        return blend(top, mid, 2.0f * down);
    }
    return blend(mid, low, 2.0f * down - 1.0f);
}

/* Where on the panorama each world's landmark stands: ahead of its circuit's best straight (straight ahead is half a
 * screen on from the column of the eye's heading). */
#define KODE_AT    462   /* due west: through the cable */
#define NEON_AT    282   /* due south: down the avenue */
#define VOLCANO_AT 75    /* due east: ahead of the start, clear of the item's box */
#define SEA_AT     642   /* due north: ahead of the start */

/** @brief How far column @p p is from @p at, the short way round, signed. */
static int from(int p, int at, int round)
{
    int d = (p - at) % round;
    if ( round / 2 < d )
    {
        d -= round;
    }
    if ( -round / 2 > d )
    {
        d += round;
    }
    return d;
}

/** @brief The light of the socket's mouth: a rounded slot, how far outside it (x, y) is. */
static float slot(float x, float y, float half, float r)
{
    const float dx = fmaxf(0.0f, fabsf(x) - half);
    return sqrtf(dx * dx + y * y) - r;
}

/* Inside the case: chips and cans stand like a town, the light of the USB socket pours in from outside. */
static uint32_t kode_sky(int p, int up, int round, int high)
{
    const float down = 1.0f - (float)up / (float)high;
    const float x = (float)from(p, KODE_AT, round), y = (float)up - 40.0f;
    const float out = slot(x, y, 42.0f, 17.0f);
    /* The town in front: a lot every 24 columns. */
    const int lot = p / 24, u = p % 24;
    const uint32_t h = hash2(lot, 11);
    const bool open = 78.0f > fabsf(x);   /* nothing tall before the socket */
    int tall = 9 + (int)(h % 13u);
    if ( open )
    {
        tall = 6 + (int)(h % 4u);
    }
    if ( (1 <= u) && (22 >= u) && (up < tall) )
    {
        switch ( (h >> 8) % 3u )
        {
        case 0:   /* a chip on its legs */
            if ( 3 > up )
            {
                if ( 1 > u % 3 )
                {
                    return 0xC4CCD4u;
                }
                return 0x062A20u;
            }
            if ( tall - 1 == up )
            {
                return 0x5A6672u;
            }
            if ( (tall - 4 == up) && (3 < u) && (12 > u) )
            {
                return 0x8A96A2u;
            }
            return 0x161B22u;
        case 1:   /* a can */
            if ( (tall - 2 <= up) )
            {
                return 0xD8DEE6u;
            }
            if ( 5 > u )
            {
                return 0x5C8CE0u;
            }
            if ( 17 < u )
            {
                return 0xAAB4C0u;
            }
            return 0x28489Cu;
        default:   /* a coil */
            if ( 2 > (u + up / 3) % 4 )
            {
                return 0xF0A83Cu;
            }
            return 0x9A5A18u;
        }
    }
    if ( (4 > up) && (0 == (p % 6)) )
    {
        return 0xE8A840u;
    }
    /* The socket: white light, a rim of steel, the tongue across it. */
    if ( 0.0f > out )
    {
        if ( (34.0f > fabsf(x)) && (4.0f > fabsf(y)) )
        {
            if ( (0 == (p / 4) % 2) && (0.0f > y) )
            {
                return 0xFFD060u;
            }
            return 0x2A4A58u;
        }
        return blend(0xFFFFFFu, 0x9CFFF0u, (float)(17 + out) / 17.0f * 0.8f);
    }
    if ( 4.0f > out )
    {
        if ( 0.0f < y )
        {
            return 0xE8EEF4u;
        }
        return 0x8C98A6u;
    }
    /* The case: ribs and a screw boss between them, lit from the socket. */
    uint32_t c = gradient(0x06231Eu, 0x0C4A40u, 0x3E8C74u, down);
    const int rib = p % 90;
    if ( 5 > rib )
    {
        c = blend(c, 0x021410u, 0.55f);
    }
    else if ( 7 > rib )
    {
        c = blend(c, 0x9CE8CCu, 0.35f);
    }
    const float bx = (float)(rib - 48), by = (float)up - 58.0f, bd = sqrtf(bx * bx + by * by);
    if ( (100.0f < fabsf(x)) && (9.0f > bd) )
    {
        c = 0x1C6050u;
        if ( 6.0f > bd )
        {
            c = 0xB8C4CCu;
            if ( 1.6f > fabsf(bx - by) * 0.7f )
            {
                c = 0x1A2024u;
            }
        }
    }
    /* Rays from it, and its glow. */
    const float angle = atan2f(y, x), ray = 0.5f + 0.5f * sinf(angle * 22.0f);
    const float light = fmaxf(0.0f, 1.0f - out / 130.0f);
    return blend(c, 0xD8FFF4u, light * light * (0.45f + 0.4f * ray));
}

/** @brief A tower of the city: its windows, its lit edge. */
static uint32_t tower(int p, int up, int wide, int tall, uint32_t h, uint32_t wall, uint32_t edge)
{
    const int u = p % wide;
    if ( tall - 1 == up )
    {
        return edge;
    }
    if ( (0 == h % 3u) && ((0 == u) || (wide - 1 == u)) )
    {
        return edge;
    }
    if ( (1 == u % 3) && (1 == up % 3) )
    {
        static const uint32_t LIT[8] = { 0xFFD070, 0x58E8F0, 0xFF6CB4, 0xFFF0C0, 0, 0, 0, 0 };
        const uint32_t w = LIT[hash2(p, up) & 7u];
        if ( 0u != w )
        {
            return w;
        }
    }
    return wall;
}

/* The city: two rows of towers under a violet sky, a low moon, a great ringed mast. */
static uint32_t neon_sky(int p, int up, int round, int high)
{
    const float down = 1.0f - (float)up / (float)high;
    const int near = p / 20, far = (p + 7) / 14;
    const uint32_t hn = hash2(near, 3), hf = hash2(far % (round / 14), 8);
    const int tn = 6 + (int)(hn % 19u), tf = 20 + (int)(hf % 25u);
    static const uint32_t EDGE[4] = { 0xFF3FA4, 0x35E0F0, 0xA060FF, 0xFFB03C };
    if ( up < tn )
    {
        return tower(p, up, 20, tn, hn, 0x140F30u, EDGE[hn >> 5 & 3u]);
    }
    /* The mast: a needle with three rings of light. */
    const int m = from(p, NEON_AT, round);
    const int half = 1 + (70 - up) / 9;
    if ( (74 > up) && (abs(m) <= half) && (70 > up) )
    {
        if ( abs(m) == half )
        {
            return 0xFF6CC0u;
        }
        if ( 0 == up % 4 )
        {
            return 0x58E8F0u;
        }
        return 0x2A1C58u;
    }
    for ( int k = 0; 3 > k; k++ )
    {
        const float rx = (float)m / (float)(24 - 6 * k), ry = ((float)up - (float)(38 + 12 * k)) / 3.4f;
        const float d = rx * rx + ry * ry;
        if ( (1.0f > d) && (0.55f < d) )
        {
            if ( 1 == k )
            {
                return 0xFF6CC0u;
            }
            return 0x7CF4FFu;
        }
    }
    if ( up < tf )
    {
        return blend(tower(p + 7, up, 14, tf, hf, 0x3A2468u, EDGE[hf >> 5 & 3u]), 0x8A3E98u, 0.42f);
    }
    /* Beams that sweep up from the roofs. */
    uint32_t c = gradient(0x0A0824u, 0x3A1660u, 0xD84890u, down);
    const int moon = from(p, NEON_AT + 154, round);
    const float md = sqrtf((float)(moon * moon) + ((float)up - 52.0f) * ((float)up - 52.0f));
    if ( 17.0f > md )
    {
        const bool sea = (6.0f > fabsf((float)moon + 5.0f)) && (4.0f > fabsf((float)up - 56.0f));
        if ( sea || (0 == ((moon + 2 * up) % 17)) )
        {
            return 0xE8D0F0u;
        }
        return 0xFFF2FAu;
    }
    if ( 40.0f > md )
    {
        c = blend(c, 0xF0A0E0u, 0.4f * (1.0f - (md - 17.0f) / 23.0f));
    }
    for ( int k = 0; 6 > k; k++ )
    {
        float lean = -0.4f;
        uint32_t beam = 0xFF80D0u;
        if ( 0 == (k & 1) )
        {
            lean = 0.5f;
            beam = 0x58E8F0u;
        }
        const float b = fabsf((float)from(p, k * 120 + 40, round) - lean * (float)up);
        const float w = 1.5f + (float)up * 0.07f;
        if ( b < w )
        {
            c = blend(c, beam, 0.30f * (1.0f - (float)up / (float)high) + 0.06f);
        }
    }
    if ( (30 < up) && (0u == hash2(p, up) % 170u) )
    {
        return 0xF0E8FFu;
    }
    return c;
}

/** @brief A jagged ridge round the panorama: whole periods only. */
static float ridge(int p, int round, float base, float big, float small, float phase)
{
    const float a = 2.0f * (float)M_PI * (float)p / (float)round;
    return base + big * sinf(3.0f * a + phase) + big * 0.6f * sinf(7.0f * a + 2.0f * phase) +
           small * fabsf(sinf(23.0f * a + phase)) + small * 0.6f * fabsf(sinf(41.0f * a));
}

/** @brief A skyline's height, worked out once a column: the panorama is drawn column by column. */
typedef struct { int p; float near, far; } column_t;

/** @brief A volcano: whether (dx, up) is on it, and lava or stone. 0: not on it. */
static uint32_t cone(float dx, int up, float tall, float half, float mouth)
{
    const float f = (float)up / tall;
    if ( (1.0f <= f) || (0.0f > f) )
    {
        return 0;
    }
    /* Steeper towards the top. */
    const float w = mouth + (half - mouth) * (1.0f - f) * (1.0f - 0.45f * f);
    if ( fabsf(dx) > w )
    {
        return 0;
    }
    for ( int k = -1; 1 >= k; k++ )
    {
        const float at = (float)k * (mouth * 0.5f + (1.0f - f) * half * 0.34f) + 2.5f * sinf((float)up * 0.35f + (float)k * 2.0f);
        const float wide = 1.2f + 1.8f * f;
        if ( (fabsf(dx - at) < wide) && ((0 == k) || (0.25f < f)) )
        {
            if ( fabsf(dx - at) < wide * 0.45f )
            {
                return 0xFFE070u;
            }
            return 0xFF6A14u;
        }
    }
    if ( 0.94f < f )
    {
        return 0xFFB040u;
    }
    if ( 0.0f > dx )
    {
        return blend(0x6A2420u, 0x301418u, f);
    }
    return blend(0x42181Cu, 0x200E14u, f);
}

/* The volcano: it erupts in the middle, its smoke lit from under; two more far round. */
static uint32_t volcano_sky(int p, int up, int round, int high)
{
    const float down = 1.0f - (float)up / (float)high;
    static column_t col = { .p = -1 };
    if ( p != col.p )
    {
        col = (column_t){ p, ridge(p, round, 5.0f, 2.0f, 5.0f, 1.0f), ridge(p, round, 13.0f, 4.0f, 5.0f, 2.6f) };
    }
    const float near = col.near;
    if ( (float)up < near )
    {
        if ( (float)up > near - 1.3f )
        {
            return 0xC84818u;
        }
        return 0x1C0E14u;
    }
    const float dx = (float)from(p, VOLCANO_AT, round);
    uint32_t c = cone(dx, up, 50.0f, 104.0f, 11.0f);
    if ( 0u == c )
    {
        c = cone((float)from(p, VOLCANO_AT + 250, round), up, 27.0f, 52.0f, 5.0f);
    }
    if ( 0u == c )
    {
        c = cone((float)from(p, VOLCANO_AT + 440, round), up, 33.0f, 62.0f, 6.0f);
    }
    if ( 0u != c )
    {
        return c;
    }
    if ( (float)up < col.far )
    {
        return 0x541C1Cu;
    }
    /* The fountain over the mouth. */
    if ( 50 <= up )
    {
        const float r = (float)(up - 50);
        if ( fabsf(dx) < 5.0f + 0.32f * r - 0.2f * r * sinf((float)p * 1.7f) )
        {
            if ( fabsf(dx) < 3.0f )
            {
                return 0xFFF4B0u;
            }
            if ( 8.0f > fabsf(dx) )
            {
                return 0xFFB83Cu;
            }
            return 0xFF6A14u;
        }
        if ( (34.0f > fabsf(dx)) && (0u == hash2(p / 2, up / 2) % 9u) )
        {
            return 0xFF9A2Cu;
        }
    }
    c = gradient(0x1A0A14u, 0x74201Cu, 0xFF8A34u, down);
    /* Smoke: billows that drift off to one side as they rise, each lit from under. */
    static const float RISE[9] = { 0.0f, 3.0f, -4.0f, 2.3f, 0.9f, -3.5f, 3.8f, -1.5f, -1.7f };
    for ( int k = 8; (0 <= k) && (45 < up) && (-10.0f < dx) && (165.0f > dx); k-- )
    {
        const float bx = dx - 14.0f - 15.0f * (float)k, by = (float)up - 60.0f - 1.4f * (float)k - RISE[k];
        const float r = 9.0f + 1.1f * (float)k;
        const float d2 = bx * bx + by * by;
        if ( r * r > d2 )
        {
            if ( -0.45f * r > by + 0.3f * bx )
            {
                return 0xA8442Cu;
            }
            if ( 0.1f * r > by + 0.3f * bx )
            {
                return 0x6A2C2Cu;
            }
            return 0x41202Au;
        }
    }
    if ( (20 < up) && (0u == hash2(p, up) % 140u) )
    {
        return 0xFFB040u;   /* ash still burning */
    }
    return c;
}

/** @brief A whale in outline, swimming left: (x, y) from its middle, y up. */
static bool whale(float x, float y)
{
    float deep = 110.0f;
    if ( 0.0f > y )
    {
        deep = 81.0f;
    }
    const float body = (x + 8.0f) * (x + 8.0f) / (40.0f * 40.0f) + (y * y) / deep;
    if ( 1.0f > body )
    {
        return true;
    }
    /* The tail lifts and forks. */
    if ( (24.0f < x) && (52.0f > x) )
    {
        const float mid = (x - 24.0f) * 0.32f;
        if ( fabsf(y - mid) < 5.0f - (x - 24.0f) * 0.12f )
        {
            return true;
        }
    }
    if ( (46.0f < x) && (62.0f > x) )
    {
        const float t = x - 46.0f;
        return (fabsf(y - 8.0f - t * 0.7f) < 3.4f - 0.18f * t) || (fabsf(y - 7.0f + t * 0.25f) < 3.0f - 0.17f * t);
    }
    /* A fin under it. */
    return (-22.0f < x) && (-6.0f > x) && (-6.0f > y) && (-15.0f + 0.5f * (x + 22.0f) - 3.0f < y) && (-4.0f > y);
}

/* The sea: light in shafts from above, reefs in the blue, a whale passing. */
static uint32_t sea_sky(int p, int up, int round, int high)
{
    const float down = 1.0f - (float)up / (float)high;
    const float a = 2.0f * (float)M_PI * (float)p / (float)round;
    /* The near reef: fans and tubes on low rocks. */
    static column_t col = { .p = -1 };
    if ( p != col.p )
    {
        col = (column_t){ p, 5.0f + 3.0f * sinf(5.0f * a) + 2.0f * sinf(13.0f * a + 1.0f),
                          13.0f + 7.0f * sinf(3.0f * a + 1.0f) + 4.0f * sinf(8.0f * a) + 2.0f * sinf(21.0f * a) };
    }
    const float rock = col.near;
    const int lot = p / 18, u = p % 18 - 9;
    const uint32_t h = hash2(lot, 21);
    if ( (float)up < rock )
    {
        return 0x0E4668u;
    }
    if ( 0u != h % 3u )
    {
        const float r = 6.0f + (float)(h >> 4 & 7u), cy = rock + 3.0f, dy = (float)up - cy;
        static const uint32_t REEF[4] = { 0xE85A8C, 0xB44CB0, 0xFF8A5C, 0x2CB8A0 };
        const uint32_t tint = REEF[h >> 8 & 3u];
        if ( 1u == h % 3u )   /* a fan */
        {
            const float d = sqrtf((float)(u * u) + dy * dy);
            if ( (0.0f < dy) && (fminf(r, 9.0f) > d) )
            {
                if ( 0 == (int)(atan2f(dy, (float)u) * 7.0f) % 2 )
                {
                    return tint;
                }
                return blend(tint, 0x0E4668u, 0.45f);
            }
        }
        else if ( (3 > (u + 9) % 6) && ((float)up < rock + r * 0.6f + (float)(((u + 9) / 6) * 3)) )   /* tubes */
        {
            if ( 1 == (u + 9) % 6 )
            {
                return blend(tint, 0xFFFFFFu, 0.35f);
            }
            return tint;
        }
    }
    if ( (float)up < col.far )
    {
        return 0x2A86A8u;
    }
    if ( whale((float)from(p, SEA_AT, round), (float)up - 44.0f) )
    {
        const float dx = (float)from(p, SEA_AT, round), dy = (float)up - 44.0f;
        if ( (2.6f > fabsf(dx + 34.0f)) && (1.6f > fabsf(dy + 0.0f)) )
        {
            if ( 0.9f > fabsf(dx + 34.0f) )
            {
                return 0x0A2440u;
            }
            return 0xE8FFFFu;
        }
        if ( -3.0f > dy )
        {
            if ( 0 == (p & 3) )
            {
                return 0x8CC4D8u;
            }
            return 0xC0E4ECu;
        }
        if ( 5.0f < dy )
        {
            return 0x3E7CB0u;
        }
        return 0x2C5E94u;
    }
    /* Shoals: little darts in rows. */
    for ( int k = 0; 3 > k; k++ )
    {
        const int fx = from(p, 120 + k * 230, round), fy = up - 36 - 7 * k;
        if ( (26 > abs(fx)) && (9 > abs(fy)) && (abs(fx) + 2 * abs(fy) < 28) && (0 == (fy + 20) % 4) && (3 > (fx + 40 + 3 * (fy / 4)) % 8) && (0 <= fx + 40) )
        {
            if ( 1 == k )
            {
                return 0xFFD060u;
            }
            return 0xF0FFFFu;
        }
    }
    uint32_t c = gradient(0xB8FFF4u, 0x44C4DCu, 0x3CA0B8u, down);
    const float shaft = sinf(9.0f * a + (float)up * 0.035f) + 0.6f * sinf(23.0f * a + (float)up * 0.05f);
    if ( 0.35f < shaft )
    {
        c = blend(c, 0xF4FFFCu, 0.42f * (float)up / (float)high * fminf(1.0f, (shaft - 0.35f) * 2.5f));
    }
    return c;
}

uint32_t world_sky(int theme, int p, int up, int round, int high)
{
    switch ( theme )
    {
    case TK_THEME_KODE: return kode_sky(p, up, round, high);
    case TK_THEME_NEON: return neon_sky(p, up, round, high);
    case TK_THEME_VOLCANO: return volcano_sky(p, up, round, high);
    default: return sea_sky(p, up, round, high);
    }
}
