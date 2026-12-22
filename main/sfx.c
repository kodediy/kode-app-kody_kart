/* SPDX-License-Identifier: GPL-3.0-or-later */
/**
 * @file sfx.c
 * @brief The synth behind sfx.h: phase accumulators, a noise LFSR, linear
 *        ramps per 32-sample chunk. Cheap on purpose - a few voices at 48 kHz
 *        is a few percent of one core.
 */
#include "sfx.h"

#include <math.h>
#include <string.h>

#define CHUNK     32u                      /* parameters move once per chunk */
#define EDGE      72u                      /* samples of fade at a step's edges: no clicks */
#define VOL_Q15   12000                    /* an effect at loudness 100 */
#define MS(n)     ((uint32_t)(n) * (SFX_RATE_HZ / 1000u))

typedef enum { W_SQ = 0, W_P25, W_P12, W_TRI, W_SAW, W_NOISE } sfx_wave_t;

/* ---- the effects --------------------------------------------------------------
 * Each is a list of steps played one after another on one voice. A few start a
 * companion on a second voice, for a harmony or a whoosh under a jingle. */

#define S(w, a, b, ms, v0, v1) { (w), (a), (b), (ms), (v0), (v1) }
#define REST(ms) { W_SQ, 0, 0, (ms), 0, 0 }

static const sfx_step_t K_COUNT[] = { S(W_SQ, 880, 880, 160, 70, 35) };
static const sfx_step_t K_GO[] = { S(W_SQ, 1760, 1760, 480, 80, 25) };
static const sfx_step_t K_GO2[] = { S(W_P25, 880, 880, 480, 45, 10) };
static const sfx_step_t K_ROCKET[] = { S(W_SQ, 1047, 1047, 70, 60, 50), S(W_SQ, 1319, 1319, 70, 60, 50),
                                       S(W_SQ, 1568, 1568, 70, 60, 50), S(W_SQ, 2093, 2093, 260, 70, 0) };
static const sfx_step_t K_ROCKET2[] = { S(W_NOISE, 600, 7000, 520, 85, 5) };
static const sfx_step_t K_STALL[] = { S(W_NOISE, 2200, 1500, 70, 70, 0), REST(70), S(W_NOISE, 1800, 1200, 70, 60, 0),
                                      REST(90), S(W_NOISE, 1400, 700, 160, 55, 0) };
static const sfx_step_t K_STALL2[] = { S(W_P25, 620, 430, 110, 45, 0), REST(70), S(W_P25, 560, 420, 110, 40, 0),
                                       REST(90), S(W_P25, 500, 410, 180, 35, 0) };
static const sfx_step_t K_LAP[] = { S(W_SQ, 1047, 1047, 90, 60, 45), S(W_SQ, 1319, 1319, 90, 60, 45),
                                    S(W_SQ, 1568, 1568, 200, 60, 0) };
static const sfx_step_t K_FINAL[] = { S(W_SQ, 784, 784, 120, 70, 50), S(W_SQ, 784, 784, 120, 70, 50),
                                      S(W_SQ, 784, 784, 120, 70, 50), S(W_SQ, 1047, 1047, 360, 75, 30), REST(60),
                                      S(W_SQ, 988, 988, 120, 65, 45), S(W_SQ, 1047, 1047, 420, 75, 0) };
static const sfx_step_t K_FINAL2[] = { S(W_TRI, 659, 659, 120, 60, 40), S(W_TRI, 659, 659, 120, 60, 40),
                                       S(W_TRI, 659, 659, 120, 60, 40), S(W_TRI, 880, 880, 360, 60, 25), REST(60),
                                       S(W_TRI, 784, 784, 120, 55, 40), S(W_TRI, 880, 880, 420, 60, 0) };
static const sfx_step_t K_WIN[] = { S(W_SQ, 1047, 1047, 120, 70, 55), S(W_SQ, 1319, 1319, 120, 70, 55),
                                    S(W_SQ, 1568, 1568, 120, 70, 55), S(W_SQ, 2093, 2093, 360, 75, 35), REST(60),
                                    S(W_SQ, 1568, 1568, 120, 65, 50), S(W_SQ, 2093, 2093, 560, 80, 0) };
