/* SPDX-License-Identifier: GPL-3.0-or-later */
/**
 * @file ai.c
 * @brief ai_drive(): chase a point ahead on the racing line.
 *
 * The racing line is the centre line pulled toward the inside of the bend
 * ahead, plus the rival's own lane (which it changes every few seconds, so
 * the pack spreads). The point it steers at lies further ahead the faster it
 * goes. It brakes when the angle to that point is large at speed, and backs
 * off a wall it is stuck against. The rubber band: a rival far ahead of the
 * player eases off, one far behind finds a little more.
 */
#include "ai.h"

#include <math.h>
#include <stdbool.h>
#include <stdlib.h>

#define DODGE_FROM 100      /* texels before it */
#define DODGE_WIDE 17.0f    /* and how far from its middle */

static float clampf(float v, float lo, float hi)
{
    if ( v < lo )
    {
        return lo;
    }
    else if ( v > hi )
    {
        return hi;
    }
    else
    {
        return v;
    }
}

static float wrap_pi(float a)
{
    while ( (float)M_PI < a )
    {
        a -= 2.0f * (float)M_PI;
    }
    while ( -(float)M_PI > a )
    {
        a += 2.0f * (float)M_PI;
    }
    return a;
}

static uint32_t rng_next(uint32_t *s)
{
    *s ^= *s << 13;
    *s ^= *s >> 17;
    *s ^= *s << 5;
    return *s;
}

/** @brief Whether the rival should use what it holds now. */
static bool want_item(const race_t *r, int i)
{
    const racer_t *x = &r->r[i];
    if ( (IT_NONE == x->item) || (0.0f < x->roll) || (0.4f > x->item_t) )
    {
        return false;
    }
    const track_t *t = r->t;
    switch ( x->item )
    {
    case IT_GOLDEN:
        return true;
    case IT_TURBO: {
        /* On a straight and on the road: the turbo is not wasted in a wall. */
        float bend = 0.0f;
        for ( int k = 0; 80 > k; k += 10 )
        {
            bend += fabsf(track_at(t, x->prog + k)->curv);
        }
        return 0.04f > bend && TK_ROAD == x->k.surface;
    }
    case IT_PEEL:
        for ( int j = 0; j < r->n; j++ )
        {
            const int gap = x->prog - r->r[j].prog;   /* > 0: j is behind */
            if ( (j != i) && (8 < gap) && (45 > gap) )
            {
                return true;
            }
        }
        return 6.0f < x->item_t;
    case IT_ACORN: {
        const int lane = track_offset(t, x->k.x, x->k.y);
        for ( int j = 0; j < r->n; j++ )
        {
            const int gap = r->r[j].prog - x->prog;   /* > 0: j is ahead */
            if ( (j == i) || (25 > gap) || (180 < gap) )
            {
                continue;
            }
            if ( abs(track_offset(t, r->r[j].k.x, r->r[j].k.y) - lane) < 12 )
            {
                return true;
            }
        }
        return 8.0f < x->item_t;
    }
    default:
        return false;
    }
}

#define AIM_FROM   170      /* texels before a ramp or a plate a rival starts to line up for it... */
#define AIM_FLIGHT 0.85f    /* seconds of its speed that a jump wants of straight road after it */
#define AIM_SHARP  0.009f   /* ...unless the road bends this much on the way */

/** @brief Whether the road runs straight enough from @p s for @p n texels. */
static bool straight(const track_t *t, int32_t s, int32_t n)
{
    for ( int32_t k = 0; k <= n; k += 12 )
    {
        if ( AIM_SHARP < fabsf(track_at(t, s + k)->curv) )
        {
            return false;
        }
    }
    return true;
}

/**
 * @brief Where across the road a rival would rather be: a ramp or a plate coming up, or the kart in front whose wake
 *        it can use. Each takes to one or the other by its own dice, so the pack does not queue.
 * @return true with @p off set.
 */
