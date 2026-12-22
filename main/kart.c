/* SPDX-License-Identifier: GPL-3.0-or-later */
/**
 * @file kart.c
 * @brief kart_step(): the nose turns, the speed follows the throttle and the
 *        ground, and the velocity chases the nose at the tyres' grip.
 *
 * The slide is the whole feel: the velocity (vx, vy) is pulled toward the
 * nose's direction at GRIP per second, less while drifting, so a kart that
 * turns hard carries sideways for a moment.
 *
 * A wall takes only the part of the velocity that goes into it, along its real
 * normal (wall_normal()): the rest slides on. What a touch costs goes by its
 * angle, once a contact: next to nothing for a graze, near half the speed
 * head-on. While it rubs, the top speed is a little lower and the nose eases
 * round to the wall's direction, slower than the wheel turns it.
 */
#include "kart.h"

#include <math.h>
#include <stddef.h>

#define GRIP        9.0f    /* how fast the velocity follows the nose, 1/s */
#define DRIFT_GRIP  3.2f
#define ICE_GRIP    1.6f    /* on ice the velocity barely follows the nose */
#define BRAKE       260.0f  /* texels/s^2 */
#define DRAG        1.6f    /* above the top speed: the excess decays at this rate, 1/s */
#define COAST       0.9f    /* off the throttle the speed decays at this rate, 1/s */
#define REVERSE     0.3f    /* of the top speed */
#define STEER_RATE  7.0f    /* how fast the wheel follows the input, 1/s */
#define DRIFT_MIN   55.0f   /* below this speed there is no drift */
#define HOP_TIME    0.22f
#define SPIN_TIME   1.1f
#define PAD_TIME    0.9f

/* The jump: up off a ramp by the speed, down by the gravity. */
#define GRAVITY     150.0f  /* texels/s^2 */
#define JUMP_UP     0.45f   /* of the speed, up... */
#define JUMP_MAX    70.0f   /* ...and at most, texels/s: a turbo flies far, not off the circuit */
#define JUMP_EDGE   0.6f    /* of the ramp's height: leaving it lower (by a side) is a drop, not a jump */
#define JUMP_MIN    45.0f   /* texels/s: slower, the kart just tips over the edge */
#define AIR_TURN    0.15f   /* of the steering */
#define AIR_GRIP    2.0f    /* how fast the flight bends to the nose, 1/s */
#define TRICK_EARLY 0.22f   /* seconds before the edge... */
#define TRICK_LATE  0.18f   /* ...and after it, for the hop button to make a pirouette */
#define TRICK_ALONE 0.40f   /* seconds without a press before it: drumming on the button is not timing */
#define TRICK_BOOST 0.8f    /* seconds of turbo on landing */
#define TAP_MAX     9.0f

/* Walls. Angles are between the motion (or the nose) and the wall, as sines. */
#define WALL_HOLD    20       /* steps (a third of a second) without a touch that end a contact */
#define WALL_NEAR    14       /* ...and above this it still counts as against the wall between two touches */
#define WALL_TOP     0.92f    /* of the top speed while it rubs: never faster than clear of the wall */
#define WALL_GRAZE   0.34f    /* 20 degrees: below, a graze */
#define WALL_FRONT   0.94f    /* 70 degrees: above, head-on */
#define WALL_DRIFT   0.5f     /* 30 degrees: from here a hit ends the drift */
#define WALL_STEEP   0.77f    /* 50 degrees: a nose further in than this only pushes */
#define WALL_SLOW    5.0f     /* texels/s into the wall... */
#define WALL_CRAWL   40.0f    /* ...and in all, below which a touch is a push, not a hit */
#define WALL_CORNER  60.0f    /* texels/s into another wall that make a hit of their own in mid-contact */
#define WALL_ALIGN   4.0f     /* how fast the nose comes round to the wall, 1/s... */
#define WALL_ALIGN_MAX 1.4f   /* ...and at most, rad/s: under any engine's steering */
#define WALL_HELD    1.8f     /* rad/s more, at speed, for a wheel held into the wall: the nose stays near 40 degrees */
#define WALL_OUT     0.03f    /* rad off the wall it comes round to */
#define WALL_TURN    0.6f     /* of the steering a kart against a wall keeps, however slow */
#define WALL_FEEL    7        /* texels round the kart the normal is read from */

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

