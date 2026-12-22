/* SPDX-License-Identifier: GPL-3.0-or-later */
/**
 * @file track.c
 * @brief track_build(): a closed spline into a texture and a progress map.
 *
 * Three passes. The spline is sampled densely and resampled one texel of arc
 * apart (the centre line, line[]). Then a band is stamped across every
 * half-texel of it: a texel keeps the centre-line point it is nearest to
 * (prog) and how far off it lies (off). Then every stamped texel is coloured
 * from (prog, off) and the circuit's features. A sand shortcut is stamped last,
 * through whatever was there.
 */
#include "track.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "worlds.h"

#define WALL_W      4      /* tyre wall thickness, texels */
#define SHORE_W     18     /* the strip behind the wall the decor stands on */
#define SUBSTEPS    96     /* dense samples per spline segment */
#define CURVY       0.010f /* turn rate (rad/texel) above which the edge is a curb */
#define CURV_SPAN   12     /* curvature is measured over +-this many texels */

static uint32_t hash2(int x, int y)
{
    uint32_t h = (uint32_t)x * 374761393u + (uint32_t)y * 668265263u;
    h = (h ^ (h >> 13)) * 1274126177u;
    return h ^ (h >> 16);
}

static void catmull(const tk_pt_t *p0, const tk_pt_t *p1, const tk_pt_t *p2, const tk_pt_t *p3, float t,
                    float *x, float *y)
{
    const float t2 = t * t, t3 = t2 * t;
    *x = 0.5f * ((2 * p1->x) + (-p0->x + p2->x) * t + (2 * p0->x - 5 * p1->x + 4 * p2->x - p3->x) * t2 +
                 (-p0->x + 3 * p1->x - 3 * p2->x + p3->x) * t3);
    *y = 0.5f * ((2 * p1->y) + (-p0->y + p2->y) * t + (2 * p0->y - 5 * p1->y + 4 * p2->y - p3->y) * t2 +
                 (-p0->y + 3 * p1->y - 3 * p2->y + p3->y) * t3);
}

/** @brief Walk the spline densely: its arc length, and with @p out a point every @p step of it. */
static float walk(const tk_def_t *d, float step, tk_line_t *out, int *count)
{
    const int n = d->n_pts;
    float px = d->pts[0].x, py = d->pts[0].y, arc = 0.0f, next = step;
    int k = 0;
    if ( out )
    {
        out[0].x = px;
        out[0].y = py;
        k = 1;
    }
    for ( int i = 0; i < n; i++ )
    {
        const tk_pt_t *p0 = &d->pts[(i + n - 1) % n], *p1 = &d->pts[i], *p2 = &d->pts[(i + 1) % n],
                      *p3 = &d->pts[(i + 2) % n];
        for ( int j = 1; SUBSTEPS >= j; j++ )
        {
            float x, y;
            catmull(p0, p1, p2, p3, (float)j / SUBSTEPS, &x, &y);
            const float seg = hypotf(x - px, y - py);
            /* Emit a point every `step` of arc along this little chord. */
            while ( out && (arc + seg >= next) && (k < *count) )
            {
                const float f = (next - arc) / seg;
                out[k].x = px + (x - px) * f;
                out[k].y = py + (y - py) * f;
                k++;
                next += step;
            }
            arc += seg;
            px = x;
            py = y;
        }
    }
    if ( out )
    {
        *count = k;
    }
    return arc;
}

/** @brief The centre line: N points, N the lap in whole texels, evenly apart, from pts[0] round. */
static bool sample_line(track_t *t)
{
    const float lap = walk(t->def, 1.0f, NULL, NULL);
    const int n = (int)lrintf(lap);
    if ( (16 > n) || (TK_MAX_LINE < n) )
    {
        return false;
    }
    int k = n;
    walk(t->def, lap / (float)n, t->line, &k);
    t->length = k;
    for ( int i = 0; i < k; i++ )
    {
        const tk_line_t *a = &t->line[(i + k - 1) % k], *b = &t->line[(i + 1) % k];
        float dx = b->x - a->x, dy = b->y - a->y;
        const float l = hypotf(dx, dy);
        if ( 0 < l )
        {
            t->line[i].dx = dx / l;
        }
        else
        {
            t->line[i].dx = 1.0f;
        }
        if ( 0 < l )
        {
            t->line[i].dy = dy / l;
        }
        else
        {
            t->line[i].dy = 0.0f;
        }
    }
    for ( int i = 0; i < k; i++ )
    {
        const tk_line_t *a = &t->line[(i + k - CURV_SPAN) % k], *b = &t->line[(i + CURV_SPAN) % k];
        float da = atan2f(b->dy, b->dx) - atan2f(a->dy, a->dx);
        while ( (float)M_PI < da )
        {
            da -= 2.0f * (float)M_PI;
        }
        while ( -(float)M_PI > da )
        {
            da += 2.0f * (float)M_PI;
        }
        t->line[i].curv = da / (2.0f * CURV_SPAN);
    }
    return true;
}