static const sfx_step_t K_WIN2[] = { S(W_TRI, 659, 659, 120, 60, 45), S(W_TRI, 784, 784, 120, 60, 45),
                                     S(W_TRI, 1047, 1047, 120, 60, 45), S(W_TRI, 1319, 1319, 360, 60, 30), REST(60),
                                     S(W_TRI, 1047, 1047, 120, 55, 40), S(W_TRI, 1319, 1319, 560, 65, 0) };
static const sfx_step_t K_PODIUM[] = { S(W_SQ, 784, 784, 140, 65, 50), S(W_SQ, 988, 988, 140, 65, 50),
                                       S(W_SQ, 1175, 1175, 140, 65, 50), S(W_SQ, 1568, 1568, 460, 70, 0) };
static const sfx_step_t K_FINISHED[] = { S(W_TRI, 784, 784, 180, 65, 50), S(W_TRI, 698, 698, 180, 65, 50),
                                         S(W_TRI, 659, 659, 460, 65, 0) };
static const sfx_step_t K_TROPHY[] = { S(W_SQ, 1047, 1047, 150, 70, 55), S(W_SQ, 1047, 1047, 150, 70, 55),
                                       S(W_SQ, 1047, 1047, 150, 70, 55), S(W_SQ, 1319, 1319, 450, 75, 40),
                                       S(W_SQ, 1175, 1175, 150, 65, 50), S(W_SQ, 1319, 1319, 150, 65, 50),
                                       S(W_SQ, 1568, 1568, 700, 80, 0) };
static const sfx_step_t K_TROPHY2[] = { S(W_TRI, 659, 659, 150, 55, 45), S(W_TRI, 659, 659, 150, 55, 45),
                                        S(W_TRI, 659, 659, 150, 55, 45), S(W_TRI, 784, 784, 450, 60, 30),
                                        S(W_TRI, 880, 880, 150, 55, 40), S(W_TRI, 988, 988, 150, 55, 40),
                                        S(W_TRI, 1047, 1047, 700, 65, 0) };
static const sfx_step_t K_PASS[] = { S(W_SQ, 1568, 1568, 50, 40, 35), S(W_SQ, 2093, 2093, 90, 40, 0) };
static const sfx_step_t K_BUMP[] = { S(W_TRI, 950, 600, 60, 70, 0) };
static const sfx_step_t K_BUMP2[] = { S(W_NOISE, 2600, 1200, 50, 50, 0) };
static const sfx_step_t K_WALL[] = { S(W_SQ, 720, 420, 90, 70, 0) };
static const sfx_step_t K_WALL2[] = { S(W_NOISE, 3200, 700, 110, 85, 0) };
static const sfx_step_t K_HOP[] = { S(W_SQ, 700, 1500, 90, 35, 0) };
static const sfx_step_t K_BLUE[] = { S(W_NOISE, 5000, 9000, 25, 35, 0), S(W_SQ, 2637, 2637, 90, 45, 0) };
static const sfx_step_t K_ORANGE[] = { S(W_NOISE, 4000, 8000, 25, 40, 0), S(W_SQ, 3136, 3136, 50, 45, 30),
                                       S(W_SQ, 3520, 3520, 90, 45, 0) };
