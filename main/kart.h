/* SPDX-License-Identifier: GPL-3.0-or-later */
/**
 * @file kart.h
 * @brief One kart's physics: throttle, steering, the drift and its turbo,
 *        surfaces and walls.
 *
 * Pure C: no SDK. A kart steps by a time in seconds with an input (a person's
 * buttons or a rival's brain, the same struct) over a built track. Speeds are
 * texels a second; angles radians in a y-down world (0 = +x, pi/2 = +y).
 *
 * The input is the throttle (held: TOP, the Dot's "A"), steering, the brake
 * (which reverses once stopped) and the hop button. Off the throttle the
 * kart coasts down. The hop held while steering is a drift: the kart slides round a tighter or
 * wider arc as you steer into or out of it, and charges a mini-turbo (blue at
 * KART_DRIFT_BLUE seconds, orange at KART_DRIFT_ORANGE) that fires when the
 * button is let go.
 *
 * A ramp lifts the kart: the faster it takes it, the higher and the further it
 * flies. In the air the ground (grass, sand, pads, what lies on the road) does
 * not touch it and the wheel barely turns it. The hop button pressed right at
 * the edge is a pirouette, and a pirouette lands on a short turbo; pressed at
 * another time, or drummed on, it does nothing.
 */
#ifndef KART_H_
#define KART_H_
#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "track.h"

#ifdef __cplusplus
extern "C" {
#endif

#define KART_DRIFT_BLUE   0.7f
#define KART_DRIFT_ORANGE 1.5f
#define KART_SEEDS_MAX    10
#define KART_RADIUS       4.0f    /**< texels: walls and other karts */
#define KART_CLEAR        4.0f    /**< texels up from which a kart passes over what is on the ground */
#define KART_TRICK_TIME   0.62f   /**< seconds a pirouette lasts */
#define KART_SLIP_TIME    1.5f    /**< seconds behind another kart that earn the push */

/** @brief What drives a kart this step. */
typedef struct {
    float steer;    /**< -1 full left .. +1 full right */
    bool  gas;      /**< the throttle */
    bool  brake;
    bool  hop;      /**< held: a hop, then a drift while steering */
    bool  use;      /**< use the item (an edge: set for one step) */
} kart_input_t;

/** @brief How a kart drives: a person by the cc, a rival by its skill. */
typedef struct {
    float top;      /**< top speed on asphalt */
    float accel;    /**< texels/s^2 below the top */
    float turn;     /**< rad/s at full steer and speed */
} kart_stats_t;

/** @brief Something that happened this step, for sound, buzz and the LED. */
enum {
    KART_EV_WALL      = 1u << 0,   /* ran into a wall: once a contact, not while it rubs */
    KART_EV_DRIFT     = 1u << 1,   /* a drift began */
    KART_EV_BLUE      = 1u << 2,   /* the charge reached blue */
    KART_EV_ORANGE    = 1u << 3,   /* ...and orange */
    KART_EV_MINITURBO = 1u << 4,   /* a charged drift was let go */
    KART_EV_PAD       = 1u << 5,   /* drove over a boost pad */
    KART_EV_HOP       = 1u << 6,
    KART_EV_JUMP      = 1u << 7,   /* left the ground off a ramp */
    KART_EV_TRICK     = 1u << 8,   /* the pirouette began */
    KART_EV_LAND      = 1u << 9,   /* back on the ground (with a pirouette: and its turbo) */
    KART_EV_SLIP      = 1u << 10,  /* the slipstream's push (race.c gives it) */
};

typedef struct {
    float   x, y;
    float   angle;      /**< where the nose points */
    float   speed;      /**< along the nose; negative reversing */
    float   vx, vy;     /**< where it actually goes: lags the nose in a slide */
    float   steer;      /**< smoothed input */
    int8_t  drift;      /**< 0, or -1 / +1: drifting left / right */
    float   charge;     /**< seconds into the drift */
    float   boost;      /**< seconds of turbo left */
    float   boost_k;    /**< how strong it is (a mini-turbo less than a pad) */
    float   hop;        /**< seconds of hop left (the sprite's jump) */
    float   spin;       /**< seconds of spin-out left: no control */
    float   star;       /**< seconds of invincibility left */
    uint8_t seeds;      /**< 0..KART_SEEDS_MAX: +2% top speed each */
    uint8_t surface;    /**< tk_surface_t under the kart */
    bool    hop_held;   /**< last step's hop, for the edge */
    uint8_t wall;       /**< steps left of a contact with a wall; 0 = clear of them */
    /* The jump. On a ramp z is the ramp's height; air says the wheels are off it. */
    float   z;          /**< texels above the flat ground */
    float   vz;         /**< texels/s up */
    float   air_t;      /**< seconds since the wheels left the ground */
    float   tap;        /**< seconds since the hop button's last press (stops counting at KART_TAP_MAX) */
    bool    air;        /**< flying */
    bool    tap_ok;     /**< that press came alone: not one of a drumming */
    uint8_t trick;      /**< 1: a pirouette in this jump */
    float   slip;       /**< seconds in another kart's slipstream (race.c) */
} kart_t;

/**
 * @brief A kart at rest at (x, y) facing @p angle.
 * @param k The k.
 * @param x The x.
 * @param y The y.
 * @param angle The angle.
 */
void kart_place(kart_t *k, float x, float y, float angle);

/**
 * @brief Advance @p k by @p dt seconds. @return KART_EV_* bits.
 * @param k The k.
 * @param st The st.
 * @param in The in.
 * @param t The t.
 * @param dt The dt.
 */
uint32_t kart_step(kart_t *k, const kart_stats_t *st, const kart_input_t *in, const track_t *t, float dt);

/**
 * @brief Whether a kart at (x, y) is clear of the walls all round.
 * @param t The t.
 * @param x The x.
 * @param y The y.
 * @return true when nothing solid is within KART_RADIUS.
 */
bool kart_fits(const track_t *t, float x, float y);

/**
 * @brief Spin out (a peel, an acorn): no control for a moment, a seed or two lost.
 * @param k The k.
 */
void kart_hit(kart_t *k);

/**
 * @brief How far into its pirouette a kart is: 0 none or just begun, 1 done.
 * @param k The k.
 * @return 0 .. 1.
 */
float kart_trick(const kart_t *k);

/**
 * @brief Start a turbo of @p seconds at strength @p k (1 = a pad).
 * @param k The k.
 * @param seconds The seconds.
 * @param strength The strength.
 */
void kart_boost(kart_t *k, float seconds, float strength);

/**
 * @brief The drift's colour now: 0 none, 1 blue, 2 orange.
 * @param k The k.
 * @return The result.
 */
int kart_charge_level(const kart_t *k);

#ifdef __cplusplus
}
#endif

#endif /* KART_H_ */