/**
 * @brief Every half-texel of the line stamps its band; the nearest point wins.
 *
 * Nearest by true distance from the texel's centre, kept x4 in tex[] (which
 * is scratch until the colouring pass): the lateral offset alone ties along
 * the line and would hand a texel to whichever point came first. Texel x
 * covers [x, x + 1): its centre is x + 0.5, as track_prog() reads it.
 */
static void stamp(track_t *t)
{
    const tk_def_t *d = t->def;
    const int band = d->half_w + d->verge + WALL_W + SHORE_W;
    for ( int i = 0; i < t->length; i++ )
    {
        const tk_line_t *a = &t->line[i], *b = &t->line[(i + 1) % t->length];
        for ( int h = 0; 2 > h; h++ )
        {
            const float f = 0.5f * (float)h;
            const float px = a->x + (b->x - a->x) * f, py = a->y + (b->y - a->y) * f;
            /* Right of the direction of travel, in a y-down world. */
            const float rx = -(a->dy + (b->dy - a->dy) * f), ry = a->dx + (b->dx - a->dx) * f;
            for ( int o2 = -2 * band; 2 * band >= o2; o2++ )
            {
                const float o = 0.5f * (float)o2;
                const int x = (int)floorf(px + rx * o), y = (int)floorf(py + ry * o);
                if ( ((unsigned)x >= TK_SIZE) || ((unsigned)y >= TK_SIZE) )
                {
                    continue;
                }
                const int idx = y * TK_SIZE + x;
                const float ex = (float)x + 0.5f - px, ey = (float)y + 0.5f - py;
                const int d4 = (int)(4.0f * sqrtf(ex * ex + ey * ey));
                if ( (255 > d4) && (d4 < t->tex[idx]) )
                {
                    t->tex[idx] = (uint8_t)d4;
                    const int oi = (int)lrintf(ex * rx + ey * ry);
                    t->prog[idx] = (uint16_t)i;
                    if ( 127 < oi )
                    {
                        t->off[idx] = (int8_t)(127);
                    }
                    else
                    {
                        if ( -127 > oi )
                        {
                            t->off[idx] = (int8_t)(-127);
                        }
                        else
                        {
                            t->off[idx] = (int8_t)(oi);
                        }
                    }
                }
            }
        }
    }
}

static bool in_span(const tk_feature_t *f, int s, int o)
{
    if ( (o < f->o0) || (o > f->o1) )
    {
        return false;
    }
    if ( f->s0 <= f->s1 )
    {
        return s >= f->s0 && s < f->s1;
    }
    return s >= f->s0 || s < f->s1;   /* wraps over the start line */
}

/**
 * @brief A turbo plate, a ramp and the arrows that lead to them, where the circuit has the 1.3.0's rules.
 * @return the colour, or TK_C_COUNT when none of them is here.
 */
static uint8_t plate_colour(const tk_def_t *d, int s, int o)
{
    for ( int32_t i = 0; i < d->n_features; i++ )
    {
        const tk_feature_t *f = &d->features[i];
        if ( (TK_F_BOOST != f->kind) && (TK_F_RAMP != f->kind) )
        {
            continue;
        }
        const int32_t from_mid = abs(o - (f->o0 + f->o1) / 2);
        const int32_t in = s - f->s0;
        if ( in_span(f, s, o) )
        {
            if ( TK_F_RAMP == f->kind )
            {
                return TK_C_RAMP;
            }
            if ( (2 > in) || (f->s1 - 2 <= s) || (f->o0 + 2 > o) || (f->o1 - 2 < o) )
            {
                return TK_C_PLATE_RIM;
            }
            return (uint8_t)(TK_C_PLATE1 + ((in + from_mid) / 3) % 4);   /* arrows; rd_weather() makes them run */
        }
        /* Two thin arrows on the road before it. */
        const int32_t arrow = in + 38 + from_mid;
        if ( (6 >= from_mid) && (0 > in) && (((8 <= arrow) && (12 > arrow)) || ((20 <= arrow) && (24 > arrow))) )
        {
            return TK_C_PAINT;
        }
    }
    return TK_C_COUNT;
}