/** @brief The share of the top speed a surface allows. */
static float surface_top(tk_surface_t s)
{
    switch ( s )
    {
    case TK_CURB:  return 0.96f;
    case TK_GRASS: return 0.55f;
    case TK_SAND:  return 0.42f;
    default:       return 1.0f;
    }
}

static bool solid(const track_t *t, float x, float y)
{
    const tk_surface_t s = track_surface(t, x, y);
    return TK_WALL == s || TK_OUT == s;
}

bool kart_fits(const track_t *t, float x, float y)
{
    static const float D = 0.70710678f * KART_RADIUS;
    if ( solid(t, x + KART_RADIUS, y) || solid(t, x - KART_RADIUS, y) || solid(t, x, y + KART_RADIUS) ||
         solid(t, x, y - KART_RADIUS) )
    {
        return false;
    }
    return !solid(t, x + D, y + D) && !solid(t, x + D, y - D) && !solid(t, x - D, y + D) && !solid(t, x - D, y - D);
}

/**
 * @brief The wall's normal by (x, y), a unit vector out of it: away from the middle of what is solid around.
 * @return false when nothing says which way (no wall near, or wall all round).
 */
static bool wall_normal(const track_t *t, float x, float y, float *nx, float *ny)
{
    const float x0 = floorf(x) + 0.5f, y0 = floorf(y) + 0.5f;
    float sx = 0.0f, sy = 0.0f;
    for ( int32_t j = -WALL_FEEL; WALL_FEEL >= j; j++ )
    {
        for ( int32_t i = -WALL_FEEL; WALL_FEEL >= i; i++ )
        {
            /* From the kart to the texel's middle; the nearer it is, the more it says (a stair of texels reads as
             * the line it stands for, and the normal does not jump as texels come and go at the rim). */
            const float dx = x0 + (float)i - x, dy = y0 + (float)j - y;
            const float w = (float)(WALL_FEEL * WALL_FEEL) - dx * dx - dy * dy;
            if ( (0.0f < w) && solid(t, x0 + (float)i, y0 + (float)j) )
            {
                sx -= dx * w;
                sy -= dy * w;
            }
        }
    }
    const float d = hypotf(sx, sy);
    if ( 1.0f > d )
    {
        return false;
    }
    *nx = sx / d;
    *ny = sy / d;
    return true;
}

/** @brief The nose eases round to the wall's direction, the way the kart goes; pointing out of it, it is left alone. */
static void wall_align(kart_t *k, float nx, float ny, float dt)
{
    const float c = cosf(k->angle), s = sinf(k->angle);
    const float in = -(c * nx + s * ny);
    if ( (0.0f > k->speed) || (0.0f < k->spin) || (0.0f >= in) || (0.985f < in) )
    {
        return;   /* going away, or square into it: no side to choose */
    }
    /* The angle left to the wall (and a hair past it), and which way round is out. */
    const float left = asinf(in) + WALL_OUT;
    const float along = fabsf(k->vx * ny - k->vy * nx);
    float w = fminf(left * WALL_ALIGN, WALL_ALIGN_MAX);
    w += WALL_HELD * clampf((along - 30.0f) / 30.0f, 0.0f, 1.0f) * clampf((in - 0.5f) / 0.25f, 0.0f, 1.0f);
    w *= dt;
    if ( 0.0f > c * ny - s * nx )
    {
        w = -w;
    }
    if ( 0.0f > w * k->steer )
    {
        w *= clampf(along / 30.0f, 0.0f, 1.0f);   /* at a crawl the wheel has the last word: it may want the other way round */
    }
    k->angle += w;
}

