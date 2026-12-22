/* SPDX-License-Identifier: GPL-3.0-or-later */
/**
 * @file scene.c
 * @brief The chase camera and what stands on the track, the farthest first.
 */
#include "scene.h"

#include <math.h>
#include <stddef.h>

#define CAM_BACK 22.0f
#define CAM_LAG  6.0f    /* how fast the camera swings round behind the kart, 1/s */
#define CAM_RISE 0.55f   /* of a jump's height, what the eye goes up */
#define CAM_LIFT 7.0f    /* how fast it does, 1/s */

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

void scene_cam_start(scene_cam_t *c, float angle)
{
    *c = (scene_cam_t){ .angle = angle };
}

void scene_cam_step(scene_cam_t *c, const kart_t *k, float dt)
{
    /* The camera follows where the kart goes rather than where it points: a drift swings the view. */
    float travel;
    if ( hypotf(k->vx, k->vy) > 20.0f )
    {
        travel = atan2f(k->vy, k->vx);
    }
    else
    {
        travel = k->angle;
    }
    float target;
    if ( 0.0f > k->speed )
    {
        target = k->angle;
    }
    else
    {
        target = travel;
    }
    c->angle = wrap_pi(c->angle + wrap_pi(target - c->angle) * fminf(1.0f, CAM_LAG * dt));
    /* A turbo pulls the view wide and back; it eases out when the turbo ends. */
    float kick;
    if ( (0.0f < k->boost) || (0.0f < k->star) )
    {
        kick = 1.0f;
    }
    else
    {
        kick = 0.0f;
    }
    if ( kick > c->kick )
    {
        c->kick += (kick - c->kick) * fminf(1.0f, 8.0f * dt);
    }
    else
    {
        c->kick += (kick - c->kick) * fminf(1.0f, 2.5f * dt);
    }
    c->shake = fmaxf(0.0f, c->shake - dt);
    /* A jump: the eye goes up with the kart, a little late and not all the way, and comes down with it. */
    c->up += (CAM_RISE * k->z - c->up) * fminf(1.0f, CAM_LIFT * dt);
}

void scene_cam_view(const scene_cam_t *c, const race_t *r, int follow, uint32_t now, rd_camera_t *cam)
{
    cam->angle = c->angle;
    const kart_t * const k = &r->r[follow].k;
    const float back = CAM_BACK + 5.0f * c->kick;
    cam->x = k->x - cosf(cam->angle) * back;
    cam->y = k->y - sinf(cam->angle) * back;
    cam->height = 17.0f + c->up;
    cam->focal = 110.0f - 22.0f * c->kick;
    /* The fly-in: through the countdown's first moments the eye swoops down from
     * high over the grid, swinging round, to its place behind the kart. */
    if ( (RACE_COUNTING == r->phase) && !r->r[0].cpu )
    {
        const float u = fminf(1.0f, (r->clock + RACE_COUNTDOWN) / 1.6f);   /* 0 .. 1 */
        const float e = 1.0f - (1.0f - u) * (1.0f - u) * (1.0f - u);       /* ease out */
        const float far = 1.0f - e;
        const float swing = 1.2f * far;
        cam->angle = c->angle + swing;
        const float dist = back + 90.0f * far;
        cam->x = k->x - cosf(cam->angle) * dist;
        cam->y = k->y - sinf(cam->angle) * dist;
        cam->height = 17.0f + 60.0f * far;
    }
    if ( 0.0f < c->shake )
    {
        /* A jolt: a quick wobble of the eye's height and heading, dying out. */
        const float a = c->shake * 4.0f;
        cam->height += a * sinf((float)now * 0.09f);
        cam->angle += 0.02f * a * sinf((float)now * 0.13f);
    }
}

/** @brief One thing standing on the track: a kart or an item, and how far ahead of the eye. */
typedef struct { float depth; int16_t kind; int16_t i; } drawable_t;