static uint8_t colour(const track_t *t, int x, int y, int s, int o)
{
    const tk_def_t *d = t->def;
    const int a = abs(o), hw = d->half_w;
    const bool curvy = fabsf(t->line[s].curv) > CURVY;
    const uint32_t h = hash2(x, y);

    int kerb_w = hw;   /* the kerb's outer edge: wider where the road bends */
    if ( curvy )
    {
        kerb_w = hw + 2;
    }
    if ( kerb_w >= a )
    {
        if ( hw - 2 < a )
        {
            if ( curvy )
            {
                if ( (s / 6) & 1 )
                {
                    return TK_C_CURB_R;
                }
                else
                {
                    return TK_C_CURB_W;
                }
            }
            if ( hw - 1 < a )
            {
                return TK_C_LINE;
            }
            else
            {
                return TK_C_ASPHALT;
            }
        }
        /* The checkered line, three texels a square, six texels deep. */
        if ( 6 > s )
        {
            if ( ((s / 3) + ((o + 128) / 3)) & 1 )
            {
                return TK_C_CHECK_B;
            }
            else
            {
                return TK_C_CHECK_W;
            }
        }
        if ( 0 != d->rules )
        {
            const uint8_t c = plate_colour(d, s, o);
            if ( TK_C_COUNT != c )
            {
                return c;
            }
        }
        for ( int i = 0; i < d->n_features; i++ )
        {
            const tk_feature_t *f = &d->features[i];
            if ( (TK_F_ICE == f->kind) && in_span(f, s, o) )
            {
                if ( (h & 7) == 0 )
                {
                    return TK_C_ICE2;
                }
                else
                {
                    return TK_C_ICE;
                }
            }
            if ( (TK_F_BOOST != f->kind) || !in_span(f, s, o) )
            {
                continue;
            }
            const int mid = (f->o0 + f->o1) / 2;
            /* Chevrons pointing the way: a V of stripes. */
            if ( (((s - f->s0) + abs(o - mid)) & 7) < 4 )
            {
                return TK_C_BOOST;
            }
            else
            {
                return TK_C_BOOST2;
            }
        }
        /* The grid: a white bracket per starting slot behind the line. */
        const int behind = t->length - s;
        if ( (10 < behind) && (10 + 16 * 6 > behind) && ((behind - 10) % 16 == 0) )
        {
            const int slot = (behind - 10) / 16;
            int so;
            if ( slot & 1 )
            {
                so = hw / 2;
            }
            else
            {
                so = -hw / 2;
            }
            if ( abs(o - so) <= 5 )
            {
                return TK_C_GRID;
            }
        }
        if ( world_is(d->theme) )
        {
            const uint8_t c = world_road(d, s, o);
            if ( TK_C_COUNT != c )
            {
                return c;
            }
        }
        if ( (h & 15) == 0 )
        {
            return TK_C_ASPHALT2;
        }
        else
        {
            return TK_C_ASPHALT;
        }
    }
    if ( hw + d->verge >= a )
    {
        for ( int i = 0; i < d->n_features; i++ )
        {
            const tk_feature_t *f = &d->features[i];
            if ( (TK_F_SAND == f->kind) && in_span(f, s, o) )
            {
                if ( (h & 7) == 0 )
                {
                    return TK_C_SAND2;
                }
                else
                {
                    return TK_C_SAND;
                }
            }
        }
        if ( world_is(d->theme) )
        {
            const uint8_t c = world_verge(d, s, o);
            if ( TK_C_COUNT != c )
            {
                return c;
            }
        }
        if ( (s / 20) & 1 )
        {
            return TK_C_GRASS;
        }
        else
        {
            return TK_C_GRASS2;
        }
    }
    if ( hw + d->verge + WALL_W >= a )
    {
        if ( (s / 5) & 1 )
        {
            return TK_C_WALL_R;
        }
        else
        {
            return TK_C_WALL_W;
        }
    }
    if ( hw + d->verge + WALL_W + SHORE_W - 2 >= a )
    {
        return TK_C_SHORE;
    }
    if ( (h & 7) == 0 )
    {
        return TK_C_FOREST2;
    }
    else
    {
        return TK_C_FOREST;
    }
}

