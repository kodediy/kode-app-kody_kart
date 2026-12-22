/* SPDX-License-Identifier: GPL-3.0-or-later */
/**
 * @file render.c
 * @brief Mode 7: a flat textured world seen in perspective, one row at a time.
 *
 * Every ground row is a straight line across the world: the row at dy pixels
 * under the horizon lies z = height * focal / dy texels ahead, and its pixels
 * step across the world by z / focal texels each. So a row costs one division
 * and then two additions per pixel, in 16.16 fixed point. Far rows are hazed
 * toward the sky's colour by picking one of RD_FOG ground tables.
 */
#include "render.h"

#include <math.h>
#include <stdbool.h>
#include <string.h>

#include "palette.h"
#include "sprites_gen.h"
#include "worlds.h"

#define RD_FOG 4
#define PANO   RD_PANO_PX   /* the sky's panorama, pixels round: about 2 pi x the focal */

static uint16_t s_ground[RD_FOG][TK_C_COUNT];
static const uint32_t HAZE = 0xBFE4F8;
static const uint32_t SKY_TOP = 0x3C8CE8;
static uint32_t s_haze = HAZE;   /* the theme's: what far ground fades toward */

static uint16_t s_sky[RD_HORIZON];
static uint8_t  s_far[PANO], s_near[PANO];
static uint16_t s_far_c, s_near_c, s_tree_c, s_cloud_c, s_cloud_shade;
static uint8_t  s_cloud_bot[PANO], s_cloud_h[PANO];   /* clouds_build() */
static void     clouds_build(void);
static void     pano_build(void);
static bool     s_sun;     /* a sun at a fixed place on the panorama */
static bool     s_clouds;  /* no clouds at night */
static bool     s_stars;   /* the night's: stars and the comet */
static int      s_sun_row, s_sun_r;
static uint16_t s_sun_rim, s_sun_core;
static int      s_theme;

#define SUN_P   300      /* where on the panorama */
#define COMET_P 520
#define WEATHER_FLAKES 70   /**< Snowflakes on the glass at once. */
#define WEATHER_LEAVES 26   /**< Falling leaves in the woods at once. */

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

/** @brief Clouds on the panorama: where, how high their flat bottom is, how wide. */
static const struct { int16_t x; int8_t y; uint8_t w; } CLOUDS[] = {
    {
        40, 12, 22
    }
    , { 190, 7, 30 }, { 330, 15, 18 }, { 470, 9, 26 }, { 610, 13, 20 },
};

/* Kody and his cousins: a kart colour and a fur colour each. */
const rd_character_t RD_CAST[RD_CHARACTERS] = {
    {
        "KODY",  { 0xFFD060, 0xFFAC00, 0xC07A00 }, { 0x3DB0E0, 0x028AC2, 0x01628A }
    }
    ,
    {
        "ROSA",  { 0xF4F4F4, 0xD8D8E0, 0xA0A0B0 }, { 0xF59AC4, 0xE0609C, 0xA83C70 }
    }
    ,
    {
        "LIMA",  { 0xF06A6A, 0xC9303D, 0x8A1E28 }, { 0x9CE07A, 0x62B843, 0x3E8228 }
    }
    ,
    {
        "CHOCO", { 0x7AB8F0, 0x3C7FD0, 0x24548E }, { 0xB8865E, 0x8A5A3C, 0x5E3A24 }
    }
    ,
    {
        "NUBE",  { 0xC8A0F0, 0x9058D0, 0x5E3494 }, { 0xFFFFFF, 0xDCDCE6, 0xA8A8B8 }
    }
    ,
    {
        "TANGO", { 0x7AE0A8, 0x2EB872, 0x1C7A4A }, { 0xFFC070, 0xF08A24, 0xB05E10 }
    }
    ,
};

/* Each character's sprite palette, RGB565, built once; the items' one. */
static uint16_t s_cast[RD_CHARACTERS][SPR_COLOURS];
static uint16_t s_items[ITEM_COLOURS];

static const item_sprite_t *const ITEM_SPRITES[RD_ITEM_SPRITES] = {
    [RD_BOX] = &SPR_BOX, [RD_SEED] = &SPR_SEED, [RD_GOLDEN] = &SPR_GOLDEN,
    [RD_PEEL] = &SPR_PEEL, [RD_ACORN] = &SPR_ACORN, [RD_TURBO] = &SPR_TURBO,
    [RD_TREE] = &SPR_TREE, [RD_BUSH] = &SPR_BUSH, [RD_SIGN] = &SPR_SIGN, [RD_TYRES] = &SPR_TYRES,
    [RD_PALM] = &SPR_PALM, [RD_UMBRELLA] = &SPR_UMBRELLA, [RD_PINE] = &SPR_PINE, [RD_SNOWMAN] = &SPR_SNOWMAN,
    [RD_CACTUS] = &SPR_CACTUS, [RD_ROCK] = &SPR_ROCK, [RD_LAMP] = &SPR_LAMP, [RD_SUNFLOWER] = &SPR_SUNFLOWER,
    [RD_CUP_ACORN] = &SPR_CUP_ACORN, [RD_CUP_SUNFLOWER] = &SPR_CUP_SUNFLOWER, [RD_CUP_COMET] = &SPR_CUP_COMET,
    [RD_CUP_KODE] = &SPR_CUP_KODE,
    [RD_CAPACITOR] = &SPR_CAPACITOR, [RD_RESISTOR] = &SPR_RESISTOR, [RD_CHIP] = &SPR_CHIP,
    [RD_LED] = &SPR_LED, [RD_COIL] = &SPR_COIL, [RD_BATTERY] = &SPR_BATTERY,
    [RD_FLATS] = &SPR_FLATS, [RD_CAB] = &SPR_CAB, [RD_NEONSIGN] = &SPR_NEONSIGN,
    [RD_BOLLARD] = &SPR_BOLLARD, [RD_TOWER] = &SPR_TOWER, [RD_CART] = &SPR_CART,
    [RD_BURNT] = &SPR_BURNT, [RD_HOTROCK] = &SPR_HOTROCK, [RD_WARNING] = &SPR_WARNING,
    [RD_SHARD] = &SPR_SHARD, [RD_FOUNTAIN] = &SPR_FOUNTAIN, [RD_IDOL] = &SPR_IDOL,
    [RD_KELP] = &SPR_KELP, [RD_CORAL] = &SPR_CORAL, [RD_SEASIGN] = &SPR_SEASIGN,
    [RD_SHELL] = &SPR_SHELL, [RD_WRECK] = &SPR_WRECK, [RD_JELLY] = &SPR_JELLY,
};

static uint32_t mix(uint32_t a, uint32_t b, int num, int den)
{
    uint32_t out = 0;
    for ( int sh = 0; 16 >= sh; sh += 8 )
    {
        const int ca = (int)(a >> sh & 255), cb = (int)(b >> sh & 255);
        out |= (uint32_t)(ca + (cb - ca) * num / den) << sh;
    }
    return out;
}

/** @brief A ridge line that wraps round the panorama: whole sine periods only. */
static void ridge(uint8_t *h, int base, const int *freq, const float *amp, const float *phase, int n)
{
    for ( int i = 0; PANO > i; i++ )
    {
        float v = (float)base;
        for ( int k = 0; k < n; k++ )
        {
            v += amp[k] * sinf(2.0f * (float)M_PI * freq[k] * i / PANO + phase[k]);
        }
        if ( 0 > v )
        {
            h[i] = (uint8_t)(0);
        }
        else
        {
            h[i] = (uint8_t)(v);
        }
    }
}

/** @brief A sky: two ridge lines, colours, what is in it. */
typedef struct {
    int16_t base_far, base_near;
    int8_t  ff[4], nf[4];             /* whole sine periods round the panorama */
    float   fa[4], fp[4], na[4], np[4];
    uint32_t top, haze, far, near, tree;
    uint8_t mesa;                     /* far ridge: flat tops above this many rows (0: none) */
    uint8_t sun, sun_row, sun_r;
    uint32_t sun_rim, sun_core;
    uint8_t clouds, stars;
    uint32_t cloud, cloud_shade;
} sky_t;

