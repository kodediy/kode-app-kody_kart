/* SPDX-License-Identifier: GPL-3.0-or-later */
/**
 * @file palette.c
 * @brief The ground's colours: a sunny circuit, the brand's red and yellow on it.
 */
#include "palette.h"

#include "worlds.h"

const uint32_t PAL_GROUND[TK_C_COUNT] = {
    [TK_C_ASPHALT]  = 0x8A8A92,
    [TK_C_ASPHALT2] = 0x7E7E86,
    [TK_C_LINE]     = 0xF2F2F2,
    [TK_C_CURB_R]   = PAL_RED,
    [TK_C_CURB_W]   = 0xF2F2F2,
    [TK_C_GRASS]    = 0x58B040,
    [TK_C_GRASS2]   = 0x4CA238,
    [TK_C_SAND]     = 0xEAD08A,
    [TK_C_SAND2]    = 0xD6B66A,
    [TK_C_WALL_R]   = PAL_RED,
    [TK_C_WALL_W]   = PAL_WHITE,
    [TK_C_FOREST]   = 0x2F7D33,
    [TK_C_FOREST2]  = 0x24692A,
    [TK_C_CHECK_B]  = PAL_INK,
    [TK_C_CHECK_W]  = PAL_WHITE,
    [TK_C_BOOST]    = PAL_YELLOW,
    [TK_C_BOOST2]   = 0xFF6A00,
    [TK_C_GRID]     = PAL_WHITE,
    [TK_C_WATER]    = 0x2E86C8,
    [TK_C_WATER2]   = 0x8CC8F0,
    [TK_C_SHORE]    = 0x2F7D33,   /* the park's forest */
    [TK_C_ICE]      = 0xBFE6F6,
    [TK_C_ICE2]     = 0xE8F8FF,
    [TK_C_PLATE1]   = 0xFF6A00,
    [TK_C_PLATE2]   = 0xFFA000,
    [TK_C_PLATE3]   = 0xFFD84A,
    [TK_C_PLATE4]   = 0xFFF6C0,
    [TK_C_PLATE_RIM] = PAL_INK,
    [TK_C_RAMP]     = 0x3A3A44,   /* in its own shade: rd_ramp() stands on it */
    [TK_C_PAINT]    = PAL_WHITE,
};

uint32_t pal_ground(int theme, int c)
{
    if ( world_is(theme) && (0u != world_colour(theme, c)) )
    {
        return world_colour(theme, c);
    }
    if ( TK_THEME_BEACH == theme )
    {
        switch ( c )
        {
        case TK_C_GRASS:   return 0xF4E4B8;   /* pale beach sand on the verge */
        case TK_C_GRASS2:  return 0xECD8A4;
        case TK_C_FOREST:  return 0x2E9AD2;   /* the sea beyond the walls */
        case TK_C_FOREST2: return 0x7CC8EC;
        case TK_C_CURB_R:  return PAL_KODY_BLUE;
        case TK_C_SHORE:   return 0xE6CF92;   /* dry sand behind the wall */
        default: break;
        }
    }
    if ( TK_THEME_SNOW == theme )
    {
        switch ( c )
        {
        case TK_C_GRASS:   return 0xF4F8FC;   /* snow on the verge */
        case TK_C_GRASS2:  return 0xE4ECF4;
        case TK_C_SAND:    return 0xDCE6F0;   /* deep snow */
        case TK_C_SAND2:   return 0xC8D6E4;
        case TK_C_FOREST:  return 0xE8F0F6;   /* snowfields */
        case TK_C_FOREST2: return 0xD2DEEA;
        case TK_C_SHORE:   return 0xF0F5FA;
        case TK_C_WATER:   return 0xA8D4EC;   /* the lake, frozen */
        case TK_C_WATER2:  return 0xE0F2FC;
        case TK_C_ASPHALT: return 0x7C8088;   /* a colder, darker road */
        case TK_C_ASPHALT2:return 0x70747C;
        default: break;
        }
    }
    if ( TK_THEME_WOODS == theme )
    {
        switch ( c )
        {
        case TK_C_GRASS:   return 0x93A83C;   /* autumn grass, going gold */
        case TK_C_GRASS2:  return 0x84982F;
        case TK_C_SAND:    return 0xD0782E;   /* a drift of fallen leaves */
        case TK_C_SAND2:   return 0xA8501E;
        case TK_C_FOREST:  return 0x4E4A22;   /* the wood's dark floor... */
        case TK_C_FOREST2: return 0xE08A2A;   /* ...strewn with orange leaves */
        case TK_C_SHORE:   return 0x5E3E1E;   /* bare earth behind the wall */
        case TK_C_CURB_R:  return 0xE07800;
        case TK_C_WATER:   return 0x3A7E9C;
        case TK_C_WATER2:  return 0x9CC8DA;
        default: break;
        }
    }
    if ( TK_THEME_CANYON == theme )
    {
        switch ( c )
        {
        case TK_C_GRASS:   return 0xE4BC80;   /* hard-baked dust on the verge */
        case TK_C_GRASS2:  return 0xDAB074;
        case TK_C_SAND:    return 0xC8643A;   /* red sand */
        case TK_C_SAND2:   return 0xA94E2C;
        case TK_C_FOREST:  return 0xC8683E;   /* terracotta rock */
        case TK_C_FOREST2: return 0xA84E2E;
        case TK_C_SHORE:   return 0xD88A58;
        case TK_C_ASPHALT: return 0x8E8682;   /* a dusty road */
        case TK_C_ASPHALT2:return 0x827A76;
        case TK_C_WATER:   return 0x2C9CB0;   /* an oasis */
        case TK_C_WATER2:  return 0x86D4DE;
        default: break;
        }
    }
    if ( TK_THEME_NIGHT == theme )
    {
        switch ( c )
        {
        case TK_C_ASPHALT: return 0x404254;   /* the road under the lamps */
        case TK_C_ASPHALT2:return 0x383A4A;
        case TK_C_LINE:    return 0xE8ECFF;
        case TK_C_CURB_R:  return 0x18C8F0;   /* neon curbs */
        case TK_C_CURB_W:  return 0xE8ECFF;
        case TK_C_GRASS:   return 0x22543A;
        case TK_C_GRASS2:  return 0x1C4A32;
        case TK_C_SAND:    return 0x6C6488;   /* moonlit sand */
        case TK_C_SAND2:   return 0x5A5476;
        case TK_C_WALL_R:  return 0xC040E8;   /* the wall glows */
        case TK_C_FOREST:  return 0x10281C;
        case TK_C_FOREST2: return 0x183424;
        case TK_C_SHORE:   return 0x122E20;
        case TK_C_WATER:   return 0x1A3A6C;
        case TK_C_WATER2:  return 0x6A96D8;   /* the comet on the water */
        default: break;
        }
    }
    if ( TK_THEME_FIELDS == theme )
    {
        switch ( c )
        {
        case TK_C_GRASS:   return 0x6CC03C;   /* bright spring grass */
        case TK_C_GRASS2:  return 0x5EB032;
        case TK_C_FOREST:  return 0xF2C11C;   /* sunflowers, seen from above */
        case TK_C_FOREST2: return 0x5C8C2A;
        case TK_C_SHORE:   return 0x86603A;   /* the farm track behind the wall */
        case TK_C_CURB_R:  return PAL_YELLOW;
        default: break;
        }
    }
    return PAL_GROUND[c];
}