/** @brief A nose well into the wall only pushes: the speed is what the kart really does along it. */
static void wall_push(kart_t *k, float nx, float ny, float dt)
{
    const float c = cosf(k->angle), s = sinf(k->angle);
    float nose = -(c * nx + s * ny);
    if ( 0.0f > k->speed )
    {
        nose = -nose;
    }
    const float push = clampf((nose - WALL_STEEP) / (WALL_FRONT - WALL_STEEP), 0.0f, 1.0f);
    k->speed += (k->vx * c + k->vy * s - k->speed) * clampf(40.0f * push * dt, 0.0f, 1.0f);
}

/** @brief The kart ran into a wall on its way to (px, py): what it keeps, what it loses, where it ends up. */
static uint32_t wall_step(kart_t *k, const track_t *t, float px, float py, float dt)
{
    uint32_t ev = 0;
    const bool rubbing = 0 != k->wall;
    k->wall = WALL_HOLD;
    const float v = hypotf(k->vx, k->vy);
    float nx, ny;
    if ( !wall_normal(t, px, py, &nx, &ny) && !wall_normal(t, k->x, k->y, &nx, &ny) )
    {
        if ( 1e-3f > v )
        {
            return 0;
        }
        nx = -k->vx / v;
        ny = -k->vy / v;
    }

    /* Into the wall and along it: the first part goes, the second stays. */
    const float into = -(k->vx * nx + k->vy * ny);
    float out = 0.0f;
    if ( 0.0f < into )
    {
        k->vx += nx * into;
        k->vy += ny * into;
    }
    if ( (WALL_SLOW < into) && (WALL_CRAWL < v) && (!rubbing || (WALL_CORNER < into)) )
    {
        /* One hit a contact, by its angle. */
        const float sine = into / v;
        const float front = clampf((sine - WALL_GRAZE) / (WALL_FRONT - WALL_GRAZE), 0.0f, 1.0f);
        const float keep = 1.0f - 0.04f * fminf(sine / WALL_GRAZE, 1.0f) - 0.41f * front * front;
        k->speed *= keep;
        k->vx *= keep;
        k->vy *= keep;
        out = into * (0.05f + 0.10f * front);
        if ( WALL_DRIFT < sine )
        {
            k->drift = 0;
            k->charge = 0.0f;
        }
        ev |= KART_EV_WALL;
    }

    /* On along the wall, and out of it by as little as it takes. */
    bool moved = false;
    for ( int32_t tries = 0; (2 > tries) && !moved; tries++ )
    {
        float x = k->x, y = k->y;
        if ( 0 == tries )
        {
            x += k->vx * dt;
            y += k->vy * dt;
        }
        for ( float off = 0.0f; 6.0f >= off; off += 0.25f )
        {
            if ( kart_fits(t, x + nx * off, y + ny * off) )
            {
                k->x = x + nx * off;
                k->y = y + ny * off;
                moved = true;
                break;
            }
        }
    }
    k->vx += nx * out;
    k->vy += ny * out;

    wall_push(k, nx, ny, dt);
    wall_align(k, nx, ny, dt);
    return ev;
}

void kart_place(kart_t *k, float x, float y, float angle)
{
    *k = (kart_t)
    {
        .x = x, .y = y, .angle = angle, .surface = TK_ROAD
    }
    ;
    k->tap = TAP_MAX;
}

float kart_trick(const kart_t *k)
{
    if ( 0 == k->trick )
    {
        return 0.0f;
    }
    return clampf(k->air_t / KART_TRICK_TIME, 0.0f, 1.0f);
}

void kart_boost(kart_t *k, float seconds, float strength)
{
    /* The longer turbo sets the time; the stronger one the strength. */
    if ( 0.0f >= k->boost )
    {
        k->boost_k = strength;
    }
    else if ( strength > k->boost_k )
    {
        k->boost_k = strength;
    }
    if ( seconds > k->boost )
    {
        k->boost = seconds;
    }
}

