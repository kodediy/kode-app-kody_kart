/* SPDX-License-Identifier: GPL-3.0-or-later */
/**
 * @file render.h
 * @brief The picture: a logical RD_W x RD_H RGB565 frame.
 *
 * Pure C: no SDK. The race fills the glass (the sky above RD_HORIZON, the
 * Mode 7 ground below it); the HUD and the minimap are drawn over it. The
 * adapter doubles every pixel onto the glass.
 */
#ifndef RENDER_H_
#define RENDER_H_
#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "track.h"

#ifdef __cplusplus
extern "C" {
#endif

#define RD_W       205
#define RD_H       251
#define RD_VIEW_H  RD_H    /**< rows of race: all of them */
#define RD_HORIZON 78      /**< the first ground row: a third down the portrait glass */

/** @brief Where the eye is: on the ground at (x, y), looking along angle, raised height. */
typedef struct {
    float x, y;
    float angle;    /**< radians; 0 looks along +x, pi/2 along +y (the world is y-down) */
    float height;   /**< texels above the ground */
    float focal;    /**< logical pixels: the field of view is 2 atan(RD_W / 2 / focal) */
} rd_camera_t;

/** @brief Build the RGB565 tables (ground x fog). Call once. */
void rd_init(void);

/**
 * @brief Repaint the ground tables for a circuit's theme (tk_theme_t).
 * @param theme The theme.
 */
void rd_theme(int theme);

/**
 * @brief The theme's weather over the finished frame: falling snow on the
 * snow circuits, falling leaves in the woods; nothing elsewhere. Also steps the water's shimmer
 * (a palette swap, no cost per pixel). Call once a frame.
 * @param fb The fb.
 * @param cam The cam.
 * @param now_ms The now ms.
 */
void rd_weather(uint16_t *fb, const rd_camera_t *cam, uint32_t now_ms);

/**
 * @brief The sky over the ground, rows 0 .. RD_HORIZON - 1: hills turn with the eye, clouds drift.
 * @param fb The fb.
 * @param cam The cam.
 * @param now_ms The now ms.
 */
void rd_sky(uint16_t *fb, const rd_camera_t *cam, uint32_t now_ms);

/**
 * @brief Keep the panorama (hills, sun, stars, comet: all but the drifting clouds) drawn in
 * @p buf, RD_PANO_PX * RD_HORIZON pixels, rebuilt at every rd_theme(): rd_sky() then copies
 * columns instead of working each pixel out. NULL works each pixel out every frame.
 * @param buf The buf.
 */
void rd_sky_cache(uint16_t *buf);
#define RD_PANO_PX 720   /**< the sky's panorama, pixels round */

/**
 * @brief The Mode 7 ground, rows RD_HORIZON .. RD_VIEW_H - 1.
 * @param fb The fb.
 * @param t The t.
 * @param cam The cam.
 */
void rd_ground(uint16_t *fb, const track_t *t, const rd_camera_t *cam);

/** @brief A character: the kart's three tones and the driver's fur's three, RGB888 light/base/dark. */
typedef struct {
    const char *name;
    uint32_t    body[3];
    uint32_t    fur[3];
} rd_character_t;

#define RD_CHARACTERS 6
extern const rd_character_t RD_CAST[RD_CHARACTERS];   /**< 0 is Kody */

/** @brief How many sprite pixels a texel of the world is, unscaled: the kart model is ~8 texels long. */
#define RD_SPRITE_PER_TEXEL 3.0f

/**
 * @brief A kart at world (x, y) whose nose points along @p angle, lifted
 * @p lift texels (a hop), seen by @p cam. @p who indexes RD_CAST.
 * @param fb The fb.
 * @param cam The cam.
 * @param x The x.
 * @param y The y.
 * @param angle The angle.
 * @param lift The lift.
 * @param who The who.
 */
void rd_kart(uint16_t *fb, const rd_camera_t *cam, float x, float y, float angle, float lift, int who);

/** @brief What is happening to a kart, for its effects. */
typedef struct {
    float   x, y, angle, lift;
    int8_t  drift;       /**< 0, -1, +1 */
    uint8_t charge;      /**< kart_charge_level(): 0, 1 blue, 2 orange */
    bool    boost;       /**< a turbo is on: flames */
    bool    rough;       /**< on grass or sand at speed: dust */
    bool    star;        /**< invincible: the kart flashes gold */
    bool    dizzy;       /**< spun out: stars circle over the driver */
    float   ground;      /**< texels: how high the ground (a ramp) under it is; lift counts from there */
    float   trick;       /**< 0 none; else how far through a pirouette, to 1 */
    float   slip;        /**< 0..1: in another kart's slipstream, how near its push: lines of air */
} rd_kart_fx_t;

/**
 * @brief Ramp @p f of the circuit, standing on its footprint.
 * @param fb The fb.
 * @param cam The cam.
 * @param t The t.
 * @param f The f.
 */
void rd_ramp(uint16_t *fb, const rd_camera_t *cam, const track_t *t, const tk_feature_t *f);

/**
 * @brief A ghost kart: pale, every other pixel, so the track shows through.
 * @param fb The fb.
 * @param cam The cam.
 * @param x The x.
 * @param y The y.
 * @param z How high it is.
 * @param angle The angle.
 */
void rd_kart_ghost(uint16_t *fb, const rd_camera_t *cam, float x, float y, float z, float angle);

/**
 * @brief The kart with its effects: sparks, flames, dust; a star flashes it gold.
 * @param fb The fb.
 * @param cam The cam.
 * @param k The k.
 * @param who The who.
 * @param now_ms The now ms.
 */
void rd_kart_fx(uint16_t *fb, const rd_camera_t *cam, const rd_kart_fx_t *k, int who, uint32_t now_ms);

/**
 * @brief One hoop of a TK_F_ARCH over the road, in the circuit's world: the cable's light, a neon gantry, a stone
 *        arch, a whale's ribs. Nothing outside the worlds.
 * @param fb The fb.
 * @param cam The cam.
 * @param t The t.
 * @param s Texels round the lap.
 * @param n Which of the row it is: the light runs along them.
 * @param now_ms The now ms.
 */
void rd_arch(uint16_t *fb, const rd_camera_t *cam, const track_t *t, int s, int n, uint32_t now_ms);

/** @brief What a billboard shows (the item sprites). */
typedef enum {
    RD_BOX = 0, RD_SEED, RD_GOLDEN, RD_PEEL, RD_ACORN, RD_TURBO,
    RD_TREE, RD_BUSH, RD_SIGN, RD_TYRES, RD_PALM, RD_UMBRELLA, RD_PINE, RD_SNOWMAN,
    RD_CACTUS, RD_ROCK, RD_LAMP, RD_SUNFLOWER,
    RD_CUP_ACORN, RD_CUP_SUNFLOWER, RD_CUP_COMET, RD_CUP_KODE,   /* the cups' badges, in copas.h's order */
    RD_CAPACITOR, RD_RESISTOR, RD_CHIP, RD_LED, RD_COIL, RD_BATTERY,             /* inside the Kode */
    RD_FLATS, RD_CAB, RD_NEONSIGN, RD_BOLLARD, RD_TOWER, RD_CART,                /* the city at night */
    RD_BURNT, RD_HOTROCK, RD_WARNING, RD_SHARD, RD_FOUNTAIN, RD_IDOL,            /* the volcano */
    RD_KELP, RD_CORAL, RD_SEASIGN, RD_SHELL, RD_WRECK, RD_JELLY,                 /* the bottom of the sea */
    RD_ITEM_SPRITES
} rd_item_sprite_t;

/**
 * @brief An item sprite standing on the ground at (x, y), @p wide texels
 * across, lifted @p lift texels.
 * @param fb The fb.
 * @param cam The cam.
 * @param x The x.
 * @param y The y.
 * @param lift The lift.
 * @param what The what.
 * @param wide The wide.
 */
void rd_billboard(uint16_t *fb, const rd_camera_t *cam, float x, float y, float lift, rd_item_sprite_t what, float wide);

/**
 * @brief Something standing by the track (tk_decor_kind_t), as the circuit's
 * theme dresses it: a tree is a palm on the beach, a cactus in the
 * canyon; the woods' leaves are turned, the night's dark but the lamps.
 * @param fb The fb.
 * @param cam The cam.
 * @param x The x.
 * @param y The y.
 * @param kind The kind.
 */
void rd_decor(uint16_t *fb, const rd_camera_t *cam, float x, float y, int kind);

/**
 * @brief What drifts across the road (TK_F_CROSS): a jellyfish low over it, and the shadow that says where it is.
 * @param fb The fb.
 * @param cam The cam.
 * @param x The x.
 * @param y The y.
 * @param now_ms The time, for its bobbing.
 */
void rd_crosser(uint16_t *fb, const rd_camera_t *cam, float x, float y, uint32_t now_ms);

/**
 * @brief An item sprite flat on the screen, top-left at (x, y), each pixel @p scale x @p scale.
 * @param fb The fb.
 * @param x The x.
 * @param y The y.
 * @param what The what.
 * @param scale The scale.
 */
void rd_icon(uint16_t *fb, int x, int y, rd_item_sprite_t what, int scale);

/**
 * @brief The icon's size in sprite pixels.
 * @param what The what.
 * @param w The w.
 * @param h The h.
 */
void rd_icon_size(rd_item_sprite_t what, int *w, int *h);

/**
 * @brief Project a ground point to the screen.
 * @return false when it is behind the eye or too close; else its column,
 * ground row, and scale (1.0 = a texel is a logical pixel).
 * @param cam The cam.
 * @param wx The wx.
 * @param wy The wy.
 * @param sx The sx.
 * @param sy The sy.
 * @param scale The scale.
 */
int rd_project(const rd_camera_t *cam, float wx, float wy, float *sx, float *sy, float *scale);

#ifdef __cplusplus
}
#endif

#endif /* RENDER_H_ */
