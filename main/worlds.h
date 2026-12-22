/* SPDX-License-Identifier: GPL-3.0-or-later */
/**
 * @file worlds.h
 * @brief The 1.4.0's worlds: the ground and the sky of each, worked out, not stored.
 *
 * Pure C. A world is a theme from TK_THEME_KODE on. The ground beyond the walls is one WORLD_TILE square that
 * repeats, painted once a circuit; along the road, the marks of the world go by the distance round the lap. What
 * moves (the pulses on the copper, the traffic, the lava, the light on the sea floor) is palette: rd_weather() runs
 * the TK_C_FLOW* and TK_C_GLOW* tones.
 */
#ifndef WORLDS_H_
#define WORLDS_H_
#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "track.h"

#ifdef __cplusplus
extern "C" {
#endif

#define WORLD_TILE 128   /**< the ground's pattern repeats every so many texels */

/**
 * @brief Whether @p theme is one of these worlds.
 * @param theme The theme.
 * @return The result.
 */
static inline bool world_is(int theme)
{
    return (TK_THEME_KODE <= theme) && (TK_THEMES > theme);
}

/**
 * @brief Paint a world's ground pattern.
 * @param theme The theme.
 * @param tile WORLD_TILE x WORLD_TILE ground colour indices.
 */
void world_tile(int theme, uint8_t *tile);

/**
 * @brief The world's own mark on the road.
 * @param d The circuit.
 * @param s Texels round the lap.
 * @param o Texels across from the middle.
 * @return Its colour, or TK_C_COUNT where there is none.
 */
uint8_t world_road(const tk_def_t *d, int s, int o);

/**
 * @brief The world's own mark on the verge.
 * @param d The circuit.
 * @param s Texels round the lap.
 * @param o Texels across from the middle.
 * @return Its colour, or TK_C_COUNT where there is none.
 */
uint8_t world_verge(const tk_def_t *d, int s, int o);

/**
 * @brief A ground colour in a world.
 * @param theme The theme.
 * @param c The TK_C_* index.
 * @return RGB888.
 */
uint32_t world_colour(int theme, int c);

/**
 * @brief What far ground fades into.
 * @param theme The theme.
 * @return RGB888.
 */
uint32_t world_haze(int theme);

/**
 * @brief A pixel of a world's sky.
 * @param theme The theme.
 * @param p The column on the panorama, 0 .. @p round - 1.
 * @param up Rows over the horizon.
 * @param round The panorama's pixels round.
 * @param high The sky's rows.
 * @return RGB888.
 */
uint32_t world_sky(int theme, int p, int up, int round, int high);

#ifdef __cplusplus
}
#endif

#endif /* WORLDS_H_ */