void kart_hit(kart_t *k)
{
    if ( (0.0f < k->star) || (0.0f < k->spin) )
    {
        return;
    }
    k->spin = SPIN_TIME;
    k->drift = 0;
    k->charge = 0.0f;
    k->boost = 0.0f;
    if ( 2 < k->seeds )
    {
        k->seeds = (uint8_t)(k->seeds - 2);
    }
    else
    {
        k->seeds = 0;
    }
}

int kart_charge_level(const kart_t *k)
{
    if ( !k->drift )
    {
        return 0;
    }
    if ( KART_DRIFT_ORANGE <= k->charge )
    {
        return 2;
    }
    else if ( KART_DRIFT_BLUE <= k->charge )
    {
        return 1;
    }
    else
    {
        return 0;
    }
}

/** @brief The hop button at a ramp: a press alone, near enough to the edge, is a pirouette. */
static uint32_t trick_step(kart_t *k)
{
    const bool in_time = (TRICK_LATE >= k->air_t) && (TRICK_EARLY >= k->tap - k->air_t);
    if ( !k->air || (0 != k->trick) || !k->tap_ok || !in_time || (0.0f < k->spin) || (JUMP_MIN * JUMP_UP > k->vz + GRAVITY * k->air_t) )
    {
        return 0;
    }
    k->trick = 1;
    return KART_EV_TRICK;
}

/** @brief The ground under the kart after it moved: up a ramp, off its edge, through the air, down again. */
static uint32_t jump_step(kart_t *k, const track_t *t, float dt)
{
    uint32_t ev = 0;
    const float ground = track_height(t, k->x, k->y);
    if ( !k->air )
    {
        if ( (0.5f > k->z - ground) || (0.0f >= k->z) )
        {
            k->z = ground;   /* on the flat, or up the ramp */
            return 0;
        }
        /* The ramp ended under the wheels: a jump over its edge, a drop off its side or its foot. */
        const tk_line_t *l = track_at(t, track_prog(t, k->x, k->y));
        const float ahead = k->vx * l->dx + k->vy * l->dy;
        k->air = true;
        k->air_t = 0.0f;
        k->trick = 0;
        k->vz = 0.0f;
        k->drift = 0;
        k->charge = 0.0f;
        k->hop = 0.0f;
        const tk_feature_t *ramp = track_ramp(t, k->x - k->vx * dt, k->y - k->vy * dt);
        if ( (NULL != ramp) && (JUMP_EDGE * track_ramp_top(ramp) < k->z) && (JUMP_MIN < ahead) )
        {
            /* From the very edge, wherever in the step it was: the same speed flies the same. A lower ramp, less. */
            k->z = track_ramp_top(ramp);
            k->vz = fminf(ahead * JUMP_UP, JUMP_MAX) * (k->z / TK_RAMP_H);
            ev |= KART_EV_JUMP;
        }
    }
    else
    {
        k->air_t += dt;
    }
    ev |= trick_step(k);
    k->vz -= GRAVITY * dt;
    k->z += k->vz * dt;
    if ( k->z <= ground )
    {
        k->z = ground;
        k->vz = 0.0f;
        k->air = false;
        ev |= KART_EV_LAND;
        if ( 0 != k->trick )
        {
            kart_boost(k, TRICK_BOOST, 0.8f);
            k->trick = 0;
        }
    }
    return ev;
}

