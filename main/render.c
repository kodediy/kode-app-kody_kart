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

static const sky_t SKIES[TK_THEMES] = {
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
    static const uint32_t FOG[TK_THEMES] = { HAZE, HAZE, HAZE, 0xEAD6BC, 0xE6A878, 0x1E2448, 0xCDEBFA };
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

static int s_theme;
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

void rd_weather(uint16_t *fb, const rd_camera_t *cam, uint32_t now_ms)
{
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

void rd_kart(uint16_t *fb, const rd_camera_t *cam, float x, float y, float angle, float lift, int who)
{
    kart_draw(fb, cam, x, y, angle, lift, s_cast[who % RD_CHARACTERS], false);
}

void rd_kart_ghost(uint16_t *fb, const rd_camera_t *cam, float x, float y, float angle)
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
    kart_draw(fb, cam, x, y, angle, 0.0f, pale, true);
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
            kart_draw(fb, cam, k->x, k->y, k->angle, k->lift, gold, false);
        }
        else
        {
            kart_draw(fb, cam, k->x, k->y, k->angle, k->lift, s_cast[who % RD_CHARACTERS], false);
        }
    }
    else
    {
        rd_kart(fb, cam, k->x, k->y, k->angle, k->lift, who);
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
                blob(fb, cam, k->x - fx * len + rx * 1.0f * side, k->y - fy * len + ry * 1.0f * side, 1.6f + k->lift, 1.8f, (RGB565(0xFFD040)));
            }
            else
            {
                blob(fb, cam, k->x - fx * len + rx * 1.0f * side, k->y - fy * len + ry * 1.0f * side, 1.6f + k->lift, 1.8f, (RGB565(0xFF6A00)));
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
                blob(fb, cam, k->x + cosf(a) * 3.5f, k->y + sinf(a) * 3.5f, 7.0f + k->lift + 0.6f * sinf(a * 2.0f), 1.3f, (RGB565(0xFFFFFF)));
            }
            else
            {
                blob(fb, cam, k->x + cosf(a) * 3.5f, k->y + sinf(a) * 3.5f, 7.0f + k->lift + 0.6f * sinf(a * 2.0f), 1.3f, (RGB565(0xFFD84A)));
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
                     (float)(h >> 6 & 1) + k->lift, 1.4f + 0.8f * (float)(k->charge), c);
            }
        }
    }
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
            else if ( !ghost && ((unsigned)vg < KART_SH) && (0.0f <= v_ground) && (SPR_SHADOW == spr[vg * KART_SW + u]) )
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
    billboard(fb, cam, x, y, 0.0f, ITEM_SPRITES[DECOR[th][kind].what], (float)DECOR[th][kind].wide, s_decor);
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
