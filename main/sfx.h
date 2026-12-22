/* SPDX-License-Identifier: GPL-3.0-or-later */
/**
 * @file sfx.h
 * @brief The race's sound, synthesised: an engine that follows the kart, a
 *        handful of chiptune voices for the effects and jingles, and a little
 *        loop for the golden seed. Pure C (no SDK), so the host tests it.
 *
 * Two sides that never wait for each other. The game (one producer) posts
 * effects into a lock-free ring and writes the engine's state; the sound task
 * (one consumer) renders 48 kHz mono samples. Posting never blocks: a full
 * ring drops the effect.
 *
 * The speaker radiates nothing under ~400 Hz, so every sound here lives above
 * it - the engine's fundamental is low, but what is heard is its harmonics.
 */
#ifndef SFX_H_
#define SFX_H_
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define SFX_RATE_HZ 48000u
#define SFX_VOICES  5        /**< effects that can sound at once */
#define SFX_QUEUE   32       /**< posted effects waiting for the renderer (a power of two) */

typedef enum {
    SFX_NONE = 0,
    /* the race */
    SFX_COUNT,         /* a countdown number */
    SFX_GO,
    SFX_ROCKET,        /* a perfect start */
    SFX_STALL,         /* the engine flooded */
    SFX_LAP,
    SFX_FINAL_LAP,
    SFX_WIN,           /* finished first */
    SFX_PODIUM,        /* second or third */
    SFX_FINISHED,      /* the rest */
    SFX_TROPHY,        /* the Grand Prix's end */
    SFX_PASS,          /* gained a place */
    SFX_BUMP,          /* karts touched */
    SFX_WALL,
    SFX_HOP,
    /* the drift */
    SFX_BLUE,          /* sparks turn blue */
    SFX_ORANGE,        /* ...and orange */
    SFX_MINITURBO,     /* let go of a charged drift */
    SFX_PAD,           /* a boost pad */
    /* items */
    SFX_ROULETTE,      /* a box taken: the roulette spins */
    SFX_GOT,           /* the roulette stops */
    SFX_SEED,          /* a seed (a coin) */
    SFX_TURBO_ITEM,    /* the sunflower's turbo */
    SFX_PEEL_DROP,
    SFX_ACORN_THROW,
    SFX_ACORN_HIT,     /* the player's shot hit someone */
    SFX_SPIN,          /* the player was hit and spins out */
    SFX_STAR,          /* the golden seed starts */
    /* the menus */
    SFX_MENU_MOVE,
    SFX_MENU_SELECT,
    SFX_MENU_BACK,
    SFX_COUNT_IDS
} sfx_id_t;

/** @brief What the engine is doing: the game writes it every frame. */
typedef struct {
    bool    on;         /**< a race on the glass; false silences the engine and the loop */
    float   speed;      /**< |speed| / top speed: 0 .. ~1.3 */
    bool    boost;      /**< a turbo is burning */
    bool    star;       /**< the golden seed: its loop plays */
    int8_t  charge;     /**< 0 none, 1 blue, 2 orange; drifting when drift is set */
    bool    drift;
    bool    rough;      /**< grass or sand under the wheels */
    bool    air;        /**< hopping */
} sfx_engine_t;

typedef struct {
    uint8_t  wave;      /**< sfx_wave_t */
    uint16_t f0, f1;    /**< Hz at the start and the end (an exponential sweep); 0 = a rest */
    uint16_t ms;
    uint8_t  v0, v1;    /**< loudness 0..100 at the start and the end */
} sfx_step_t;

typedef struct {
    const sfx_step_t *steps;
    uint8_t  n, i;
    uint8_t  id;        /**< sfx_id_t, so a later effect can cut this one */
    uint8_t  prio;
    uint32_t pos, len;  /**< samples into the step, and its length */
    uint32_t phase, inc;
    int32_t  amp;       /**< Q15 loudness reached at the end of the last chunk */
    int16_t  nval;      /**< the noise's held value */
    uint32_t age;
} sfx_voice_t;

typedef struct {
    /* the producer's side */
    uint8_t           q[SFX_QUEUE];
    volatile uint32_t head;      /**< written by the game only */
    volatile uint32_t tail;      /**< written by the renderer only */
    volatile uint32_t dropped;
    sfx_engine_t      eng_in;    /**< written by the game; a torn read is harmless */

    /* the renderer's side */
    sfx_voice_t v[SFX_VOICES];
    uint32_t    age;
    uint32_t    lfsr;
    /* the engine */
    float       eng_hz;          /**< glides toward the target */
    float       eng_amp;         /**< Q15, glides */
    uint32_t    eng_ph1, eng_ph2, eng_ph_am, eng_ph_n;
    int16_t     eng_n;
    int32_t     eng_lp;          /**< one-pole low-pass state */
    int32_t     eng_cur;         /**< Q15 loudness at the end of the last chunk */
    float       scr_amp;         /**< the drift's screech, glides */
    int32_t     scr_cur;
    /* the golden seed's loop */
    bool        music;
    uint32_t    mus_pos;         /**< samples into the loop */
    uint32_t    mus_ph1, mus_ph2;
    int32_t     mus_cur;
} sfx_t;

/**
 * @brief sfx init.
 * @param s The s.
 * @param seed The seed.
 */
void sfx_init(sfx_t *s, uint32_t seed);

/**
 * @brief Post an effect. Never blocks; false when the ring is full (it is dropped).
 * @param s The s.
 * @param id The id.
 * @return The result.
 */
bool sfx_post(sfx_t *s, sfx_id_t id);

/**
 * @brief The engine's state, from the game.
 * @param s The s.
 * @param e The e.
 */
void sfx_engine(sfx_t *s, const sfx_engine_t *e);

/**
 * @brief Render @p n samples (48 kHz mono). The renderer's only call.
 * @param s The s.
 * @param out The out.
 * @param n The n.
 */
void sfx_render(sfx_t *s, int16_t *out, size_t n);

/**
 * @brief Anything to hear, or about to be: an effect, the engine, the loop or a posted effect.
 * @param s The s.
 * @return The result.
 */
bool sfx_busy(const sfx_t *s);

/**
 * @brief The engine's fundamental for a speed: monotonic, ~70 Hz idle, a turbo lifts it.
 * @param speed The speed.
 * @param boost The boost.
 * @return The result.
 */
float sfx_engine_hz(float speed, bool boost);

/**
 * @brief How long an effect lasts, in ms (the longer of its two voices). 0 for an unknown id.
 * @param id The id.
 * @return The result.
 */
uint32_t sfx_length_ms(sfx_id_t id);

#ifdef __cplusplus
}
#endif

#endif /* SFX_H_ */