/** @brief The hop button: its press hops, held while steering it drifts, let go it fires. */
static uint32_t drift_step(kart_t *k, const kart_input_t *in, float dt)
{
    uint32_t ev = 0;
    const bool press = in->hop && !k->hop_held;
    k->hop_held = in->hop;
    k->tap = fminf(k->tap + dt, TAP_MAX);
    if ( press )
    {
        k->tap_ok = TRICK_ALONE < k->tap;
        k->tap = 0.0f;
    }
    if ( k->air )
    {
        return 0;   /* nothing to push off: jump_step() reads the press */
    }
    if ( press && (0.0f >= k->spin) )
    {
        k->hop = HOP_TIME;
        ev |= KART_EV_HOP;
    }
    if ( k->drift )
    {
        if ( !in->hop || (DRIFT_MIN > k->speed) || (0.0f < k->spin) )
        {
            const int level = kart_charge_level(k);
            if ( (false == in->hop) && level )
            {
                if ( 2 == level )
                {
                    kart_boost(k, 1.1f, 0.9f);
                }
                else
                {
                    kart_boost(k, 0.6f, 0.7f);
                }
                ev |= KART_EV_MINITURBO;
            }
            k->drift = 0;
            k->charge = 0.0f;
        }
        else
        {
            const int before = kart_charge_level(k);
            /* Steering against the drift charges it more slowly than into it. */
            if ( k->steer * k->drift > 0.0f )
            {
                k->charge += dt * 1.0f;
            }
            else
            {
                k->charge += dt * 0.6f;
            }
            const int after = kart_charge_level(k);
            if ( after > before )
            {
                if ( 2 == after )
                {
                    ev |= KART_EV_ORANGE;
                }
                else
                {
                    ev |= KART_EV_BLUE;
                }
            }
        }
    }
    else if ( in->hop && (fabsf(in->steer) > 0.3f) && (DRIFT_MIN < k->speed) && (0.0f >= k->spin) &&
               (press || 0.0f < k->hop) )
    {
        /* A drift starts out of a hop, steering one way. */
        if ( 0.0f < in->steer )
        {
            k->drift = 1;
        }
        else
        {
            k->drift = -1;
        }
        k->charge = 0.0f;
        ev |= KART_EV_DRIFT;
    }
    return ev;
}