static const sky_t SKIES[TK_THEME_KODE] = {
    /* The park: blue mountains and wooded hills. */
    [TK_THEME_PARK] = { 13, 5, { 2, 5, 11, 23 }, { 3, 7, 17, 41 }, { 6, 4, 2, 1 }, { 0.3f, 1.7f, 4.1f, 2.2f },
                        {
                            2.5f, 1.5f, 1, 1.5f
                        }
                        , { 2.9f, 0.4f, 5.3f, 1.1f }, SKY_TOP, HAZE, 0x7FA6C8, 0x3E8A3A, 0x2C6E2E,
                        0, 0, 0, 0, 0, 0, 1, 0, 0xFFFFFF, 0xDCEAF6 },
    /* The beach: low islands far off, the sea is the horizon, a sun. */
    [TK_THEME_BEACH] = { 1, 0, { 3, 7, 13, 29 }, { 5, 11, 23, 47 }, { 5, 3, 1.5f, 0.6f }, { 1.1f, 0.2f, 3.3f, 4.4f },
                         {
                             1.2f, 0.8f, 0.6f, 0.5f
                         }
                         , { 0.7f, 2.1f, 1.4f, 3.9f }, 0x1FA0E8, 0xD8F2FA, 0x5FA8A0, 0x3E9A5A,
                         0x2C7A40, 0, 1, 16, 7, 0xFFD84A, 0xFFF4B0, 1, 0, 0xFFFFFF, 0xDCEAF6 },
    /* The snow: tall white peaks far off, dark pines near. */
    [TK_THEME_SNOW] = { 20, 6, { 2, 4, 9, 19 }, { 3, 9, 19, 53 }, { 9, 6, 3, 1.5f }, { 2.3f, 0.9f, 4.7f, 1.6f },
                        {
                            2, 1.5f, 1, 2.5f
                        }
                        , { 1.9f, 3.4f, 0.8f, 2.6f }, 0x7C9CC8, 0xE8EEF6, 0xF4F8FC, 0x2E5A44, 0xE8F0F6,
                        0, 0, 0, 0, 0, 0, 1, 0, 0xFFFFFF, 0xDCEAF6 },
    /* The woods: violet hills far off, an orange wood near, a warm haze. */
    [TK_THEME_WOODS] = { 11, 7, { 2, 5, 9, 21 }, { 4, 9, 23, 57 }, { 5, 3, 2, 1 }, { 1.4f, 2.6f, 0.5f, 3.1f },
                         {
                             2.5f, 1.5f, 1.5f, 2
                         }
                         , { 0.6f, 2.2f, 4.4f, 1.3f }, 0x5E9BD8, 0xF4DEB8, 0x9C84A8, 0xB4602A,
                         0xE0952E, 0, 0, 0, 0, 0, 0, 1, 0, 0xFFF8EC, 0xEAD8C4 },
    /* The canyon: flat-topped mesas against a sunset, a big low sun. */
    [TK_THEME_CANYON] = { 12, 2, { 2, 3, 7, 13 }, { 5, 11, 29, 61 }, { 9, 6, 3, 2 }, { 0.8f, 2.9f, 1.2f, 4.0f },
                          {
                              1.5f, 1, 0.8f, 0.6f
                          }
                          , { 1.7f, 0.3f, 2.8f, 5.1f }, 0x4A2E78, 0xFFB46A, 0x8A3E4C, 0x9E4A2C,
                          0x7A3A22, 16, 1, 50, 11, 0xFF8A2A, 0xFFE08A, 1, 0, 0xFFD6C0, 0xF0A890 },
    /* The night: dark hills, stars, the comet; no clouds. */
    [TK_THEME_NIGHT] = { 9, 4, { 2, 5, 11, 23 }, { 3, 8, 19, 43 }, { 5, 3, 2, 1 }, { 2.0f, 0.7f, 3.6f, 1.2f },
                         {
                             2, 1.5f, 1, 1.5f
                         }
                         , { 1.1f, 2.7f, 0.2f, 4.3f }, 0x050A22, 0x2C3264, 0x1C2248, 0x0E1C22, 0x16301F,
                         0, 0, 0, 0, 0, 0, 0, 1, 0, 0 },
    /* The fields: soft blue hills, green rolling ones, a high sun. */
    [TK_THEME_FIELDS] = { 7, 4, { 2, 4, 9, 17 }, { 3, 7, 13, 31 }, { 4, 2.5f, 1.5f, 0.8f }, { 0.9f, 3.3f, 1.8f, 0.4f },
                          {
                              1.8f, 1.2f, 0.8f, 0.6f
                          }
                          , { 2.4f, 1.0f, 3.7f, 0.2f }, 0x2E8CF0, 0xD4F0FF, 0x90B8DA, 0x6AB04A,
                          0xF2C11C, 0, 1, 12, 6, 0xFFD84A, 0xFFF4B0, 1, 0, 0xFFFFFF, 0xDCEAF6 },
};

static void sky_theme(int theme)
{
    const sky_t *k;
    if ( world_is(theme) )
    {
        s_haze = world_haze(theme);
        s_sun = s_clouds = s_stars = false;
        return;   /* the rest of its sky is world_sky()'s */
    }
    if ( (unsigned)theme < TK_THEMES )
    {
        k = &SKIES[theme];
    }
    else
    {
        k = &SKIES[0];
    }
    const int ff[4] = { k->ff[0], k->ff[1], k->ff[2], k->ff[3] }, nf[4] = { k->nf[0], k->nf[1], k->nf[2], k->nf[3] };
    ridge(s_far, k->base_far, ff, k->fa, k->fp, 4);
    ridge(s_near, k->base_near, nf, k->na, k->np, 4);
    if ( k->mesa )
    {
        /* Mesas: whatever rises past the cliff line stands flat on top of it. */
        for ( int i = 0; PANO > i; i++ )
        {
            if ( s_far[i] > k->mesa )
            {
                s_far[i] = (uint8_t)(k->mesa + 6);
            }
            else
            {
                s_far[i] = (uint8_t)(s_far[i] / 2);
            }
        }
    }
    for ( int r = 0; RD_HORIZON > r; r++ )
    {
        s_sky[r] = RGB565(mix(k->top, k->haze, r, RD_HORIZON));
    }
    /* What the far ground fades into: the first three keep the haze they shipped with. */
    static const uint32_t FOG[TK_THEME_KODE] = { HAZE, HAZE, HAZE, 0xEAD6BC, 0xE6A878, 0x1E2448, 0xCDEBFA };
    if ( (unsigned)theme < TK_THEMES )
    {
        s_haze = FOG[theme];
    }
    else
    {
        s_haze = FOG[0];
    }
    s_far_c = RGB565(k->far);
    s_near_c = RGB565(k->near);
    s_tree_c = RGB565(k->tree);
    s_sun = k->sun;
    s_sun_row = k->sun_row;
    s_sun_r = k->sun_r;
    s_sun_rim = RGB565(k->sun_rim);
    s_sun_core = RGB565(k->sun_core);
    s_clouds = k->clouds;
    s_stars = k->stars;
    s_cloud_c = RGB565(k->cloud);
    s_cloud_shade = RGB565(k->cloud_shade);
}

void rd_init(void)
{
    clouds_build();
    rd_theme(TK_THEME_PARK);
    for ( int c = 1; ITEM_COLOURS > c; c++ )
    {
        s_items[c] = RGB565(ITEM_PAL[c]);
    }
    for ( int k = 0; RD_CHARACTERS > k; k++ )
    {
        uint16_t *p = s_cast[k];
        p[SPR_INK] = RGB565(PAL_INK);
        p[SPR_WHITE] = RGB565(PAL_WHITE);
        p[SPR_GRAY] = RGB565(0x9A9AA4);
        p[SPR_DARK] = RGB565(0x555560);
        for ( int t = 0; 3 > t; t++ )
        {
            p[SPR_BODY_L + t] = RGB565(RD_CAST[k].body[t]);
            p[SPR_FUR_L + t] = RGB565(RD_CAST[k].fur[t]);
        }
    }
}

static uint16_t s_decor[ITEM_COLOURS];   /* the items' palette as the theme lights its decor */

/** @brief The decor's colours: the woods turn the leaves, the night darkens all but what glows. */
static void decor_palette(int theme)
{
    for ( int c = 1; ITEM_COLOURS > c; c++ )
    {
        uint32_t rgb = ITEM_PAL[c];
        if ( TK_THEME_WOODS == theme )
        {
            if ( 0x4CA238 == rgb )
            {
                rgb = 0xE07A20;
            }        /* green -> orange  */
            else if ( 0x2C7A32 == rgb )
            {
                rgb = 0xA8441E;
            }   /* leaf  -> russet  */
            else if ( 0x7CC860 == rgb )
            {
                rgb = 0xF6B83A;
            }   /* light -> gold    */
        }
        else if ( TK_THEME_NIGHT == theme )
        {
            const bool glows = 0xFFFFFF == rgb || 0xFFAC00 == rgb || 0xFFD84A == rgb || 0x028AC2 == rgb;
            if ( !glows )
            {
                rgb = mix(rgb, 0x0A1430, 3, 5);
            }
        }
        s_decor[c] = RGB565(rgb);
    }
}

void rd_theme(int theme)
{
    s_theme = theme;
    sky_theme(theme);
    pano_build();
    decor_palette(theme);
    for ( int f = 0; RD_FOG > f; f++ )
    {
        for ( int c = 0; TK_C_COUNT > c; c++ )
        {
            s_ground[f][c] = RGB565(mix(pal_ground(theme, c), s_haze, f, RD_FOG + 1));
        }
    }
}

static void dot(uint16_t *fb, int x, int y, uint16_t c)
{
    if ( ((unsigned)x < RD_W) && ((unsigned)y < RD_H) )
    {
        fb[y * RD_W + x] = c;
    }
}

/**
 * @brief What hangs in a world's air: sparks adrift inside the Kode, rain on the city, embers over the lava,
 *        bubbles in the sea. On a lattice that turns with the eye, as the snow is.
 */