/** @brief The shortcut: sand stamped through grass and wall alike. */
static void stamp_cut(track_t *t)
{
    const tk_def_t *d = t->def;
    const int r = 9;
    for ( int i = 0; i + 1 < d->n_cut; i++ )
    {
        const float ax = d->cut[i].x, ay = d->cut[i].y, bx = d->cut[i + 1].x, by = d->cut[i + 1].y;
        const int steps = (int)(hypotf(bx - ax, by - ay) * 2.0f) + 1;
        for ( int k = 0; k <= steps; k++ )
        {
            const float px = ax + (bx - ax) * k / steps, py = ay + (by - ay) * k / steps;
            for ( int dy = -r; dy <= r; dy++ )
            {
                for ( int dx = -r; dx <= r; dx++ )
                {
                    if ( dx * dx + dy * dy > r * r )
                    {
                        continue;
                    }
                    const int x = (int)px + dx, y = (int)py + dy;
                    if ( ((unsigned)x >= TK_SIZE) || ((unsigned)y >= TK_SIZE) )
                    {
                        continue;
                    }
                    uint8_t *c = &t->tex[y * TK_SIZE + x];
                    const tk_surface_t s = track_surface_of(*c);
                    if ( (TK_ROAD == s) || (TK_CURB == s) || (TK_BOOST == s) )
                    {
                        continue;
                    }
                    if ( (hash2(x, y) & 7) == 0 )
                    {
                        *c = TK_C_SAND2;
                    }
                    else
                    {
                        *c = TK_C_SAND;
                    }
                }
            }
        }
    }
}

/** @brief Water in the infield: an ellipse, over the forest only. */
static void lake(track_t *t)
{
    const tk_def_t *d = t->def;
    if ( !d->lake_r.x || !d->lake_r.y )
    {
        return;
    }
    for ( int y = d->lake.y - d->lake_r.y; d->lake.y + d->lake_r.y >= y; y++ )
    {
        for ( int x = d->lake.x - d->lake_r.x; d->lake.x + d->lake_r.x >= x; x++ )
        {
            if ( ((unsigned)x >= TK_SIZE) || ((unsigned)y >= TK_SIZE) )
            {
                continue;
            }
            const float ex = (float)(x - d->lake.x) / d->lake_r.x, ey = (float)(y - d->lake.y) / d->lake_r.y;
            uint8_t *c = &t->tex[y * TK_SIZE + x];
            if ( (ex * ex + ey * ey > 1.0f) || (TK_OUT != track_surface_of(*c)) || (TK_C_SHORE == *c) )
            {
                continue;
            }
            /* Ripples: short dashes in rows. */
            if ( ((y % 6) == 0) && (((x + y * 3) % 14) < 5) )
            {
                *c = TK_C_WATER2;
            }
            else
            {
                *c = TK_C_WATER;
            }
        }
    }
}

/**
 * @brief Things by the track: every DECOR_STEP texels of the line, on one
 *        side then the other, on the shore strip behind the wall - never on
 *        water or by another stretch. Tyre stacks on the outside of the
 *        bends, signs along the start straight, trees and bushes elsewhere.
 */
#define DECOR_STEP 26
#define MARK_CLEAR 26   /* texels round a landmark with nothing else in them */

/** @brief A world's landmarks, first in the list so there is always room for them. */
static void landmarks(track_t *t)
{
    const tk_def_t *d = t->def;
    for ( int i = 0; (i < d->n_marks) && (TK_MAX_DECOR > t->n_decor); i++ )
    {
        if ( TK_OUT == track_surface(t, d->marks[i].x, d->marks[i].y) )
        {
            t->decor[t->n_decor++] = d->marks[i];
        }
    }
}

/** @brief Whether (x, y) is clear of every landmark. */
static bool clear_of_marks(const tk_def_t *d, float x, float y)
{
    for ( int i = 0; i < d->n_marks; i++ )
    {
        if ( MARK_CLEAR > hypotf(x - d->marks[i].x, y - d->marks[i].y) )
        {
            return false;
        }
    }
    return true;
}