uint32_t kart_step(kart_t *k, const kart_stats_t *st, const kart_input_t *in, const track_t *t, float dt)
{
    uint32_t ev = 0;
    const bool control = 0.0f >= k->spin;
    if ( control )
    {
        k->steer += (clampf(in->steer, -1.0f, 1.0f) - k->steer) * clampf(STEER_RATE * dt, 0.0f, 1.0f);
    }
    else
    {
        k->steer += (clampf(0.0f, -1.0f, 1.0f) - k->steer) * clampf(STEER_RATE * dt, 0.0f, 1.0f);
    }
    ev |= drift_step(k, in, dt);

    /* The ground under the kart and what it allows: none in the air. */
    if ( k->air )
    {
        k->surface = TK_ROAD;
    }
    else
    {
        k->surface = (uint8_t)track_surface(t, k->x, k->y);
    }
    if ( (TK_BOOST == k->surface) && (0.0f >= k->hop) )
    {
        if ( PAD_TIME - 0.1f > k->boost )
        {
            ev |= KART_EV_PAD;
        }
        kart_boost(k, PAD_TIME, 1.0f);
    }
    float top = st->top * (1.0f + 0.02f * (float)k->seeds);
    /* Airborne, the ground does not slow you; a star and a turbo ignore it too. */
    if ( (0.0f >= k->hop) && (0.0f >= k->boost) && (0.0f >= k->star) )
    {
        top *= surface_top((tk_surface_t)k->surface);
    }
    if ( 0.0f < k->boost )
    {
        top = st->top * (1.0f + 0.45f * k->boost_k);
    }
    if ( 0.0f < k->star )
    {
        top = fmaxf(top, st->top * 1.25f);
    }
    if ( 0 != k->wall )
    {
        top *= WALL_TOP;
    }

    /* Throttle, brake, drag: the wheels need the ground for it. */
    if ( k->air )
    {
        if ( k->speed > top )
        {
            k->speed -= (k->speed - top) * DRAG * dt;
        }
    }
    else if ( !control )
    {
        k->speed -= k->speed * 2.5f * dt;
    }
    else if ( in->brake )
    {
        k->speed -= BRAKE * dt;
        if ( -st->top * REVERSE > k->speed )
        {
            k->speed = -st->top * REVERSE;
        }
    }
    else if ( !in->gas && (0.0f >= k->boost) )
    {
        /* Coasting: rolling resistance, and the rough slows harder. */
        k->speed -= k->speed * COAST * dt;
        if ( k->speed > top )
        {
            k->speed -= (k->speed - top) * DRAG * dt;
        }
        if ( fabsf(k->speed) < 1.0f )
        {
            k->speed = 0.0f;
        }
    }
    else if ( k->speed < top )
    {
        float a;
        if ( 0.0f < k->boost )
        {
            a = st->accel * 3.0f;
        }
        else
        {
            a = st->accel;
        }
        /* Strong from rest, gentler near the top. */
        k->speed += a * dt * (1.0f - 0.6f * clampf(k->speed / top, 0.0f, 1.0f));
        if ( k->speed > top )
        {
            k->speed = top;
        }
    }
    else
    {
        k->speed -= (k->speed - top) * DRAG * dt;
    }

    /* Turning: little at a crawl, full from a third of the top speed. */
    float grip_speed = clampf(fabsf(k->speed) / (st->top * 0.33f), 0.0f, 1.0f);
    bool back = 0.0f > k->speed;
    if ( (0 != k->wall) && in->gas && !in->brake )
    {
        grip_speed = fmaxf(grip_speed, WALL_TURN);   /* the wheel always gets it off a wall... */
        back = false;                                /* ...the way it points, pushed back a hair or not */
    }
    float turn;
    if ( k->drift )
    {
        /* Into the drift: tight; out of it: wide; never straight. */
        const float into = k->steer * (float)k->drift;
        turn = (float)k->drift * st->turn * (0.75f + 0.45f * into);
    }
    else
    {
        turn = k->steer * st->turn;
    }
    if ( k->air )
    {
        turn *= AIR_TURN;
    }
    if ( back )
    {
        k->angle += turn * grip_speed * dt * -1.0f;
    }
    else
    {
        k->angle += turn * grip_speed * dt * 1.0f;
    }
    if ( 0.0f < k->spin )
    {
        k->angle += 12.0f * dt;
    }
    if ( (float)M_PI < k->angle )
    {
        k->angle -= 2.0f * (float)M_PI;
    }
    if ( -(float)M_PI > k->angle )
    {
        k->angle += 2.0f * (float)M_PI;
    }

    /* The velocity chases the nose. */
    const float nx = cosf(k->angle) * k->speed, ny = sinf(k->angle) * k->speed;
    const bool ice = TK_ICE == k->surface && 0.0f >= k->hop && 0.0f >= k->star;
    float g;
    if ( k->air )
    {
        g = clampf(AIR_GRIP * dt, 0.0f, 1.0f);
    }
    else if ( ice )
    {
        g = clampf(ICE_GRIP * dt, 0.0f, 1.0f);
    }
    else
    {
        if ( k->drift )
        {
            g = clampf(DRIFT_GRIP * dt, 0.0f, 1.0f);
        }
        else
        {
            g = clampf(GRIP * dt, 0.0f, 1.0f);
        }
    }
    k->vx += (nx - k->vx) * g;
    k->vy += (ny - k->vy) * g;

    /* Move; a wall has its say. */
    if ( 0 != k->wall )
    {
        k->wall--;
    }
    const float px = k->x + k->vx * dt, py = k->y + k->vy * dt;
    if ( kart_fits(t, px, py) )
    {
        float wx, wy;
        k->x = px;
        k->y = py;
        if ( (WALL_NEAR < k->wall) && wall_normal(t, px, py, &wx, &wy) )
        {
            wall_push(k, wx, wy, dt);    /* between two touches of the same rub */
            wall_align(k, wx, wy, dt);
        }
    }
    else
    {
        ev |= wall_step(k, t, px, py, dt);
    }
    ev |= jump_step(k, t, dt);

    k->boost = fmaxf(0.0f, k->boost - dt);
    k->hop = fmaxf(0.0f, k->hop - dt);
    k->spin = fmaxf(0.0f, k->spin - dt);
    k->star = fmaxf(0.0f, k->star - dt);
    return ev;
}