static const sfx_step_t K_MINITURBO[] = { S(W_NOISE, 900, 6000, 260, 75, 5) };
static const sfx_step_t K_MINITURBO2[] = { S(W_SAW, 600, 1400, 220, 45, 0) };
static const sfx_step_t K_PAD[] = { S(W_NOISE, 700, 7000, 380, 80, 5) };
static const sfx_step_t K_PAD2[] = { S(W_SAW, 700, 1900, 320, 45, 0) };
static const sfx_step_t K_ROULETTE[] = { S(W_SQ, 1568, 1568, 80, 45, 10), S(W_SQ, 2093, 2093, 80, 45, 10),
                                         S(W_SQ, 1760, 1760, 80, 45, 10), S(W_SQ, 2349, 2349, 80, 45, 10),
                                         S(W_SQ, 1568, 1568, 80, 45, 10), S(W_SQ, 2093, 2093, 80, 45, 10),
                                         S(W_SQ, 1760, 1760, 80, 45, 10), S(W_SQ, 2349, 2349, 80, 45, 10),
                                         S(W_SQ, 1568, 1568, 80, 45, 10), S(W_SQ, 2093, 2093, 80, 45, 10),
                                         S(W_SQ, 1760, 1760, 80, 45, 10), S(W_SQ, 2349, 2349, 80, 45, 10),
                                         S(W_SQ, 1568, 1568, 80, 45, 10) };
static const sfx_step_t K_GOT[] = { S(W_SQ, 2093, 2093, 70, 55, 45), S(W_SQ, 2637, 2637, 70, 55, 45),
                                    S(W_SQ, 3136, 3136, 180, 60, 0) };
static const sfx_step_t K_SEED[] = { S(W_SQ, 1976, 1976, 70, 55, 50), S(W_SQ, 2637, 2637, 380, 60, 0) };
static const sfx_step_t K_PEEL[] = { S(W_TRI, 1300, 520, 130, 70, 0), S(W_NOISE, 1800, 900, 60, 35, 0) };
static const sfx_step_t K_THROW[] = { S(W_SQ, 600, 1600, 100, 45, 0) };
static const sfx_step_t K_THROW2[] = { S(W_NOISE, 1500, 6500, 130, 55, 0) };
static const sfx_step_t K_STRUCK[] = { S(W_SQ, 1300, 480, 70, 80, 0), REST(40), S(W_SQ, 1568, 1568, 70, 45, 35),
                                       S(W_SQ, 2093, 2093, 140, 45, 0) };
static const sfx_step_t K_STRUCK2[] = { S(W_NOISE, 3000, 900, 90, 70, 0) };
static const sfx_step_t K_SPIN[] = { S(W_SQ, 1600, 900, 110, 70, 55), S(W_SQ, 1350, 750, 110, 60, 50),
                                     S(W_SQ, 1150, 600, 110, 55, 45), S(W_SQ, 950, 470, 110, 50, 40),
                                     S(W_SQ, 800, 420, 240, 45, 0) };
static const sfx_step_t K_SPIN2[] = { S(W_NOISE, 3500, 2000, 600, 35, 0) };
static const sfx_step_t K_STAR[] = { S(W_SQ, 1047, 1047, 50, 55, 45), S(W_SQ, 1319, 1319, 50, 55, 45),
                                     S(W_SQ, 1568, 1568, 50, 55, 45), S(W_SQ, 2093, 2093, 50, 55, 45),
                                     S(W_SQ, 2637, 2637, 200, 60, 0) };
static const sfx_step_t K_MOVE[] = { S(W_SQ, 2093, 2093, 22, 30, 0) };
static const sfx_step_t K_SELECT[] = { S(W_SQ, 1319, 1319, 55, 45, 40), S(W_SQ, 1976, 1976, 110, 45, 0) };
static const sfx_step_t K_BACK[] = { S(W_SQ, 1319, 1319, 55, 45, 40), S(W_SQ, 880, 880, 110, 45, 0) };

typedef struct {
    const sfx_step_t *steps, *with;   /* the effect, and a companion on a second voice */
    uint8_t n, n_with, prio;
    uint8_t cuts;                      /* an effect this one stops (the roulette, when it lands) */
} sfx_def_t;

#define D(k, p) { (k), NULL, sizeof(k) / sizeof((k)[0]), 0, (p), SFX_NONE }
#define D2(k, w, p) { (k), (w), sizeof(k) / sizeof((k)[0]), sizeof(w) / sizeof((w)[0]), (p), SFX_NONE }