static bool ai_aim(const race_t *r, int i, float *off)
{
    const racer_t *x = &r->r[i];
    const track_t *t = r->t;
    const int32_t here = track_prog(t, x->k.x, x->k.y);
    int32_t best = AIM_FROM;
    for ( int32_t f = 0; f < t->def->n_features; f++ )
    {
        const tk_feature_t *ft = &t->def->features[f];
        if ( (TK_F_RAMP != ft->kind) && (TK_F_BOOST != ft->kind) )
        {
            continue;
        }
        const int32_t to = (ft->s0 - here + t->length) % t->length;
        const int32_t taste = (i * 5 + x->lap * 3 + ft->kind) & 3;
        if ( (to >= best) || (0 == taste) || !straight(t, here, to) )
        {
            continue;
        }
        if ( (TK_F_RAMP == ft->kind) && !straight(t, ft->s1, (int32_t)(AIM_FLIGHT * x->k.speed)) )
        {
            continue;   /* at this speed it would come down in the bend */
        }
        best = to;
        *off = 0.5f * (float)(ft->o0 + ft->o1);
    }
    if ( AIM_FROM != best )
    {
        return true;
    }
    if ( (0.0f < x->k.boost) || (2.0f < x->lane_t) || !straight(t, here, 70) )
    {
        return false;   /* passing, or out for its own lane a while */
    }
    int32_t near = 70;
    bool found = false;
    for ( int32_t j = 0; j < r->n; j++ )
    {
        const int32_t gap = r->r[j].prog - x->prog;
        if ( (j != i) && (12 < gap) && (near > gap) )
        {
            near = gap;
            found = true;
            *off = (float)track_offset(t, r->r[j].k.x, r->r[j].k.y);
        }
    }
    return found;
}

/** @brief Something crossing the road just ahead: the side it will have left free. @return false when nothing does. */
static bool ai_dodge(const race_t *r, int i, float *off)
{
    const racer_t *x = &r->r[i];
    const track_t *t = r->t;
    for ( int f = 0; f < t->def->n_features; f++ )
    {
        const int32_t to = (int32_t)(t->def->features[f].s0 + t->length - (x->prog % t->length + t->length) % t->length) % t->length;
        if ( (TK_F_CROSS != t->def->features[f].kind) || (DODGE_FROM < to) )
        {
            continue;
        }
        float cx, cy;
        const float at = race_crosser(t, f, r->clock + (float)to / fmaxf(40.0f, fabsf(x->k.speed)), &cx, &cy);
        *off = at + DODGE_WIDE;
        if ( 0.0f < at )
        {
            *off = at - DODGE_WIDE;
        }
        return true;
    }
    return false;
}

/** @brief A rival's pirouette: the good ones nearly always, the others now and then; the same on every Dot. */
static bool ai_trick(const racer_t *x)
{
    const uint32_t dice = ((uint32_t)x->lap * 7u + (uint32_t)x->who * 5u + (uint32_t)(x->prog / 400)) % 8u;
    uint32_t sure = 3u;
    if ( 1.0f < x->skill )
    {
        sure = 7u;
    }
    return x->k.air && (0.05f < x->k.air_t) && (0.12f > x->k.air_t) && (dice < sure);
}