static void world_weather(uint16_t *fb, const rd_camera_t *cam, uint32_t now_ms)
{
    static const struct { uint8_t n, slow, vary; bool down; uint32_t tone[3]; } AIR[] = {
        { 26, 9, 12, false, { 0x9CFFF0, 0xFFE9A0, 0xFFFFFF } },
        { 60, 230, 90, true, { 0x8890C8, 0x6C78B4, 0xA8B0E0 } },
        { 40, 26, 30, false, { 0xFFB62C, 0xFF6A14, 0xFFE070 } },
        { 22, 20, 18, false, { 0xE0FFFF, 0xA8ECF0, 0xFFFFFF } },
    };
    const int w = s_theme - TK_THEME_KODE;
    const int turn = (int)lrintf(cam->angle * (float)PANO / (2.0f * (float)M_PI));
    for ( int i = 0; AIR[w].n > i; i++ )
    {
        const uint32_t h = (uint32_t)(i + 1) * 2654435761u;
        const uint32_t speed = AIR[w].slow + h % AIR[w].vary;   /* px a second */
        int y = (int)(((h >> 16) % RD_H + now_ms * speed / 1000u) % RD_H);
        if ( !AIR[w].down )
        {
            y = RD_H - 1 - y;
        }
        int sway = 0;
        if ( !AIR[w].down )
        {
            sway = (int)(5.0f * sinf((float)now_ms * 0.0015f + (float)i));
        }
        int x = ((int)((h >> 8) % (RD_W + 40)) - turn * (1 + i % 2) + sway) % (RD_W + 40);
        if ( 0 > x )
        {
            x += RD_W + 40;
        }
        x -= 20;
        const uint16_t c = RGB565(AIR[w].tone[i % 3]);
        switch ( s_theme )
        {
        case TK_THEME_NEON:   /* a streak, leaning */
            for ( int k = 0; 6 > k; k++ )
            {
                dot(fb, x - k / 3, y + k, c);
            }
            break;
        case TK_THEME_SEA:   /* a ring, the near ones bigger */
            dot(fb, x, y - 1, c);
            dot(fb, x - 1, y, c);
            dot(fb, x + 1, y, c);
            dot(fb, x, y + 1, c);
            if ( 0 == i % 3 )
            {
                dot(fb, x + 2, y, c);
                dot(fb, x + 1, y - 1, RGB565(0xFFFFFF));
                dot(fb, x + 1, y + 1, c);
                dot(fb, x, y + 1, c);
            }
            break;
        default:
            /* Sparks and embers go out and light up again. */
            if ( 0u == ((now_ms / 180u + h) & 3u) )
            {
                break;
            }
            dot(fb, x, y, c);
            if ( 0 == i % 2 )
            {
                dot(fb, x + 1, y, c);
                dot(fb, x, y + 1, c);
            }
            break;
        }
    }
}

void rd_weather(uint16_t *fb, const rd_camera_t *cam, uint32_t now_ms)
{
    /* The plates' arrows run: their four tones move on one place. */
    static int32_t run = -1;
    const int32_t now_run = (int32_t)((now_ms / 70u) & 3u);
    if ( now_run != run )
    {
        run = now_run;
        for ( int32_t f = 0; RD_FOG > f; f++ )
        {
            for ( int32_t k = 0; 4 > k; k++ )
            {
                s_ground[f][TK_C_PLATE1 + k] =
                    RGB565(mix(pal_ground(s_theme, TK_C_PLATE1 + ((k + 4 - now_run) & 3)), s_haze, f, RD_FOG + 1));
            }
        }
    }
    /* What runs in a world's ground, at its pace: current and cars quick, lava and light slow. */
    static int32_t flow = -1;
    uint32_t flow_ms = 110u;
    if ( TK_THEME_VOLCANO <= s_theme )
    {
        flow_ms = 320u;
    }
    const int32_t now_flow = (int32_t)((now_ms / flow_ms) & 3u);
    if ( world_is(s_theme) && (now_flow != flow) )
    {
        flow = now_flow;
        for ( int32_t f = 0; RD_FOG > f; f++ )
        {
            for ( int32_t k = 0; 4 > k; k++ )
            {
                const int32_t from = (k + 4 - now_flow) & 3;
                s_ground[f][TK_C_FLOW1 + k] = RGB565(mix(pal_ground(s_theme, TK_C_FLOW1 + from), s_haze, f, RD_FOG + 1));
                s_ground[f][TK_C_GLOW1 + k] = RGB565(mix(pal_ground(s_theme, TK_C_GLOW1 + from), s_haze, f, RD_FOG + 1));
            }
        }
    }
    /* The water shimmers: its two tones trade places a few times a second. */
    static int phase = -1;
    const int now_phase = (int)((now_ms / 450u) & 1u);
    if ( now_phase != phase )
    {
        phase = now_phase;
        static const int WET[][2] = { { TK_C_WATER, TK_C_WATER2 }, { TK_C_FOREST, TK_C_FOREST2 } };
        int n;
        if ( TK_THEME_BEACH == s_theme )
        {
            n = 2;
        }
        else
        {
            n = 1;
        }   /* the beach's sea is its "forest" */
        if ( TK_THEME_SNOW != s_theme )
        {
            for ( int w = 0; w < n; w++ )
            {
                for ( int f = 0; RD_FOG > f; f++ )
                {
                    const int a = WET[w][phase], b = WET[w][!phase];
                    s_ground[f][WET[w][0]] = RGB565(mix(pal_ground(s_theme, a), s_haze, f, RD_FOG + 1));
                    s_ground[f][WET[w][1]] = RGB565(mix(pal_ground(s_theme, b), s_haze, f, RD_FOG + 1));
                }
            }
        }
    }
    if ( world_is(s_theme) )
    {
        world_weather(fb, cam, now_ms);
        return;
    }
    const bool snow = TK_THEME_SNOW == s_theme;
    if ( !snow && (TK_THEME_WOODS != s_theme) )
    {
        return;
    }
    /* Snow: flakes on a slowly falling, slightly swaying lattice that turns
     * with the eye. The woods: fewer, slower leaves, swaying wider. */
    static const uint32_t LEAF[3] = { 0xE07800, 0xC9303D, 0xFFC040 };
    const uint16_t flake = RGB565(0xFFFFFF);
    const int turn = (int)lrintf(cam->angle * (float)PANO / (2.0f * (float)M_PI));
    int flakes = WEATHER_LEAVES;
    if ( snow )
    {
        flakes = WEATHER_FLAKES;
    }
    for ( int i = 0; flakes > i; i++ )
    {
        const uint32_t h = (uint32_t)i * 2654435761u;
        int speed;
        if ( snow )
        {
            speed = 18 + (int)(h % 23);
        }
        else
        {
            speed = 10 + (int)(h % 12);
        }   /* px a second */
        const int x0 = (int)((h >> 8) % (RD_W + 40)) - 20;
        const int y = (int)(((h >> 16) % RD_H + now_ms * (uint32_t)speed / 1000u) % RD_H);
        int sway;
        if ( snow )
        {
            sway = (int)(3.0f * sinf((float)now_ms * 0.002f + (float)i));
        }
        else
        {
            sway = (int)(7.0f * sinf((float)now_ms * 0.0013f + (float)i));
        }
        int x = (x0 - turn * (1 + i % 2) + sway) % (RD_W + 40);
        if ( 0 > x )
        {
            x += RD_W + 40;
        }
        x -= 20;
        if ( (unsigned)x >= RD_W )
        {
            continue;
        }
        uint16_t c;
        if ( snow )
        {
            c = flake;
        }
        else
        {
            c = RGB565(LEAF[i % 3]);
        }
        fb[y * RD_W + x] = c;
        if ( (!snow || i % 3 == 0) && (x + 1 < RD_W) )
        {
            fb[y * RD_W + x + 1] = c;
        }   /* the nearer flakes are bigger */
    }
}

/**
 * @brief The clouds' silhouette per panorama column, drawn once: the row of
 *        the flat bottom and how many rows they rise (0 = no cloud there).
 */
static void clouds_build(void)
{
    for ( int p = 0; PANO > p; p++ )
    {
        s_cloud_h[p] = 0;
    }
    for ( unsigned k = 0; sizeof CLOUDS / sizeof CLOUDS[0] > k; k++ )
    {
        const int w = CLOUDS[k].w, h = w / 4;
        for ( int dx = 0; dx < w; dx++ )
        {
            /* Three bumps on a flat bottom. */
            int bump;
            if ( (dx * 3 / w) == 1 )
            {
                bump = (int)(h * sinf((float)M_PI * dx / w)) + 2;
            }
            else
            {
                bump = (int)(h * sinf((float)M_PI * dx / w)) + 0;
            }
            const int p = (CLOUDS[k].x + dx) % PANO;
            if ( bump > s_cloud_h[p] )
            {
                s_cloud_h[p] = (uint8_t)bump;
                s_cloud_bot[p] = (uint8_t)CLOUDS[k].y;
            }
        }
    }
}