static const sfx_def_t DEFS[SFX_COUNT_IDS] = {
    [SFX_COUNT] = D(K_COUNT, 3),          [SFX_GO] = D2(K_GO, K_GO2, 3),
    [SFX_ROCKET] = D2(K_ROCKET, K_ROCKET2, 3), [SFX_STALL] = D2(K_STALL, K_STALL2, 3),
    [SFX_LAP] = D(K_LAP, 2),              [SFX_FINAL_LAP] = D2(K_FINAL, K_FINAL2, 3),
    [SFX_WIN] = D2(K_WIN, K_WIN2, 3),     [SFX_PODIUM] = D(K_PODIUM, 3),
    [SFX_FINISHED] = D(K_FINISHED, 3),    [SFX_TROPHY] = D2(K_TROPHY, K_TROPHY2, 3),
    [SFX_PASS] = D(K_PASS, 0),            [SFX_BUMP] = D2(K_BUMP, K_BUMP2, 1),
    [SFX_WALL] = D2(K_WALL, K_WALL2, 1),  [SFX_HOP] = D(K_HOP, 0),
    [SFX_BLUE] = D(K_BLUE, 1),            [SFX_ORANGE] = D(K_ORANGE, 1),
    [SFX_MINITURBO] = D2(K_MINITURBO, K_MINITURBO2, 2), [SFX_PAD] = D2(K_PAD, K_PAD2, 2),
    [SFX_ROULETTE] = D(K_ROULETTE, 2),    [SFX_GOT] = { K_GOT, NULL, 3, 0, 2, SFX_ROULETTE },
    [SFX_SEED] = D(K_SEED, 1),            [SFX_TURBO_ITEM] = D2(K_PAD, K_PAD2, 2),
    [SFX_PEEL_DROP] = D(K_PEEL, 2),       [SFX_ACORN_THROW] = D2(K_THROW, K_THROW2, 2),
    [SFX_ACORN_HIT] = D2(K_STRUCK, K_STRUCK2, 2), [SFX_SPIN] = D2(K_SPIN, K_SPIN2, 3),
    [SFX_STAR] = D(K_STAR, 3),
    [SFX_MENU_MOVE] = D(K_MOVE, 1),       [SFX_MENU_SELECT] = D(K_SELECT, 2),
    [SFX_MENU_BACK] = D(K_BACK, 2),
};

/* ---- the golden seed's loop: two bars of sixteenths, lead and bass ---------- */

#define MUS_STEP_MS 85u
static const uint8_t MUS_LEAD[32] = { 72, 0, 76, 0, 79, 0, 76, 79, 84, 0, 79, 0, 76, 0, 79, 0,
                                      74, 0, 77, 0, 81, 0, 77, 81, 86, 0, 81, 0, 79, 77, 76, 74 };
static const uint8_t MUS_BASS[16] = { 60, 72, 60, 72, 60, 72, 60, 72, 62, 74, 62, 74, 67, 79, 67, 79 };

/* ---- the oscillators -------------------------------------------------------- */

static uint32_t hz_inc(float hz)
{
    return (uint32_t)(hz * (4294967296.0f / (float)SFX_RATE_HZ));
}

static float midi_hz(uint8_t m)
{
    return 440.0f * powf(2.0f, ((float)m - 69.0f) / 12.0f);
}

static uint32_t lfsr_next(uint32_t *x)
{
    /* xorshift32: plenty for noise */
    uint32_t v = *x;
    v ^= v << 13;
    v ^= v >> 17;
    v ^= v << 5;
    *x = v;
    return v;
}