enum { DR_KART = 0, DR_BOX, DR_SEED, DR_SHOT, DR_DECOR, DR_GHOST, DR_RAMP, DR_ARCH, DR_CROSS };
#define MAX_DRAW (RACE_KARTS + ITEM_MAX_BOXES + ITEM_MAX_SEEDS + ITEM_MAX_SHOTS + DRAW_DECOR + 1 + MAX_RAMPS + MAX_ARCHES)
#define DRAW_DECOR 200
#define MAX_RAMPS 8
#define MAX_ARCHES 24
#define ARCH_FAR 300.0f   /* beyond it a hoop is a scribble */
#define DRAW_FAR 520.0f

/** @brief Everything on the track, the farthest first, so the near ones cover them. Of a lap's decor less than half is
 *         ever in view: room for DRAW_DECOR of it is plenty, and the list is on the stack. */
void scene_things(uint16_t *fb, const race_t *r, const rd_camera_t *cam, const scene_ghost_t *ghost, uint32_t now)
{
    const float fx = cosf(cam->angle), fy = sinf(cam->angle);
    const items_t *it = &r->items;
    drawable_t d[MAX_DRAW];
    int n = 0;
#define ADD(K, I, X, Y)                                                          \
    do {                                                                         \
        const float z = ((X) - cam->x) * fx + ((Y) - cam->y) * fy;               \
        if (z > 4.0f && z < DRAW_FAR && n < MAX_DRAW) d[n++] = (drawable_t){ z, (K), (int16_t)(I) }; \
    } while (0)
    for ( int i = 0; i < r->n; i++ )
    {
        ADD(DR_KART, i, r->r[i].k.x, r->r[i].k.y);
    }
    for ( int i = 0; i < it->n_boxes; i++ )
    {
        if ( 0.0f >= it->boxes[i].t )
        {
            ADD(DR_BOX, i, it->boxes[i].x, it->boxes[i].y);
        }
    }
    for ( int i = 0; i < it->n_seeds; i++ )
    {
        if ( 0.0f >= it->seeds[i].t )
        {
            ADD(DR_SEED, i, it->seeds[i].x, it->seeds[i].y);
        }
    }
    for ( int i = 0; ITEM_MAX_SHOTS > i; i++ )
    {
        if ( IT_NONE != it->shots[i].kind )
        {
            ADD(DR_SHOT, i, it->shots[i].x, it->shots[i].y);
        }
    }
    for ( int i = 0; i < r->t->def->n_features; i++ )
    {
        if ( TK_F_CROSS == r->t->def->features[i].kind )
        {
            float x, y;
            (void)race_crosser(r->t, i, r->clock, &x, &y);
            ADD(DR_CROSS, i, x, y);
        }
    }
    if ( ghost )
    {
        ADD(DR_GHOST, 0, ghost->x, ghost->y);
    }
    int32_t ramps = 0, arches = 0;
    for ( int32_t i = 0; (i < r->t->def->n_features) && (MAX_RAMPS > ramps); i++ )
    {
        const tk_feature_t *f = &r->t->def->features[i];
        for ( int32_t s = f->s0; (TK_F_ARCH == f->kind) && (s < f->s1) && (MAX_ARCHES > arches); s += TK_ARCH_STEP )
        {
            const tk_line_t *a = track_at(r->t, s);
            const float z = (a->x - cam->x) * fx + (a->y - cam->y) * fy;
            if ( (4.0f < z) && (ARCH_FAR > z) )
            {
                d[n++] = (drawable_t){ z, DR_ARCH, (int16_t)s };
                arches++;
            }
        }
        if ( TK_F_RAMP != f->kind )
        {
            continue;
        }
        /* By its farther end: a kart on it, or about to be, is painted over it. */
        const tk_line_t *a = track_at(r->t, f->s0), *b = track_at(r->t, f->s1);
        const float o = 0.5f * (float)(f->o0 + f->o1);
        const float za = (a->x - a->dy * o - cam->x) * fx + (a->y + a->dx * o - cam->y) * fy;
        const float zb = (b->x - b->dy * o - cam->x) * fx + (b->y + b->dx * o - cam->y) * fy;
        const float z = fmaxf(za, zb);
        if ( (4.0f < z) && (DRAW_FAR > z) )
        {
            d[n++] = (drawable_t){ z, DR_RAMP, (int16_t)i };
            ramps++;
        }
    }
    for ( int i = 0; i < r->t->n_decor; i++ )
    {
        /* Only what is in front and roughly in view: the decor is the bulk of the list. */
        const tk_decor_t *dc = &r->t->decor[i];
        const float dx = dc->x - cam->x, dy = dc->y - cam->y, z = dx * fx + dy * fy;
        if ( (4.0f < z) && (DRAW_FAR > z) && (fabsf(dx * -fy + dy * fx) < z + 20.0f) )
        {
            ADD(DR_DECOR, i, dc->x, dc->y);
        }
    }
#undef ADD
    for ( int i = 1; i < n; i++ )
    {
        for ( int j = i; 0 < j && d[j].depth > d[j - 1].depth; j-- )
        {
            const drawable_t tmp = d[j];
            d[j] = d[j - 1];
            d[j - 1] = tmp;
        }
    }
    const float bob = 1.0f + 0.8f * sinf((float)now * 0.006f);
    for ( int k = 0; k < n; k++ )
    {
        const int i = d[k].i;
        switch ( d[k].kind )
        {
        case DR_KART: {
            const racer_t *x = &r->r[i];
            const kart_t *kk = &x->k;
            rd_kart_fx_t f = {
                .x = kk->x, .y = kk->y, .angle = kk->angle, .ground = 0.0f, .lift = 0.0f, .trick = kart_trick(kk),
                .slip = kk->slip / KART_SLIP_TIME,
                .drift = kk->drift, .charge = (uint8_t)kart_charge_level(kk), .boost = 0.0f < kk->boost,
                .rough = (TK_GRASS == kk->surface || TK_SAND == kk->surface) && fabsf(kk->speed) > 30.0f,
                .star = 0.0f < kk->star, .dizzy = 0.0f < kk->spin,
            };
            if ( kk->air )
            {
                f.lift = kk->z;
                f.rough = false;
            }
            else
            {
                f.ground = kk->z;
            }
            if ( 0.0f < kk->hop )
            {
                f.lift = 2.0f;   /* a hop lifts the kart off the road */
            }
            rd_kart_fx(fb, cam, &f, x->who, now);
            break;
        }
        case DR_BOX: rd_billboard(fb, cam, it->boxes[i].x, it->boxes[i].y, bob, RD_BOX, 7.0f); break;
        case DR_SEED: rd_billboard(fb, cam, it->seeds[i].x, it->seeds[i].y, 0.5f, RD_SEED, 3.0f); break;
        case DR_DECOR: rd_decor(fb, cam, r->t->decor[i].x, r->t->decor[i].y, r->t->decor[i].kind); break;
        case DR_CROSS: {
            float x, y;
            (void)race_crosser(r->t, i, r->clock, &x, &y);
            rd_crosser(fb, cam, x, y, now);
            break;
        }
        case DR_RAMP: rd_ramp(fb, cam, r->t, &r->t->def->features[i]); break;
        case DR_ARCH: rd_arch(fb, cam, r->t, i, i / TK_ARCH_STEP, now); break;
        case DR_GHOST: rd_kart_ghost(fb, cam, ghost->x, ghost->y, ghost->z, ghost->angle); break;
        case DR_SHOT:
            if ( IT_PEEL == it->shots[i].kind )
            {
                rd_billboard(fb, cam, it->shots[i].x, it->shots[i].y, 0.0f, RD_PEEL, 6.0f);
            }
            else
            {
                rd_billboard(fb, cam, it->shots[i].x, it->shots[i].y, 0.0f, RD_ACORN, 4.5f);
            }
            break;
        default: break;
        }
    }
}