/** @brief A sky pixel without the clouds (they drift): the hills, the sky's gradient, the sun, the stars, the comet. */
static uint16_t sky_static(int p, int r)
{
    if ( world_is(s_theme) )
    {
        return RGB565(world_sky(s_theme, p, RD_HORIZON - 1 - r, PANO, RD_HORIZON));
    }
    const int far = s_far[p], near = s_near[p];
    const int up = RD_HORIZON - 1 - r;
    if ( up < near )
    {
        if ( ((p * 7 + up) % 5) == 0 )
        {
            return s_tree_c;
        }
        else
        {
            return s_near_c;
        }
    }
    if ( up < far )
    {
        return s_far_c;
    }
    uint16_t c = s_sky[r];
    if ( s_sun )
    {
        int sdx = p - SUN_P;
        if ( PANO / 2 < sdx )
        {
            sdx -= PANO;
        }
        if ( -PANO / 2 > sdx )
        {
            sdx += PANO;
        }
        const int sr = s_sun_r;
        const int d2 = sdx * sdx + (r - s_sun_row) * (r - s_sun_row);
        if ( (sdx * sdx <= sr * sr) && (sr * sr >= d2) )
        {
            if ( (sr - 2) * (sr - 2) >= d2 )
            {
                c = s_sun_core;
            }
            else
            {
                c = s_sun_rim;
            }
        }
    }
    if ( s_stars )
    {
        const uint32_t h = (uint32_t)p * 2654435761u ^ (uint32_t)r * 40503u;
        if ( (((h >> 7) % 61u) == 0u) && (RD_HORIZON - 14 > r) )
        {
            if ( (h >> 3) & 3u )
            {
                c = RGB565(0xF0F4FF);
            }
            else
            {
                c = RGB565(0xFFE8A0);
            }
        }
        /* The comet: a head and a tail that thins down to the left. */
        int cdx = p - COMET_P;
        if ( PANO / 2 < cdx )
        {
            cdx -= PANO;
        }
        if ( -PANO / 2 > cdx )
        {
            cdx += PANO;
        }
        if ( (-2 <= cdx) && (44 > cdx) )
        {
            int row;
            if ( 0 < cdx )
            {
                row = 10 + (cdx / 3);
            }
            else
            {
                row = 10 + 0;
            }
            if ( (1 >= cdx) && (9 <= r) && (12 >= r) )
            {
                c = RGB565(0xFFFFFF);
            }
            else if ( (1 < cdx) && (r == row || (20 > cdx && row + 1 == r)) )
            {
                if ( 16 > cdx )
                {
                    c = RGB565(mix(0xBFF4FF, 0x2C3264, cdx, 60));
                }
                else
                {
                    c = RGB565(mix(0x6AA8E0, 0x2C3264, cdx, 60));
                }
            }
        }
    }
    return c;
}

/* The panorama without its clouds, column by column (PANO x RD_HORIZON), drawn once a theme. */
static uint16_t *s_pano;

static void pano_build(void)
{
    if ( !s_pano )
    {
        return;
    }
    for ( int p = 0; PANO > p; p++ )
    {
        for ( int r = 0; RD_HORIZON > r; r++ )
        {
            s_pano[p * RD_HORIZON + r] = sky_static(p, r);
        }
    }
}

void rd_sky_cache(uint16_t *buf)
{
    s_pano = buf;
    pano_build();
}

/** @brief The sky worked out pixel by pixel: no panorama kept. */
static void sky_plain(uint16_t *fb, const rd_camera_t *cam, uint32_t now_ms)
{
    /* A full turn is the whole panorama, so it never jumps; close enough to
     * focal pixels a radian that the hills turn with the ground. */
    int off = (int)lrintf(cam->angle * (float)PANO / (2.0f * (float)M_PI)) % PANO;
    if ( 0 > off )
    {
        off += PANO;
    }
    if ( world_is(s_theme) )
    {
        for ( int i = 0; RD_W * RD_HORIZON > i; i++ )
        {
            fb[i] = sky_static((off + i % RD_W) % PANO, i / RD_W);
        }
        return;
    }
    const int drift = (int)(now_ms / 400u) % PANO;
    const int sr = s_sun_r;
    for ( int i = 0; RD_W > i; i++ )
    {
        const int p = (off + i) % PANO;
        const int far = s_far[p], near = s_near[p];
        int cp = p - drift;
        if ( 0 > cp )
        {
            cp += PANO;
        }
        int cbot = -1, ctop = -1;   /* cloud rows: (ctop, cbot] */
        if ( s_clouds )
        {
            cbot = s_cloud_bot[cp];
            ctop = cbot - s_cloud_h[cp];
        }
        int sdx = PANO;
        if ( s_sun )
        {
            sdx = p - SUN_P;
            if ( PANO / 2 < sdx )
            {
                sdx -= PANO;
            }
            if ( -PANO / 2 > sdx )
            {
                sdx += PANO;
            }
        }
        const bool sun_col = sdx * sdx <= sr * sr;
        /* The comet: a head and a tail that thins down to the left. */
        int cdx = p - COMET_P;
        if ( PANO / 2 < cdx )
        {
            cdx -= PANO;
        }
        if ( -PANO / 2 > cdx )
        {
            cdx += PANO;
        }
        const bool comet_col = s_stars && -2 <= cdx && 44 > cdx;
        uint16_t *out = fb + i;
        for ( int r = 0; RD_HORIZON > r; r++, out += RD_W )
        {
            const int up = RD_HORIZON - 1 - r;
            uint16_t c;
            if ( up < near )
            {
                if ( ((p * 7 + up) % 5) == 0 )
                {
                    c = s_tree_c;
                }
                else
                {
                    c = s_near_c;
                }
            }
            else if ( up < far )
            {
                c = s_far_c;
            }
            else if ( (r <= cbot) && (r > ctop) )
            {
                if ( r == cbot )
                {
                    c = s_cloud_shade;
                }
                else
                {
                    c = s_cloud_c;
                }
            }
            else
            {
                c = s_sky[r];
                if ( sun_col )
                {
                    const int d2 = sdx * sdx + (r - s_sun_row) * (r - s_sun_row);
                    if ( sr * sr >= d2 )
                    {
                        if ( (sr - 2) * (sr - 2) >= d2 )
                        {
                            c = s_sun_core;
                        }
                        else
                        {
                            c = s_sun_rim;
                        }
                    }
                }
                if ( s_stars )
                {
                    const uint32_t h = (uint32_t)p * 2654435761u ^ (uint32_t)r * 40503u;
                    if ( (((h >> 7) % 61u) == 0u) && (RD_HORIZON - 14 > r) )
                    {
                        if ( (h >> 3) & 3u )
                        {
                            c = RGB565(0xF0F4FF);
                        }
                        else
                        {
                            c = RGB565(0xFFE8A0);
                        }
                    }
                    if ( comet_col )
                    {
                        int row;
                        if ( 0 < cdx )
                        {
                            row = 10 + (cdx / 3);
                        }
                        else
                        {
                            row = 10 + 0;
                        }
                        if ( (1 >= cdx) && (9 <= r) && (12 >= r) )
                        {
                            c = RGB565(0xFFFFFF);
                        }
                        else if ( (1 < cdx) && (r == row || (20 > cdx && row + 1 == r)) )
                        {
                            if ( 16 > cdx )
                            {
                                c = RGB565(mix(0xBFF4FF, 0x2C3264, cdx, 60));
                            }
                            else
                            {
                                c = RGB565(mix(0x6AA8E0, 0x2C3264, cdx, 60));
                            }
                        }
                    }
                }
            }
            *out = c;
        }
    }
}

void rd_sky(uint16_t *fb, const rd_camera_t *cam, uint32_t now_ms)
{
    if ( !s_pano )
    {
        sky_plain(fb, cam, now_ms);
        return;
    }
    /* A full turn is the whole panorama, so it never jumps; close enough to
     * focal pixels a radian that the hills turn with the ground. */
    int off = (int)lrintf(cam->angle * (float)PANO / (2.0f * (float)M_PI)) % PANO;
    if ( 0 > off )
    {
        off += PANO;
    }
    const int drift = (int)(now_ms / 400u) % PANO;
    for ( int i = 0; RD_W > i; i++ )
    {
        const int p = (off + i) % PANO;
        uint16_t *out = fb + i;
        const uint16_t *src = s_pano + p * RD_HORIZON;
        for ( int r = 0; RD_HORIZON > r; r++, out += RD_W )
        {
            *out = src[r];
        }
        if ( !s_clouds )
        {
            continue;
        }
        /* The clouds drift over the sky, behind the hills: rows (ctop, cbot] above the far ridge. */
        int cp = p - drift;
        if ( 0 > cp )
        {
            cp += PANO;
        }
        const int cbot = s_cloud_bot[cp], ctop = cbot - s_cloud_h[cp];
        int ridge;
        if ( s_far[p] > s_near[p] )
        {
            ridge = s_far[p];
        }
        else
        {
            ridge = s_near[p];
        }
        const int last = RD_HORIZON - 1 - ridge;   /* the lowest row the hills leave to the sky */
        for ( int r = at_least_0(ctop + 1); (r <= cbot) && (r <= last); r++ )
        {
            if ( r == cbot )
            {
                fb[r * RD_W + i] = s_cloud_shade;
            }
            else
            {
                fb[r * RD_W + i] = s_cloud_c;
            }
        }
    }
}