/** @brief One sample of @p wave at @p phase, Q15. Noise is held in @p nval. */
static int32_t wave_at(uint8_t wave, uint32_t phase, uint32_t inc, int16_t *nval, uint32_t *lfsr)
{
    switch ( wave )
    {
    case W_SQ:
        if ( 0x80000000u > phase )
        {
            return 32767;
        }
        else
        {
            return -32767;
        }
    case W_P25:
        if ( 0x40000000u > phase )
        {
            return 32767;
        }
        else
        {
            return -32767;
        }
    case W_P12:
        if ( 0x20000000u > phase )
        {
            return 32767;
        }
        else
        {
            return -32767;
        }
    case W_TRI: {
        const int32_t saw = (int32_t)(phase >> 16) - 32768;          /* -32768 .. 32767 */
        int32_t a;
        if ( 0 > saw )
        {
            a = -saw;
        }
        else
        {
            a = saw;
        }                        /* 0 .. 32768 */
        return a * 2 - 32768;
    }
    case W_SAW: return (int32_t)(phase >> 16) - 32768;
    case W_NOISE:
        if ( phase < inc )
        {
            *nval = (int16_t)(lfsr_next(lfsr) >> 16);
        }   /* the phase wrapped: a new value */
        return *nval;
    default: return 0;
    }
}

/* ---- the voices ------------------------------------------------------------- */

static void voice_step_begin(sfx_voice_t *v)
{
    v->pos = 0;
    v->len = MS(v->steps[v->i].ms);
    if ( 0 == v->len )
    {
        v->len = 1;
    }
}

static void voice_start(sfx_t *s, const sfx_step_t *steps, uint8_t n, uint8_t id, uint8_t prio)
{
    if ( !steps || !n )
    {
        return;
    }
    /* A free voice; else the least important, the oldest among equals - unless all matter more. */
    sfx_voice_t *pick = NULL;
    for ( int i = 0; SFX_VOICES > i; i++ )
    {
        if ( !s->v[i].steps )
        {
            pick = &s->v[i];
            break;
        }
    }
    if ( !pick )
    {
        for ( int i = 0; SFX_VOICES > i; i++ )
        {
            sfx_voice_t *v = &s->v[i];
            if ( v->prio > prio )
            {
                continue;
            }
            if ( !pick || (v->prio < pick->prio) || (v->prio == pick->prio && v->age < pick->age) )
            {
                pick = v;
            }
        }
        if ( !pick )
        {
            return;
        }
    }
    memset(pick, 0, sizeof *pick);
    pick->steps = steps;
    pick->n = n;
    pick->id = id;
    pick->prio = prio;
    pick->age = ++s->age;
    voice_step_begin(pick);
}

static void start_effect(sfx_t *s, sfx_id_t id)
{
    if ( (SFX_NONE >= id) || (SFX_COUNT_IDS <= id) )
    {
        return;
    }
    const sfx_def_t *d = &DEFS[id];
    if ( SFX_NONE != d->cuts )
    {
        for ( int i = 0; SFX_VOICES > i; i++ )
        {
            if ( s->v[i].steps && (s->v[i].id == d->cuts) )
            {
                s->v[i].steps = NULL;
            }
        }
    }
    /* The same effect again restarts rather than stacking (a seed after a seed). */
    for ( int i = 0; SFX_VOICES > i; i++ )
    {
        if ( s->v[i].steps && (s->v[i].id == id) )
        {
            s->v[i].steps = NULL;
        }
    }
    voice_start(s, d->steps, d->n, (uint8_t)id, d->prio);
    if ( d->with )
    {
        voice_start(s, d->with, d->n_with, (uint8_t)id, d->prio);
    }
}