void ai_drive(race_t *r, int i, float dt, kart_input_t *in, kart_stats_t *st)
{
    racer_t *x = &r->r[i];
    const track_t *t = r->t;
    const float hw = (float)t->def->half_w;
    *in = (kart_input_t)
    {
        .gas = true
    }
    ;

    /* A new lane now and then. */
    x->lane_t -= dt;
    if ( 0.0f >= x->lane_t )
    {
        x->lane = ((float)(rng_next(&x->rng) % 1000) / 1000.0f - 0.5f) * hw * 0.8f;
        x->lane_t = 2.0f + (float)(rng_next(&x->rng) % 3000) / 1000.0f;
    }

    /* The point to steer at, pulled to the inside of the bend around it. */
    const float speed = fabsf(x->k.speed);
    const int ahead = (int)(16.0f + speed * 0.22f);
    const int s = x->prog + ahead;
    const tk_line_t *p = track_at(t, s);
    float bend = 0.0f;
    for ( int k = -8; 8 >= k; k += 4 )
    {
        bend += track_at(t, s + k)->curv;
    }
    bend /= 5.0f;
    float inside;
    if ( 0.0f < bend )
    {
        inside = 1.0f * hw * 0.5f * clampf(fabsf(bend) / 0.012f, 0.0f, 1.0f);
    }
    else
    {
        inside = -1.0f * hw * 0.5f * clampf(fabsf(bend) / 0.012f, 0.0f, 1.0f);
    }
    float off = clampf(inside + x->lane, -hw * 0.75f, hw * 0.75f);
    float aim = 0.0f;
    if ( (0 != t->def->rules) && ai_aim(r, i, &aim) )
    {
        off = clampf(aim, -hw * 0.75f, hw * 0.75f);
    }
    if ( ai_dodge(r, i, &aim) )
    {
        off = clampf(aim, -hw * 0.8f, hw * 0.8f);
    }
    const float tx = p->x - p->dy * off, ty = p->y + p->dx * off;

    const float want = atan2f(ty - x->k.y, tx - x->k.x);
    const float diff = wrap_pi(want - x->k.angle);
    in->steer = clampf(diff * 3.0f, -1.0f, 1.0f);

    /* Brake for a sharp bend further on, harder for a clumsy driver. */
    const tk_line_t *far = track_at(t, x->prog + ahead * 2);
    const float sharp = fabsf(far->curv) + fabsf(p->curv);
    if ( (fabsf(diff) > 0.7f && st->top * 0.55f < speed) || (0.045f < sharp && st->top * 0.8f < speed) )
    {
        in->brake = true;
    }

    /* Stuck against something: back off it for a moment. */
    if ( (6.0f > speed) && (RACE_RUNNING == r->phase) )
    {
        x->stuck += dt;
    }
    else if ( 1.2f > x->stuck )
    {
        x->stuck = 0.0f;
    }
    if ( 1.2f <= x->stuck )
    {
        in->brake = true;
        in->steer = -in->steer;
        x->stuck += dt;
        if ( 2.0f < x->stuck )
        {
            x->stuck = 0.0f;
        }
    }

    /* Alone, racer 0 is Kody (or the demo's leader) and never uses an item; with friends, no person does. */
    if ( r->net_in )
    {
        in->use = x->cpu && want_item(r, i);
    }
    else
    {
        in->use = (0 != i) && want_item(r, i);
    }

    /* A long bend at speed: hop into a drift toward its inside, hold it while
     * the bend lasts, let go on the way out for the mini-turbo. */
    float coming = 0.0f;
    for ( int k = 0; 60 > k; k += 10 )
    {
        coming += track_at(t, x->prog + k)->curv;
    }
    coming /= 6.0f;
    const bool bendy = fabsf(coming) > 0.011f && st->top * 0.6f < speed && TK_ROAD == x->k.surface;
    if ( x->k.drift )
    {
        in->hop = bendy && (0.0f < coming) == (0 < x->k.drift);
        if ( in->hop )
        {
            in->steer = clampf(in->steer + 0.3f * (float)x->k.drift, -1.0f, 1.0f);
        }
    }
    else if ( bendy && !x->k.hop_held && (0.98f < x->skill) )
    {
        in->hop = true;   /* only the better drivers bother */
        if ( 0.0f < coming )
        {
            in->steer = fmaxf(in->steer, 0.5f);
        }
        else
        {
            in->steer = fminf(in->steer, -0.5f);
        }
    }

    if ( x->k.air || (0.0f < x->k.z) )
    {
        in->hop = ai_trick(x);   /* up the ramp and off it the button is only for the pirouette */
        in->brake = false;
    }

    /* Skill, and the rubber band to the player (racer 0; with friends, the person in front). */
    float k = x->skill;
    /* Alone, every rival but Kody (racer 0); with friends, every computer kart. */
    bool banded = (0 != i);
    if ( r->net_in )
    {
        banded = x->cpu;
    }
    if ( banded )
    {
        int lead = r->r[0].prog;
        if ( r->net_in )
        {
            for ( int j = 0; j < r->n; j++ )
            {
                if ( !r->r[j].cpu && (r->r[j].prog > lead) )
                {
                    lead = r->r[j].prog;
                }
            }
        }
        const int gap = lead - x->prog;   /* > 0: the player is ahead */
        /* Gentle (Pablo asked for a fair race): at most 5 % either way. */
        if ( 150 < gap )
        {
            k *= 1.0f + clampf((float)(gap - 150) / 4000.0f, 0.0f, 0.05f);
        }
        if ( -150 > gap )
        {
            k *= 1.0f - clampf((float)(-gap - 150) / 4000.0f, 0.0f, 0.05f);
        }
    }
    st->top *= k;
    st->accel *= k;
}