void rd_ground(uint16_t *fb, const track_t *t, const rd_camera_t *cam)
{
    const float fx = cosf(cam->angle), fy = sinf(cam->angle);
    const float rx = -fy, ry = fx;   /* right, in a y-down world */
    const uint8_t *tex = t->tex;
    for ( int row = RD_HORIZON; RD_VIEW_H > row; row++ )
    {
        const float dy = (float)(row - RD_HORIZON) + 0.5f;
        const float z = cam->height * cam->focal / dy;
        const float step = z / cam->focal;
        const float half = 0.5f * (float)RD_W - 0.5f;
        /* The row's leftmost pixel, and how far one pixel to the right moves. */
        int32_t x = (int32_t)((cam->x + fx * z - rx * step * half) * 65536.0f);
        int32_t y = (int32_t)((cam->y + fy * z - ry * step * half) * 65536.0f);
        const int32_t sx = (int32_t)(rx * step * 65536.0f), sy = (int32_t)(ry * step * 65536.0f);
        int fog;
        if ( 520.0f < z )
        {
            fog = 3;
        }
        else if ( 340.0f < z )
        {
            fog = 2;
        }
        else if ( 200.0f < z )
        {
            fog = 1;
        }
        else
        {
            fog = 0;
        }
        const uint16_t *pal = s_ground[fog];
        uint16_t *out = fb + row * RD_W;
        for ( int i = 0; RD_W > i; i++ )
        {
            const uint32_t tx = (uint32_t)(x >> 16), ty = (uint32_t)(y >> 16);
            if ( (tx | ty) < TK_SIZE )
            {
                out[i] = pal[tex[(ty << 10) | tx]];
            }
            else
            {
                out[i] = pal[TK_C_FOREST];
            }
            x += sx;
            y += sy;
        }
    }
}

int rd_project(const rd_camera_t *cam, float wx, float wy, float *sx, float *sy, float *scale)
{
    const float fx = cosf(cam->angle), fy = sinf(cam->angle);
    const float dx = wx - cam->x, dy = wy - cam->y;
    const float z = dx * fx + dy * fy;          /* ahead */
    const float lat = dx * -fy + dy * fx;       /* to the right */
    if ( 4.0f > z )
    {
        return 0;
    }
    *scale = cam->focal / z;
    *sx = 0.5f * (float)RD_W + lat * *scale;
    *sy = (float)RD_HORIZON + cam->height * *scale;
    return 1;
}

/** @brief Half as bright: the shadow under a kart. */
static inline uint16_t darken(uint16_t c)
{
    return (uint16_t)((c >> 1) & 0x7BEF);
}

static void kart_draw(uint16_t *fb, const rd_camera_t *cam, float x, float y, float angle, float lift,
                      const uint16_t *pal, bool ghost);
static void kart_draw_at(uint16_t *fb, const rd_camera_t *cam, const rd_kart_fx_t *k, const uint16_t *pal);

/* ---- things with volume -------------------------------------------------- */

typedef struct { float z, lat, up; } eye_pt_t;   /* ahead of the eye, to its right, over the ground */

static eye_pt_t to_eye(const rd_camera_t *cam, float x, float y, float up)
{
    const float fx = cosf(cam->angle), fy = sinf(cam->angle), dx = x - cam->x, dy = y - cam->y;
    return (eye_pt_t){ dx * fx + dy * fy, dy * fx - dx * fy, up };
}

#define NEAR_Z 4.0f

/** @brief A flat convex quad in the world, clipped at the eye and filled. */
static void quad(uint16_t *fb, const rd_camera_t *cam, const eye_pt_t p[4], uint16_t c)
{
    float sx[8], sy[8];
    int32_t n = 0;
    for ( int32_t i = 0; 4 > i; i++ )
    {
        const eye_pt_t *a = &p[i], *b = &p[(i + 1) & 3];
        if ( NEAR_Z <= a->z )
        {
            const float k = cam->focal / a->z;
            sx[n] = 0.5f * (float)RD_W + a->lat * k;
            sy[n++] = (float)RD_HORIZON + (cam->height - a->up) * k;
        }
        if ( (NEAR_Z <= a->z) != (NEAR_Z <= b->z) )
        {
            const float u = (NEAR_Z - a->z) / (b->z - a->z), k = cam->focal / NEAR_Z;
            sx[n] = 0.5f * (float)RD_W + (a->lat + (b->lat - a->lat) * u) * k;
            sy[n++] = (float)RD_HORIZON + (cam->height - a->up - (b->up - a->up) * u) * k;
        }
    }
    if ( 3 > n )
    {
        return;
    }
    float top = sy[0], bottom = sy[0];
    for ( int32_t i = 1; i < n; i++ )
    {
        top = fminf(top, sy[i]);
        bottom = fmaxf(bottom, sy[i]);
    }
    const int32_t y1 = (int32_t)fminf(ceilf(bottom), (float)RD_VIEW_H);
    for ( int32_t y = (int32_t)fmaxf(floorf(top), 0.0f); y < y1; y++ )
    {
        const float mid = (float)y + 0.5f;
        float l = 1e9f, r = -1e9f;
        for ( int32_t i = 0; i < n; i++ )
        {
            const int32_t j = (i + 1) % n;
            if ( (sy[i] <= mid) == (sy[j] <= mid) )
            {
                continue;
            }
            const float x = sx[i] + (sx[j] - sx[i]) * (mid - sy[i]) / (sy[j] - sy[i]);
            l = fminf(l, x);
            r = fmaxf(r, x);
        }
        const int32_t x0 = (int32_t)fmaxf(ceilf(l - 0.5f), 0.0f), x1 = (int32_t)fminf(ceilf(r - 0.5f), (float)RD_W);
        for ( int32_t x = x0; x < x1; x++ )
        {
            fb[y * RD_W + x] = c;
        }
    }
}

/** @brief A point of a ramp: @p s round the lap, @p o across, up to the slope's height there (or on the ground). */
static eye_pt_t ramp_pt(const rd_camera_t *cam, const track_t *t, const tk_feature_t *f, float s, float o, bool top)
{
    const float in = fminf(fmaxf(s, (float)f->s0), (float)f->s1);
    const tk_line_t *l = track_at(t, (int32_t)in);
    float up = 0.0f;
    if ( top )
    {
        up = track_ramp_top(f) * (in - (float)f->s0) / (float)(f->s1 - f->s0);
    }
    return to_eye(cam, l->x - l->dy * o, l->y + l->dx * o, up);
}

#define RAMP_STRIPE 7   /* texels of a stripe along the ramp */
#define RAMP_POLE   9.0f   /* texels a pole stands over the edge */
#define RAMP_SLANT  6   /* ...and how far its arrow's sides trail its point */

void rd_ramp(uint16_t *fb, const rd_camera_t *cam, const track_t *t, const tk_feature_t *f)
{
    const float o0 = (float)f->o0, o1 = (float)f->o1, mid = 0.5f * (o0 + o1), s0 = (float)f->s0, s1 = (float)f->s1;
    /* The face it ends on and its two sides; then the slope, which hides what of them the eye does not see. */
    const eye_pt_t back[4] = { ramp_pt(cam, t, f, s1, o0, false), ramp_pt(cam, t, f, s1, o1, false),
                               ramp_pt(cam, t, f, s1, o1, true), ramp_pt(cam, t, f, s1, o0, true) };
    const eye_pt_t left[4] = { ramp_pt(cam, t, f, s0, o0, false), ramp_pt(cam, t, f, s1, o0, false), back[3], back[3] };
    const eye_pt_t right[4] = { ramp_pt(cam, t, f, s0, o1, false), ramp_pt(cam, t, f, s1, o1, false), back[2], back[2] };
    quad(fb, cam, back, RGB565(0x0B2A4A));
    quad(fb, cam, left, RGB565(0x0F3A66));
    quad(fb, cam, right, RGB565(0x0F3A66));
    for ( int32_t i = 0; (float)(i * RAMP_STRIPE) < s1 - s0 + RAMP_SLANT; i++ )
    {
        const float a = s0 + (float)(i * RAMP_STRIPE), b = a + RAMP_STRIPE;
        uint16_t c = RGB565(0x028AC2);
        if ( 1 == (i & 1) )
        {
            c = RGB565(0xE8F6FF);
        }
        const eye_pt_t l[4] = { ramp_pt(cam, t, f, a - RAMP_SLANT, o0, true), ramp_pt(cam, t, f, a, mid, true),
                                ramp_pt(cam, t, f, b, mid, true), ramp_pt(cam, t, f, b - RAMP_SLANT, o0, true) };
        const eye_pt_t r[4] = { l[1], ramp_pt(cam, t, f, a - RAMP_SLANT, o1, true),
                                ramp_pt(cam, t, f, b - RAMP_SLANT, o1, true), l[2] };
        quad(fb, cam, l, c);
        quad(fb, cam, r, c);
    }
    /* The edge it flies off: a yellow lip. */
    const eye_pt_t lip[4] = { ramp_pt(cam, t, f, s1 - 3.0f, o0, true), ramp_pt(cam, t, f, s1 - 3.0f, o1, true), back[2], back[3] };
    quad(fb, cam, lip, RGB565(0xFFAC00));
    /* Two poles at the edge with a pennant each: it reads as a ramp from afar, and from any side. */
    const tk_line_t *l = track_at(t, f->s1);
    const float top = track_ramp_top(f) + RAMP_POLE;
    const float hx = -sinf(cam->angle), hy = cosf(cam->angle);   /* they face the eye, whatever its side */
    for ( int32_t side = 0; 2 > side; side++ )
    {
        float o = o0;
        float out = -1.0f;
        if ( 1 == side )
        {
            o = o1;
            out = 1.0f;
        }
        const float x = l->x - l->dy * o, y = l->y + l->dx * o;
        const eye_pt_t pole[4] = { to_eye(cam, x - hx * 0.5f, y - hy * 0.5f, 0.0f), to_eye(cam, x + hx * 0.5f, y + hy * 0.5f, 0.0f),
                                   to_eye(cam, x + hx * 0.5f, y + hy * 0.5f, top), to_eye(cam, x - hx * 0.5f, y - hy * 0.5f, top) };
        const eye_pt_t flag[4] = { to_eye(cam, x, y, top), to_eye(cam, x + hx * 5.0f * out, y + hy * 5.0f * out, top - 2.0f),
                                   to_eye(cam, x, y, top - 4.0f), to_eye(cam, x, y, top - 4.0f) };
        quad(fb, cam, pole, RGB565(PAL_INK));
        quad(fb, cam, flag, RGB565(0xFFAC00));
    }
}