/** @brief Render a chunk of one voice into @p acc. */
static void voice_chunk(sfx_t *s, sfx_voice_t *v, int32_t *acc, uint32_t n)
{
    const sfx_step_t *st = &v->steps[v->i];
    int32_t target = 0;
    if ( st->f0 )
    {
        const float u = (float)v->pos / (float)v->len;
        float hz;
        if ( st->f1 == st->f0 )
        {
            hz = (float)st->f0;
        }
        else
        {
            hz = (float)st->f0 * powf((float)st->f1 / (float)st->f0, u);
        }
        v->inc = hz_inc(hz);
        target = (int32_t)(((float)st->v0 + ((float)st->v1 - (float)st->v0) * u) * (VOL_Q15 / 100.0f));
        /* The edges fade in and out so a step never clicks. */
        if ( EDGE > v->pos )
        {
            target = target * (int32_t)(v->pos + n) / (int32_t)(EDGE + n);
        }
        if ( v->len - v->pos <= EDGE + n )
        {
            if ( v->pos + n < v->len )
            {
                target = target * (int32_t)((v->len - v->pos - n)) / (int32_t)EDGE;
            }
            else
            {
                target = target * (int32_t)(0) / (int32_t)EDGE;
            }
        }
    }
    const int32_t a0 = v->amp, da = (target - a0) / (int32_t)n;
    int32_t a = a0;
    for ( uint32_t k = 0; k < n; k++ )
    {
        a += da;
        if ( st->f0 )
        {
            v->phase += v->inc;
            acc[k] += (wave_at(st->wave, v->phase, v->inc, &v->nval, &s->lfsr) * a) >> 15;
        }
    }
    if ( st->f0 )
    {
        v->amp = target;
    }
    else
    {
        v->amp = 0;
    }
    v->pos += n;
    if ( v->pos >= v->len )
    {
        if ( ++v->i >= v->n )
        {
            v->steps = NULL;
        }
        else
        {
            voice_step_begin(v);
        }
    }
}

/* ---- the engine ------------------------------------------------------------- */

float sfx_engine_hz(float speed, bool boost)
{
    if ( 0.0f > speed )
    {
        speed = 0.0f;
    }
    if ( 1.4f < speed )
    {
        speed = 1.4f;
    }
    /* A gentle curve: low revs climb fast, the top stretches - a kart, not a siren. */
    const float hz = 70.0f + 175.0f * sqrtf(speed);
    if ( boost )
    {
        return hz * 1.22f;
    }
    else
    {
        return hz;
    }
}

static void engine_chunk(sfx_t *s, const sfx_engine_t *e, int32_t *acc, uint32_t n)
{
    const float glide = 0.06f;   /* per chunk: ~11 ms to cover 63 % */
    float want_hz;
    if ( e->air )
    {
        want_hz = sfx_engine_hz(e->speed, e->boost) * 1.08f;
    }
    else
    {
        want_hz = sfx_engine_hz(e->speed, e->boost) * 1.0f;
    }
    s->eng_hz += (want_hz - s->eng_hz) * glide * 2.0f;
    float want_amp = 0.0f;
    if ( e->on )
    {
        if ( e->boost )
        {
            want_amp = 2800.0f + 3000.0f * fminf(e->speed, 1.2f) + 1200.0f;
        }
        else
        {
            want_amp = 2800.0f + 3000.0f * fminf(e->speed, 1.2f) + 0.0f;
        }
    }
    if ( e->star )
    {
        want_amp *= 0.6f;
    }   /* the loop sits on top */
    s->eng_amp += (want_amp - s->eng_amp) * glide;
    float want_scr;
    if ( e->on && e->drift )
    {
        if ( 2 <= e->charge )
        {
            want_scr = 2400.0f;
        }
        else if ( 1 == e->charge )
        {
            want_scr = 2000.0f;
        }
        else
        {
            want_scr = 1600.0f;
        }
    }
    else
    {
        want_scr = 0.0f;
    }
    s->scr_amp += (want_scr - s->scr_amp) * 0.15f;

    const uint32_t inc1 = hz_inc(s->eng_hz), inc2 = hz_inc(s->eng_hz * 2.01f);
    uint32_t inc_am;
    if ( e->rough )
    {
        inc_am = hz_inc(26.0f);
    }
    else
    {
        inc_am = hz_inc(9.0f);
    }
    uint32_t inc_n;
    if ( e->drift )
    {
        if ( 2 <= e->charge )
        {
            inc_n = hz_inc(7000.0f);
        }
        else
        {
            if ( 1 == e->charge )
            {
                inc_n = hz_inc(5200.0f);
            }
            else
            {
                inc_n = hz_inc(3600.0f);
            }
        }
    }
    else
    {
        inc_n = hz_inc(2400.0f);
    }
    /* The low-pass opens with the revs: dull at idle, raspy at the top. */
    const int32_t lp_k = (int32_t)(6000.0f + 14000.0f * fminf(e->speed, 1.2f));   /* Q15 coefficient */
    const int32_t t_eng = (int32_t)s->eng_amp, t_scr = (int32_t)s->scr_amp;
    const int32_t de = (t_eng - s->eng_cur) / (int32_t)n, ds = (t_scr - s->scr_cur) / (int32_t)n;
    int32_t ea = s->eng_cur, sa = s->scr_cur;
    if ( (0 == t_eng) && (0 == ea) && (0 == t_scr) && (0 == sa) )
    {
        return;
    }
    for ( uint32_t k = 0; k < n; k++ )
    {
        ea += de;
        sa += ds;
        s->eng_ph1 += inc1;
        s->eng_ph2 += inc2;
        s->eng_ph_am += inc_am;
        s->eng_ph_n += inc_n;
        int32_t x = -9000;                                                     /* a narrow pulse... */
        if ( 0x50000000u > s->eng_ph1 )
        {
            x = 20000;
        }
        x += ((int32_t)(s->eng_ph2 >> 16) - 32768) >> 1;                       /* a saw an octave up, detuned */
        if ( s->eng_ph_n < inc_n )
        {
            s->eng_n = (int16_t)(lfsr_next(&s->lfsr) >> 16);
        }
        if ( e->rough )
        {
            x += s->eng_n >> 2;
        }                                        /* gravel */
        s->eng_lp += ((x - s->eng_lp) * lp_k) >> 15;
        int32_t y = s->eng_lp;
        /* A slow throb at idle; a fast rattle on the rough. */
        const int32_t am = (int32_t)(s->eng_ph_am >> 17) - 16384;               /* -16384 .. 16383 */
        if ( e->rough )
        {
            y = (y * (32768 - 9000 + ((am * 9000) >> 14))) >> 15;
        }
        else
        {
            y = (y * (32768 - 3000 + ((am * 3000) >> 14))) >> 15;
        }
        acc[k] += (y * ea) >> 15;
        acc[k] += (s->eng_n * sa) >> 15;                                          /* the tyres' screech */
    }
    s->eng_cur = t_eng;
    s->scr_cur = t_scr;
}