static void decor(track_t *t)
{
    const tk_def_t *d = t->def;
    const float base = (float)(d->half_w + d->verge + WALL_W);
    t->n_decor = 0;
    landmarks(t);
    for ( int s = 0; s < t->length && TK_MAX_DECOR > t->n_decor; s += DECOR_STEP )
    {
        const tk_line_t *l = &t->line[s];
        const uint32_t h = hash2(s, 77);
        for ( int side = -1; 1 >= side; side += 2 )
        {
            if ( ((s / DECOR_STEP) + (0 < side)) % 2 && (h & 1) )
            {
                continue;
            }   /* thin out, unevenly */
            const float out = base + 4.0f + (float)(hash2(s, side) % (SHORE_W - 8));
            const float x = l->x - l->dy * out * side, y = l->y + l->dx * out * side;
            if ( (4 > x) || (4 > y) || (TK_SIZE - 4 <= x) || (TK_SIZE - 4 <= y) )
            {
                continue;
            }
            const uint8_t c = t->tex[(int)y * TK_SIZE + (int)x];
            if ( (TK_C_SHORE != c) || !clear_of_marks(d, x, y) )
            {
                continue;
            }
            /* Not too near another stretch of road (whose wall may be just there). */
            if ( (TK_NO_PROG != t->prog[(int)y * TK_SIZE + (int)x]) && (abs(t->off[(int)y * TK_SIZE + (int)x]) < base + 4) )
            {
                continue;
            }
            uint8_t kind;
            const bool outside = (0.012f < l->curv && 0 > side) || (-0.012f > l->curv && 0 < side);
            if ( outside && (h & 2) )
            {
                kind = TK_D_TYRES;
            }
            else if ( (420 > s) || (t->length - 160 < s) )
            {
                if ( (h >> 3) % 3 == 0 )
                {
                    kind = TK_D_SIGN;
                }
                else
                {
                    kind = TK_D_TREE;
                }
            }
            else
            {
                if ( (h >> 3) % 4 == 0 )
                {
                    kind = TK_D_BUSH;
                }
                else
                {
                    kind = TK_D_TREE;
                }
            }
            t->decor[t->n_decor++] = (tk_decor_t)
            {
                (int16_t)x, (int16_t)y, kind
            }
            ;
            if ( TK_MAX_DECOR <= t->n_decor )
            {
                break;
            }
        }
    }
}

/**
 * @brief The stamp leaves single texels it never touched on the outside of the bends (the points of the line fan out
 *        there): solid, and alone in the grass, a kart caught on them. Each takes after the texel before it.
 */
static void fill_pinholes(track_t *t)
{
    for ( int32_t y = 1; TK_SIZE - 1 > y; y++ )
    {
        uint16_t *row = &t->prog[y * TK_SIZE];
        int8_t *off = &t->off[y * TK_SIZE];
        for ( int32_t x = 1; TK_SIZE - 1 > x; x++ )
        {
            if ( TK_NO_PROG != row[x] )
            {
                continue;
            }
            int32_t from = 0;
            if ( (TK_NO_PROG != row[x - 1]) && (TK_NO_PROG != row[x + 1]) )
            {
                from = -1;
            }
            else if ( (TK_NO_PROG != row[x - TK_SIZE]) && (TK_NO_PROG != row[x + TK_SIZE]) )
            {
                from = -TK_SIZE;
            }
            else
            {
                continue;   /* beyond the walls */
            }
            row[x] = row[x + from];
            off[x] = off[x + from];
        }
    }
}

bool track_build(track_t *t, const tk_def_t *def)
{
    t->def = def;
    if ( !sample_line(t) )
    {
        return false;
    }
    for ( size_t i = 0; (size_t)TK_SIZE * TK_SIZE > i; i++ )
    {
        t->prog[i] = TK_NO_PROG;
    }
    memset(t->off, 0, (size_t)TK_SIZE * TK_SIZE);
    memset(t->tex, 0xFF, (size_t)TK_SIZE * TK_SIZE);
    stamp(t);
    fill_pinholes(t);
    /* A world's ground pattern is worked out in the room the line leaves at its end: a lap is far shorter. */
    uint8_t *tile = NULL;
    if ( world_is(def->theme) && (sizeof(tk_line_t) * (size_t)(TK_MAX_LINE - t->length) >= WORLD_TILE * WORLD_TILE) )
    {
        tile = (uint8_t *)&t->line[TK_MAX_LINE] - WORLD_TILE * WORLD_TILE;
        world_tile(def->theme, tile);
    }
    for ( int y = 0; TK_SIZE > y; y++ )
    {
        for ( int x = 0; TK_SIZE > x; x++ )
        {
            const int idx = y * TK_SIZE + x;
            const uint16_t p = t->prog[idx];
            const bool beyond = (TK_NO_PROG == p) || (def->half_w + def->verge + WALL_W + SHORE_W - 2 < abs(t->off[idx]));
            if ( (NULL != tile) && beyond )
            {
                t->tex[idx] = tile[(y % WORLD_TILE) * WORLD_TILE + x % WORLD_TILE];
            }
            else if ( TK_NO_PROG == p )
            {
                if ( (hash2(x, y) & 7) == 0 )
                {
                    t->tex[idx] = TK_C_FOREST2;
                }
                else
                {
                    t->tex[idx] = TK_C_FOREST;
                }
            }
            else
            {
                t->tex[idx] = colour(t, x, y, p, t->off[idx]);
            }
        }
    }
    stamp_cut(t);
    lake(t);
    decor(t);
    return true;
}