/** @brief A point of a hoop over the road at @p l: @p o across, @p up high. */
static eye_pt_t hoop_pt(const rd_camera_t *cam, const tk_line_t *l, float o, float up)
{
    return to_eye(cam, l->x - l->dy * o, l->y + l->dx * o, up);
}

#define HOOP_N 10        /* straight pieces in a hoop */

void rd_arch(uint16_t *fb, const rd_camera_t *cam, const track_t *t, int s, int n, uint32_t now_ms)
{
    /* Per world: how thick, how high, its body and what shines along the inside. The sea's are a whale's ribs: open at
     * the top, thinner towards it. */
    static const struct { float thick, high; uint32_t body, dark, shine[2]; } HOOP[] = {
        { 5.0f, 46.0f, 0x2A3440, 0x161C24, { 0x35E0F0, 0xFFFFFF } },
        { 3.2f, 44.0f, 0x2A1C58, 0x1A1238, { 0xFF3FA4, 0x35E0F0 } },
        { 11.0f, 46.0f, 0x33272E, 0x241A20, { 0xFF6A14, 0xFFB62C } },
        { 4.4f, 50.0f, 0xF2ECD8, 0xC4BCA4, { 0xF2ECD8, 0xF2ECD8 } },
    };
    if ( !world_is(t->def->theme) )
    {
        return;
    }
    const int w = t->def->theme - TK_THEME_KODE;
    const tk_line_t *l = track_at(t, s);
    const float wide = (float)(t->def->half_w + t->def->verge + 3);
    const uint32_t lit = HOOP[w].shine[(now_ms / 140u + (uint32_t)(64 - n)) % 4u == 0u];
    for ( int i = 0; HOOP_N > i; i++ )
    {
        if ( (TK_THEME_SEA == t->def->theme) && ((HOOP_N / 2 == i) || (HOOP_N / 2 - 1 == i)) )
        {
            continue;
        }
        eye_pt_t out[2], in[2], gap[2];
        for ( int k = 0; 2 > k; k++ )
        {
            float o, up, thick = HOOP[w].thick;
            const float a = (float)M_PI * (float)(i + k) / (float)HOOP_N;
            if ( TK_THEME_NEON == t->def->theme )
            {
                /* The city's are gantries: straight legs, a flat top with cut corners. */
                o = -fmaxf(-1.0f, fminf(1.0f, 1.35f * cosf(a)));
                up = fminf(1.0f, 1.9f * sinf(a));
            }
            else
            {
                o = -cosf(a);
                up = sinf(a);
            }
            if ( TK_THEME_SEA == t->def->theme )
            {
                thick *= 1.25f - 0.8f * up;
            }
            if ( TK_THEME_VOLCANO == t->def->theme )
            {
                thick *= 0.8f + 0.5f * (float)((i + k + n) * 7 % 5) / 4.0f;   /* rough stone */
            }
            out[k] = hoop_pt(cam, l, o * (wide + thick), up * (HOOP[w].high + thick));
            in[k] = hoop_pt(cam, l, o * wide, up * HOOP[w].high);
            gap[k] = hoop_pt(cam, l, o * (wide + 0.36f * thick), up * (HOOP[w].high + 0.36f * thick));
        }
        const eye_pt_t body[4] = { out[0], out[1], in[1], in[0] }, line[4] = { gap[0], gap[1], in[1], in[0] };
        uint32_t c = HOOP[w].body;
        if ( (HOOP_N / 2 <= i) || ((TK_THEME_VOLCANO == t->def->theme) && (0 == i % 3)) )
        {
            c = HOOP[w].dark;
        }
        quad(fb, cam, body, RGB565(c));
        if ( TK_THEME_SEA != t->def->theme )
        {
            quad(fb, cam, line, RGB565(lit));
        }
    }
}

/** @brief A line of air: from @p back0 to @p back1 texels behind a kart's middle, @p side to its right, @p up high. */
static void air_line(uint16_t *fb, const rd_camera_t *cam, const rd_kart_fx_t *k, float back0, float back1, float side, float up)
{
    const float fx = cosf(k->angle), fy = sinf(k->angle);
    const float wide = 0.6f;
    const eye_pt_t p[4] = {
        to_eye(cam, k->x - fx * back0 - fy * side, k->y - fy * back0 + fx * side, up),
        to_eye(cam, k->x - fx * back1 - fy * side, k->y - fy * back1 + fx * side, up),
        to_eye(cam, k->x - fx * back1 - fy * side, k->y - fy * back1 + fx * side, up + wide),
        to_eye(cam, k->x - fx * back0 - fy * side, k->y - fy * back0 + fx * side, up + wide),
    };
    quad(fb, cam, p, RGB565(0xFFFFFF));
}

void rd_kart(uint16_t *fb, const rd_camera_t *cam, float x, float y, float angle, float lift, int who)
{
    kart_draw(fb, cam, x, y, angle, lift, s_cast[who % RD_CHARACTERS], false);
}

void rd_kart_ghost(uint16_t *fb, const rd_camera_t *cam, float x, float y, float z, float angle)
{
    static uint16_t pale[SPR_COLOURS];
    if ( !pale[SPR_INK] )
    {
        for ( int c = 1; SPR_COLOURS > c; c++ )
        {
            pale[c] = RGB565(0xC8E4F8);
        }
        pale[SPR_INK] = RGB565(0x6A8AA8);
        pale[SPR_BODY_D] = pale[SPR_FUR_D] = RGB565(0x9CC0E0);
    }
    kart_draw(fb, cam, x, y, angle, z, pale, true);
}

/** @brief A square blob of @p r screen pixels at world (wx, wy) raised @p up texels. */
static void blob(uint16_t *fb, const rd_camera_t *cam, float wx, float wy, float up, float r, uint16_t c)
{
    float sx, sy, sc;
    if ( !rd_project(cam, wx, wy, &sx, &sy, &sc) )
    {
        return;
    }
    int rr;
    if ( (int)(r * sc / 3.0f + 0.5f) > 0 )
    {
        rr = (int)(r * sc / 3.0f + 0.5f);
    }
    else
    {
        rr = 1;
    }
    const int cx = (int)sx, cy = (int)(sy - up * sc);
    for ( int y = cy - rr; y <= cy; y++ )
    {
        for ( int x = cx - rr / 2; cx + rr / 2 >= x; x++ )
        {
            if ( ((unsigned)x < RD_W) && ((unsigned)y < RD_VIEW_H) )
            {
                fb[y * RD_W + x] = c;
            }
        }
    }
}

static uint32_t fx_hash(uint32_t a)
{
    a = (a ^ 61u) ^ (a >> 16);
    a *= 9u;
    a ^= a >> 4;
    a *= 0x27d4eb2du;
    return a ^ (a >> 15);
}