/* ---- the loop ---------------------------------------------------------------- */

static void music_chunk(sfx_t *s, bool on, int32_t *acc, uint32_t n)
{
    if ( on && !s->music )
    {
        s->music = true;
        s->mus_pos = 0;
    }
    int32_t target;
    if ( on )
    {
        target = 4600;
    }
    else
    {
        target = 0;
    }
    if ( !on && (0 == s->mus_cur) )
    {
        s->music = false;
        return;
    }
    const uint32_t step_len = MS(MUS_STEP_MS);
    const uint32_t loop_len = step_len * 32u;
    const uint32_t st = (s->mus_pos / step_len) % 32u, in_step = s->mus_pos % step_len;
    const uint8_t lead = MUS_LEAD[st], bass = MUS_BASS[st / 2u];
    const uint32_t inc2 = hz_inc(midi_hz(bass));
    uint32_t inc1 = 0;   /* a rest in the lead */
    if ( lead )
    {
        inc1 = hz_inc(midi_hz(lead));
    }
    /* Each sixteenth plucks: loud at its start, half by its end. */
    const int32_t pluck = (int32_t)(32768 - (in_step * 16384u) / step_len);
    const int32_t da = (target - s->mus_cur) / (int32_t)n;
    int32_t a = s->mus_cur;
    for ( uint32_t k = 0; k < n; k++ )
    {
        a += da;
        s->mus_ph1 += inc1;
        s->mus_ph2 += inc2;
        int32_t x = 0;
        if ( lead )
        {
            if ( 0x40000000u > s->mus_ph1 )
            {
                x += 32767;
            }
            else
            {
                x += -32767;
            }
        }
        if ( 0x80000000u > s->mus_ph2 )
        {
            x += (32767 * 9) >> 4;
        }
        else
        {
            x += (-32767 * 9) >> 4;
        }
        acc[k] += (((x * pluck) >> 15) * a) >> 16;
    }
    s->mus_cur = target;
    s->mus_pos = (s->mus_pos + n) % loop_len;
}