tk_surface_t track_surface_of(uint8_t c)
{
    switch ( c )
    {
    case TK_C_ASPHALT: case TK_C_ASPHALT2: case TK_C_LINE: case TK_C_CHECK_B: case TK_C_CHECK_W: case TK_C_GRID:
    case TK_C_LANE: case TK_C_GLOW1: case TK_C_GLOW2: case TK_C_GLOW3: case TK_C_GLOW4:
        return TK_ROAD;
    case TK_C_CURB_R: case TK_C_CURB_W: return TK_CURB;
    case TK_C_GRASS: case TK_C_GRASS2: case TK_C_VERGE: return TK_GRASS;
    case TK_C_SAND: case TK_C_SAND2: return TK_SAND;
    case TK_C_PLATE1: case TK_C_PLATE2: case TK_C_PLATE3: case TK_C_PLATE4: return TK_BOOST;
    case TK_C_PLATE_RIM: case TK_C_RAMP: case TK_C_PAINT: return TK_ROAD;
    case TK_C_BOOST: case TK_C_BOOST2: return TK_BOOST;
    case TK_C_ICE: case TK_C_ICE2: return TK_ICE;
    case TK_C_WALL_R: case TK_C_WALL_W: return TK_WALL;
    default: return TK_OUT;
    }
}

tk_surface_t track_surface(const track_t *t, float x, float y)
{
    if ( !(0.0f <= x && 0.0f <= y && TK_SIZE > x && TK_SIZE > y) )
    {
        return TK_OUT;
    }
    return track_surface_of(t->tex[(int)y * TK_SIZE + (int)x]);
}

uint16_t track_prog(const track_t *t, float x, float y)
{
    if ( !(0.0f <= x && 0.0f <= y && TK_SIZE > x && TK_SIZE > y) )
    {
        return TK_NO_PROG;
    }
    return t->prog[(int)y * TK_SIZE + (int)x];
}

int track_offset(const track_t *t, float x, float y)
{
    if ( !(0.0f <= x && 0.0f <= y && TK_SIZE > x && TK_SIZE > y) )
    {
        return 0;
    }
    return t->off[(int)y * TK_SIZE + (int)x];
}

float track_ramp_top(const tk_feature_t *f)
{
    return TK_RAMP_H * (float)(f->s1 - f->s0) / (float)TK_RAMP_LEN;
}

const tk_feature_t *track_ramp(const track_t *t, float x, float y)
{
    if ( !(0.0f <= x && 0.0f <= y && TK_SIZE > x && TK_SIZE > y) )
    {
        return NULL;
    }
    const int32_t idx = (int32_t)y * TK_SIZE + (int32_t)x;
    if ( TK_C_RAMP != t->tex[idx] )
    {
        return NULL;
    }
    for ( int32_t i = 0; i < t->def->n_features; i++ )
    {
        const tk_feature_t *f = &t->def->features[i];
        if ( (TK_F_RAMP == f->kind) && in_span(f, t->prog[idx], t->off[idx]) )
        {
            return f;
        }
    }
    return NULL;
}

float track_height(const track_t *t, float x, float y)
{
    const tk_feature_t *f = track_ramp(t, x, y);
    if ( NULL == f )
    {
        return 0.0f;
    }
    return track_ramp_top(f) * (float)(track_prog(t, x, y) - f->s0 + 1) / (float)(f->s1 - f->s0);
}

const tk_line_t *track_at(const track_t *t, int s)
{
    s %= t->length;
    if ( 0 > s )
    {
        s += t->length;
    }
    return &t->line[s];
}