void rd_kart_fx(uint16_t *fb, const rd_camera_t *cam, const rd_kart_fx_t *k, int who, uint32_t now_ms)
{
    const float fx = cosf(k->angle), fy = sinf(k->angle), rx = -fy, ry = fx;
    const uint32_t tick = now_ms / 50u;
    /* The slipstream: streaks of air closing in on the kart as its push nears. */
    if ( 0.12f < k->slip )
    {
        const int32_t lines = 3 + (int32_t)(5.0f * k->slip);
        for ( int32_t i = 0; i < lines; i++ )
        {
            const uint32_t h = fx_hash((uint32_t)i * 29u + (uint32_t)who * 7u + (now_ms / 260u) * 3u);
            const float run = (float)((now_ms + (h & 255u)) % 260u) / 260.0f;   /* it flows back past the kart */
            const float at = -26.0f + 34.0f * run, len = 5.0f + 7.0f * k->slip;
            float side = 4.8f + (float)(h >> 8 & 3) * (1.6f - k->slip);
            if ( 1 == (i & 1) )
            {
                side = -side;
            }
            air_line(fb, cam, k, at, at + len, side, 1.0f + (float)(h >> 10 & 7) + k->ground + k->lift);
        }
    }
    /* Dust first: it rises behind the kart. */
    if ( k->rough )
    {
        for ( int i = 0; 4 > i; i++ )
        {
            const uint32_t h = fx_hash(tick * 7u + (uint32_t)i + (uint32_t)who * 101u);
            const float back = 5.0f + (float)(h % 5), side = ((float)(h >> 4 & 7) - 3.5f);
            if ( (h >> 12) & 1 )
            {
                blob(fb, cam, k->x - fx * back + rx * side, k->y - fy * back + ry * side, (float)(h >> 8 & 3), 1.6f, (RGB565(0xC8B48C)));
            }
            else
            {
                blob(fb, cam, k->x - fx * back + rx * side, k->y - fy * back + ry * side, (float)(h >> 8 & 3), 1.6f, (RGB565(0xA89470)));
            }
        }
    }
    if ( k->star )
    {
        /* Gold and the character's own colours, alternating fast. */
        static uint16_t gold[SPR_COLOURS];
        if ( !gold[SPR_INK] )
        {
            for ( int c = 0; SPR_COLOURS > c; c++ )
            {
                gold[c] = s_cast[0][c];
            }
            for ( int t = 0; 3 > t; t++ )
            {
                gold[SPR_BODY_L + t] = gold[SPR_FUR_L + t] = RGB565(0xFFE070 - 0x181800 * (uint32_t)t);
            }
        }
        if ( tick & 1 )
        {
            kart_draw_at(fb, cam, k, gold);
        }
        else
        {
            kart_draw_at(fb, cam, k, s_cast[who % RD_CHARACTERS]);
        }
    }
    else
    {
        kart_draw_at(fb, cam, k, s_cast[who % RD_CHARACTERS]);
    }
    /* Flames out of the exhausts. */
    if ( k->boost )
    {
        for ( int side = -1; 1 >= side; side += 2 )
        {
            const uint32_t h = fx_hash(tick + (uint32_t)side * 13u);
            const float len = 4.0f + (float)(h % 3);
            if ( h & 1 )
            {
                blob(fb, cam, k->x - fx * len + rx * 1.0f * side, k->y - fy * len + ry * 1.0f * side, 1.6f + k->ground + k->lift, 1.8f, (RGB565(0xFFD040)));
            }
            else
            {
                blob(fb, cam, k->x - fx * len + rx * 1.0f * side, k->y - fy * len + ry * 1.0f * side, 1.6f + k->ground + k->lift, 1.8f, (RGB565(0xFF6A00)));
            }
        }
    }
    /* Spun out: three little stars circling over the driver's head. */
    if ( k->dizzy )
    {
        for ( int i = 0; 3 > i; i++ )
        {
            const float a = (float)now_ms * 0.008f + (float)i * 2.094f;
            if ( 1 == i )
            {
                blob(fb, cam, k->x + cosf(a) * 3.5f, k->y + sinf(a) * 3.5f, 7.0f + k->ground + k->lift + 0.6f * sinf(a * 2.0f), 1.3f, (RGB565(0xFFFFFF)));
            }
            else
            {
                blob(fb, cam, k->x + cosf(a) * 3.5f, k->y + sinf(a) * 3.5f, 7.0f + k->ground + k->lift + 0.6f * sinf(a * 2.0f), 1.3f, (RGB565(0xFFD84A)));
            }
        }
    }
    /* Sparks at the rear wheels while drifting: white, then the charge's colour. */
    if ( k->drift )
    {
        uint16_t c;
        if ( 2 == k->charge )
        {
            c = RGB565(0xFF7A10);
        }
        else if ( 1 == k->charge )
        {
            c = RGB565(0x40A0FF);
        }
        else
        {
            c = RGB565(0xF0F0F0);
        }
        for ( int side = -1; 1 >= side; side += 2 )
        {
            for ( int i = 0; 4 > i; i++ )
            {
                const uint32_t h = fx_hash(tick * 3u + (uint32_t)i * 17u + (uint32_t)(side + 1) * 5u);
                if ( (h & 3) == 0 )
                {
                    continue;
                }
                const float back = 3.5f + (float)(h >> 2 & 3), wide = 3.6f + (float)(h >> 4 & 1);
                blob(fb, cam, k->x - fx * back + rx * wide * side, k->y - fy * back + ry * wide * side,
                     (float)(h >> 6 & 1) + k->ground + k->lift, 1.4f + 0.8f * (float)(k->charge), c);
            }
        }
    }
}

#define LIFT_OFF 3.0f   /* texels up from which the shadow is a spot of its own on the ground */

/** @brief The shadow of a kart in the air, at (sx, base) on the glass, @p px pixels per sprite pixel. */
static void shadow_draw(uint16_t *fb, float sx, float base, float px, float lift)
{
    /* The shadow: an ellipse on the ground, smaller the higher the kart. */
    const float small = 1.0f / (1.0f + 0.03f * lift), rx = 9.5f * px * small, ry = 3.6f * px * small;
    const int32_t last_y = (int32_t)(base + ry), last_x = (int32_t)(sx + rx);
    for ( int32_t y = at_least_0((int32_t)(base - ry)); (y <= last_y) && (RD_VIEW_H > y); y++ )
    {
        for ( int32_t x = at_least_0((int32_t)(sx - rx)); (x <= last_x) && (RD_W > x); x++ )
        {
            const float ex = ((float)x + 0.5f - sx) / rx, ey = ((float)y + 0.5f - base) / ry;
            if ( 1.0f >= ex * ex + ey * ey )
            {
                fb[y * RD_W + x] = darken(fb[y * RD_W + x]);
            }
        }
    }
}

/** @brief The pirouette: the kart rolls once in the air over its shadow, Kody up with his arms out. */
static void trick_draw(uint16_t *fb, const rd_camera_t *cam, const rd_kart_fx_t *k, const uint16_t *pal)
{
    float sx, sy, sc;
    if ( !rd_project(cam, k->x, k->y, &sx, &sy, &sc) )
    {
        return;
    }
    const float px = sc / RD_SPRITE_PER_TEXEL;
    const float inv = 1.0f / px, half = 0.5f * TRICK_S * px;
    const float base = sy - k->ground * sc;
    shadow_draw(fb, sx, base, px, k->lift);
    const uint8_t *spr = TRICK_PX[(int32_t)(k->trick * TRICK_VIEWS) % TRICK_VIEWS];
    const float cy = base - k->lift * sc - TRICK_UP * px;
    const int32_t end_y = (int32_t)ceilf(cy + half), end_x = (int32_t)ceilf(sx + half);
    for ( int32_t y = at_least_0((int32_t)floorf(cy - half)); (y < end_y) && (RD_VIEW_H > y); y++ )
    {
        const float fv = ((float)y + 0.5f - cy + half) * inv;
        for ( int32_t x = at_least_0((int32_t)floorf(sx - half)); (x < end_x) && (RD_W > x); x++ )
        {
            const float fu = ((float)x + 0.5f - sx + half) * inv;
            if ( (0.0f > fu) || (0.0f > fv) || (TRICK_S <= fu) || (TRICK_S <= fv) )
            {
                continue;
            }
            const uint8_t c = spr[(int32_t)fv * TRICK_S + (int32_t)fu];
            if ( SPR_NONE != c )
            {
                fb[y * RD_W + x] = pal[c];
            }
        }
    }
}

/** @brief The kart of @p k: on the road, up a ramp or in the air. */
static void kart_draw_at(uint16_t *fb, const rd_camera_t *cam, const rd_kart_fx_t *k, const uint16_t *pal)
{
    if ( (0.0f < k->trick) && (1.0f > k->trick) )
    {
        trick_draw(fb, cam, k, pal);
        return;
    }
    rd_camera_t c = *cam;
    if ( LIFT_OFF < k->lift )
    {
        float sx, sy, sc;
        if ( rd_project(cam, k->x, k->y, &sx, &sy, &sc) )
        {
            shadow_draw(fb, sx, sy - k->ground * sc, sc / RD_SPRITE_PER_TEXEL, k->lift);
        }
    }
    c.height -= k->ground;   /* the ground it stands on (and its shadow falls on) is that much nearer the eye */
    kart_draw(fb, &c, k->x, k->y, k->angle, k->lift, pal, false);
}