/* ---- the API ----------------------------------------------------------------- */

void sfx_init(sfx_t *s, uint32_t seed)
{
    memset(s, 0, sizeof *s);
    if ( seed )
    {
        s->lfsr = seed;
    }
    else
    {
        s->lfsr = 0x1234567u;
    }
    s->eng_hz = sfx_engine_hz(0.0f, false);
}

bool sfx_post(sfx_t *s, sfx_id_t id)
{
    const uint32_t head = s->head;
    const uint32_t tail = __atomic_load_n(&s->tail, __ATOMIC_ACQUIRE);
    if ( head - tail >= SFX_QUEUE )
    {
        s->dropped++;
        return false;
    }
    s->q[head % SFX_QUEUE] = (uint8_t)id;
    __atomic_store_n(&s->head, head + 1u, __ATOMIC_RELEASE);
    return true;
}

void sfx_engine(sfx_t *s, const sfx_engine_t *e)
{
    s->eng_in = *e;
}

bool sfx_busy(const sfx_t *s)
{
    if ( s->eng_in.on || s->music || s->eng_cur || s->scr_cur )
    {
        return true;
    }
    if ( __atomic_load_n(&s->head, __ATOMIC_ACQUIRE) != s->tail )
    {
        return true;
    }
    for ( int i = 0; SFX_VOICES > i; i++ )
    {
        if ( s->v[i].steps )
        {
            return true;
        }
    }
    return false;
}

uint32_t sfx_length_ms(sfx_id_t id)
{
    if ( (SFX_NONE >= id) || (SFX_COUNT_IDS <= id) )
    {
        return 0;
    }
    uint32_t ms = 0, with = 0;
    for ( int i = 0; i < DEFS[id].n; i++ )
    {
        ms += DEFS[id].steps[i].ms;
    }
    for ( int i = 0; i < DEFS[id].n_with; i++ )
    {
        with += DEFS[id].with[i].ms;
    }
    if ( ms > with )
    {
        return ms;
    }
    else
    {
        return with;
    }
}

void sfx_render(sfx_t *s, int16_t *out, size_t n)
{
    /* What the game posted since the last call. */
    const uint32_t head = __atomic_load_n(&s->head, __ATOMIC_ACQUIRE);
    while ( s->tail != head )
    {
        start_effect(s, (sfx_id_t)s->q[s->tail % SFX_QUEUE]);
        __atomic_store_n(&s->tail, s->tail + 1u, __ATOMIC_RELEASE);
    }
    const sfx_engine_t e = s->eng_in;
    int32_t acc[CHUNK];
    while ( n )
    {
        uint32_t c;
        if ( CHUNK > n )
        {
            c = (uint32_t)n;
        }
        else
        {
            c = CHUNK;
        }
        memset(acc, 0, sizeof acc);
        engine_chunk(s, &e, acc, c);
        music_chunk(s, e.on && e.star, acc, c);
        for ( int i = 0; SFX_VOICES > i; i++ )
        {
            if ( s->v[i].steps )
            {
                voice_chunk(s, &s->v[i], acc, c);
            }
        }
        for ( uint32_t k = 0; k < c; k++ )
        {
            /* A soft knee above ~0.6 of full scale: loud moments squash instead of clipping. */
            int32_t x = acc[k];
            const int32_t knee = 20000;
            if ( x > knee )
            {
                x = knee + (x - knee) / 3;
            }
            else if ( -knee > x )
            {
                x = -knee + (x + knee) / 3;
            }
            if ( 32767 < x )
            {
                x = 32767;
            }
            if ( -32767 > x )
            {
                x = -32767;
            }
            out[k] = (int16_t)x;
        }
        out += c;
        n -= c;
    }
}