static void kart_draw(uint16_t *fb, const rd_camera_t *cam, float x, float y, float angle, float lift,
                      const uint16_t *pal, bool ghost)
{
    float sx, sy, sc;
    if ( !rd_project(cam, x, y, &sx, &sy, &sc) )
    {
        return;
    }
    const float k = sc / RD_SPRITE_PER_TEXEL;          /* screen pixels per sprite pixel */
    if ( 0.12f > k )
    {
        return;
    }                             /* a dot on the horizon: skip it */
    /* Which view: view i is seen by an eye turned i slices to the kart's left
     * (gen-sprites.mjs), so it is the kart's heading minus the eye's. A kart
     * steering right of the eye shows its nose to the right. */
    float rel = angle - cam->angle;
    const float slice = 2.0f * (float)M_PI / KART_VIEWS;
    int view = (int)lrintf(rel / slice) % KART_VIEWS;
    if ( 0 > view )
    {
        view += KART_VIEWS;
    }
    const uint8_t *spr = KART_PX[view];
    const float up = lift * sc;                        /* a hop lifts the kart, not its shadow */
    const int x0 = (int)floorf(sx - KART_OX * k), x1 = (int)ceilf(sx + (KART_SW - KART_OX) * k);
    const int y0 = (int)floorf(sy - KART_OY * k - up), y1 = (int)ceilf(sy + (KART_SH - KART_OY) * k);
    const float inv = 1.0f / k;
    for ( int py = at_least_0(y0); (py < y1) && (RD_VIEW_H > py); py++ )
    {
        const float v_kart = ((float)py + 0.5f - (sy - up)) * inv + KART_OY;
        const float v_ground = ((float)py + 0.5f - sy) * inv + KART_OY;
        for ( int px = at_least_0(x0); (px < x1) && (RD_W > px); px++ )
        {
            const int u = (int)(((float)px + 0.5f - sx) * inv + KART_OX);
            if ( (unsigned)u >= KART_SW )
            {
                continue;
            }
            const int vk = (int)v_kart, vg = (int)v_ground;
            if ( ghost && ((px + py) & 1) )
            {
                continue;
            }   /* a ghost: every other pixel, no shadow */
            uint16_t *dst = &fb[py * RD_W + px];
            uint8_t c;
            if ( ((unsigned)vk < KART_SH) && (0.0f <= v_kart) )
            {
                c = spr[vk * KART_SW + u];
            }
            else
            {
                c = 0;
            }
            if ( c && (SPR_SHADOW != c) )
            {
                *dst = pal[c];
            }
            else if ( !ghost && (LIFT_OFF >= lift) && ((unsigned)vg < KART_SH) && (0.0f <= v_ground) && (SPR_SHADOW == spr[vg * KART_SW + u]) )
            {
                *dst = darken(*dst);
            }
        }
    }
}

static void billboard(uint16_t *fb, const rd_camera_t *cam, float x, float y, float lift, const item_sprite_t *sp,
                      float wide, const uint16_t *pal)
{
    float sx, sy, sc;
    if ( !rd_project(cam, x, y, &sx, &sy, &sc) )
    {
        return;
    }
    const float k = sc * wide / (float)sp->w;          /* screen pixels per sprite pixel */
    if ( 0.15f > k )
    {
        return;
    }
    const float top = sy - lift * sc - (float)sp->h * k, left = sx - 0.5f * (float)sp->w * k;
    const int x0 = (int)floorf(left), x1 = (int)ceilf(left + sp->w * k);
    const int y0 = (int)floorf(top), y1 = (int)ceilf(top + sp->h * k);
    const float inv = 1.0f / k;
    for ( int py = at_least_0(y0); (py < y1) && (RD_VIEW_H > py); py++ )
    {
        const int v = (int)(((float)py + 0.5f - top) * inv);
        if ( (unsigned)v >= sp->h )
        {
            continue;
        }
        for ( int px = at_least_0(x0); (px < x1) && (RD_W > px); px++ )
        {
            const int u = (int)(((float)px + 0.5f - left) * inv);
            if ( (unsigned)u >= sp->w )
            {
                continue;
            }
            const uint8_t c = sp->px[v * sp->w + u];
            if ( c )
            {
                fb[py * RD_W + px] = pal[c];
            }
        }
    }
}

void rd_billboard(uint16_t *fb, const rd_camera_t *cam, float x, float y, float lift, rd_item_sprite_t what, float wide)
{
    if ( RD_ITEM_SPRITES <= what )
    {
        return;
    }
    billboard(fb, cam, x, y, lift, ITEM_SPRITES[what], wide, s_items);
}

void rd_decor(uint16_t *fb, const rd_camera_t *cam, float x, float y, int kind)
{
    /* Per theme: what a tree, a bush, a sign and a tyre stack are, and how wide (texels). */
    static const struct { uint8_t what; uint8_t wide; } DECOR[TK_THEMES][TK_D_KINDS] = {
        [TK_THEME_PARK]   = { { RD_TREE, 14 }, { RD_BUSH, 9 }, { RD_SIGN, 16 }, { RD_TYRES, 6 } },
        [TK_THEME_BEACH]  = { { RD_PALM, 14 }, { RD_UMBRELLA, 9 }, { RD_SIGN, 16 }, { RD_TYRES, 6 } },
        [TK_THEME_SNOW]   = { { RD_PINE, 14 }, { RD_SNOWMAN, 9 }, { RD_SIGN, 16 }, { RD_TYRES, 6 } },
        [TK_THEME_WOODS]  = { { RD_TREE, 15 }, { RD_BUSH, 9 }, { RD_SIGN, 16 }, { RD_TYRES, 6 } },
        [TK_THEME_CANYON] = { { RD_CACTUS, 9 }, { RD_ROCK, 11 }, { RD_SIGN, 16 }, { RD_TYRES, 6 } },
        [TK_THEME_NIGHT]  = { { RD_TREE, 13 }, { RD_LAMP, 5 }, { RD_SIGN, 16 }, { RD_TYRES, 6 } },
        [TK_THEME_FIELDS] = { { RD_SUNFLOWER, 8 }, { RD_BUSH, 9 }, { RD_SIGN, 16 }, { RD_TYRES, 6 } },
        [TK_THEME_KODE]    = { { RD_CAPACITOR, 12 }, { RD_RESISTOR, 12 }, { RD_CHIP, 20 }, { RD_LED, 7 }, { RD_COIL, 40 }, { RD_BATTERY, 46 } },
        [TK_THEME_NEON]    = { { RD_FLATS, 18 }, { RD_CAB, 13 }, { RD_NEONSIGN, 12 }, { RD_BOLLARD, 5 }, { RD_TOWER, 38 }, { RD_CART, 22 } },
        [TK_THEME_VOLCANO] = { { RD_BURNT, 14 }, { RD_HOTROCK, 14 }, { RD_WARNING, 15 }, { RD_SHARD, 8 }, { RD_FOUNTAIN, 40 }, { RD_IDOL, 30 } },
        [TK_THEME_SEA]     = { { RD_KELP, 12 }, { RD_CORAL, 13 }, { RD_SEASIGN, 15 }, { RD_SHELL, 8 }, { RD_WRECK, 56 }, { RD_JELLY, 20 } },
    };
    if ( (unsigned)kind >= TK_D_KINDS )
    {
        return;
    }
    int th;
    if ( (unsigned)s_theme < TK_THEMES )
    {
        th = s_theme;
    }
    else
    {
        th = 0;
    }
    if ( 0u == DECOR[th][kind].wide )
    {
        return;   /* no landmarks here */
    }
    float lift = 0.0f;
    if ( RD_JELLY == DECOR[th][kind].what )
    {
        lift = 14.0f;   /* it swims */
    }
    billboard(fb, cam, x, y, lift, ITEM_SPRITES[DECOR[th][kind].what], (float)DECOR[th][kind].wide, s_decor);
}

void rd_crosser(uint16_t *fb, const rd_camera_t *cam, float x, float y, uint32_t now_ms)
{
    float sx, sy, sc;
    if ( rd_project(cam, x, y, &sx, &sy, &sc) )
    {
        shadow_draw(fb, sx, sy, sc, 0.0f);   /* as wide as what it hits */
    }
    billboard(fb, cam, x, y, 3.0f + 1.5f * sinf((float)now_ms * 0.004f), ITEM_SPRITES[RD_JELLY], 20.0f, s_decor);
}

void rd_icon_size(rd_item_sprite_t what, int *w, int *h)
{
    const item_sprite_t *sp;
    if ( RD_ITEM_SPRITES > what )
    {
        sp = ITEM_SPRITES[what];
    }
    else
    {
        sp = ITEM_SPRITES[RD_BOX];
    }
    *w = sp->w;
    *h = sp->h;
}

void rd_icon(uint16_t *fb, int x, int y, rd_item_sprite_t what, int scale)
{
    if ( RD_ITEM_SPRITES <= what )
    {
        return;
    }
    const item_sprite_t *sp = ITEM_SPRITES[what];
    for ( int v = 0; sp->h * scale > v; v++ )
    {
        for ( int u = 0; sp->w * scale > u; u++ )
        {
            const int X = x + u, Y = y + v;
            const uint8_t c = sp->px[(v / scale) * sp->w + u / scale];
            if ( c && (X >= 0) && (Y >= 0) && (X < RD_W) && (Y < RD_H) )
            {
                fb[Y * RD_W + X] = s_items[c];
            }
        }
    }
}
