/* SPDX-License-Identifier: GPL-3.0-or-later */
/**
 * @file net.c
 * @brief Multiplayer's rules: the input feeds, the host's race, the wire,
 *        a Dot's own kart replayed, the others interpolated (see net.h).
 */
#include "net.h"

#include <math.h>
#include <string.h>

#include "ai.h"

/* The snapshot's layout counts on these: a bit per box in a 16-bit mask, per seed in 48 bits, six racers. */
_Static_assert(ITEM_MAX_BOXES <= 16, "the boxes' mask is 16 bits");
_Static_assert(ITEM_MAX_SEEDS <= 48, "the seeds' mask is 48 bits");
_Static_assert(ITEM_MAX_SHOTS <= 16, "a shot's slot travels in 4 bits");
_Static_assert(RACE_KARTS == 6 && NET_PLAYERS <= RACE_KARTS, "a snapshot of six racers fits in 240 bytes");

#define F_HAVE 1u   /* the input arrived */
#define F_USED 2u   /* the race took this tick */

#define TELEPORT   40.0f    /* texels: a jump this big is not slid over (a respawn, a shot slot reused) */
#define OWED_TAU   0.12f    /* seconds: the screen pays back a correction this fast */
#define OWED_SNAP  48.0f    /* a correction this big is taken at once */
#define OWED_RATE  150.0f   /* texels a second, at most */
#define EXTRAP_MAX 6.0f     /* ticks a kart is carried on past the newest snapshot */
#define REPLAY_MAX 90       /* ticks: a longer gap is not replayed (the host's word is shown as it is) */

/* ---- little helpers ------------------------------------------------------------------------------ */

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

typedef struct { uint8_t *b; size_t n; size_t cap; bool bad; } wr_t;
typedef struct { const uint8_t *b; size_t n; size_t len; bool bad; } rd_t;

static void w8(wr_t *w, uint8_t v)
{
    if ( w->n + 1 > w->cap )
    {
        w->bad = true;
        return;
    }
    w->b[w->n++] = v;
}
static void w16(wr_t *w, uint16_t v)
{
    w8(w, (uint8_t)v);
    w8(w, (uint8_t)(v >> 8));
}
static void w32(wr_t *w, uint32_t v)
{
    w16(w, (uint16_t)v);
    w16(w, (uint16_t)(v >> 16));
}
static void w64(wr_t *w, uint64_t v)
{
    w32(w, (uint32_t)v);
    w32(w, (uint32_t)(v >> 32));
}
static void wf(wr_t *w, float f)
{
    uint32_t u;
    memcpy(&u, &f, 4);
    w32(w, u);
}

static uint8_t r8(rd_t *r)
{
    if ( r->n + 1 > r->len )
    {
        r->bad = true;
        return 0;
    }
    return r->b[r->n++];
}
static uint16_t r16(rd_t *r)
{
    const uint16_t lo = r8(r);
    return (uint16_t)(lo | (uint16_t)(r8(r) << 8));
}
static uint32_t r32(rd_t *r)
{
    const uint32_t lo = r16(r);
    return lo | ((uint32_t)r16(r) << 16);
}
static uint64_t r64(rd_t *r)
{
    const uint64_t lo = r32(r);
    return lo | ((uint64_t)r32(r) << 32);
}
static float rf(rd_t *r)
{
    const uint32_t u = r32(r);
    float f;
    memcpy(&f, &u, 4);
    if ( isfinite(f) )
    {
        return f;
    }
    else
    {
        return r->bad = true, 0.0f;
    }
}

/* Angles in 1/65536 of a turn, times in centiseconds. */
/** @brief A far kart in 32 bits: x and y in 1/8 texel (13 bits each), the speed in steps of 5 from -60 (6 bits). */
static uint32_t qfar(float x, float y, float speed)
{
    const uint32_t qx = (uint32_t)clampf(roundf(x * 8.0f), 0.0f, 8191.0f);
    const uint32_t qy = (uint32_t)clampf(roundf(y * 8.0f), 0.0f, 8191.0f);
    return qx | (qy << 13) | ((uint32_t)clampf(roundf((speed + 60.0f) / 5.0f), 0.0f, 63.0f) << 26);
}

/** @brief A shot's place in 24 bits: 1/4 texel. */
static uint32_t qspot(float x, float y)
{
    return (uint32_t)clampf(roundf(x * 4.0f), 0.0f, 4095.0f) | ((uint32_t)clampf(roundf(y * 4.0f), 0.0f, 4095.0f) << 12);
}

static uint16_t qang(float a)
{
    float t = a / (2.0f * (float)M_PI);
    t -= floorf(t);
    return (uint16_t)((uint32_t)(t * 65536.0f) & 0xFFFFu);
}
static float uqang(uint16_t v)
{
    return wrap_pi((float)v * (2.0f * (float)M_PI / 65536.0f));
}
static uint16_t qcs(float s)
{
    return (uint16_t)clampf(roundf(s * 100.0f), 0.0f, 65535.0f);
}

/* ---- inputs -------------------------------------------------------------------------------------- */

uint8_t net_input_pack(const kart_input_t *in)
{
    uint8_t b = 0;
    if ( -0.5f > in->steer )
    {
        b |= NET_IN_LEFT;
    }
    if ( 0.5f < in->steer )
    {
        b |= NET_IN_RIGHT;
    }
    if ( in->gas )
    {
        b |= NET_IN_GAS;
    }
    if ( in->brake )
    {
        b |= NET_IN_BRAKE;
    }
    if ( in->hop )
    {
        b |= NET_IN_HOP;
    }
    if ( in->use )
    {
        b |= NET_IN_USE;
    }
    return b;
}

kart_input_t net_input_unpack(uint8_t b)
{
    kart_input_t in = { 0 };
    if ( b & NET_IN_LEFT )
    {
        in.steer -= 1.0f;
    }
    if ( b & NET_IN_RIGHT )
    {
        in.steer += 1.0f;
    }
    in.gas = (b & NET_IN_GAS) != 0;
    in.brake = (b & NET_IN_BRAKE) != 0;
    in.hop = (b & NET_IN_HOP) != 0;
    in.use = (b & NET_IN_USE) != 0;
    return in;
}

void net_feed_init(net_feed_t *f)
{
    memset(f, 0, sizeof *f);
}

void net_feed_put(net_feed_t *f, uint32_t tick, uint8_t bits)
{
    if ( 0 == tick )
    {
        return;
    }
    /* Far ahead of what the race has taken: not an input of this race (a guest is at most D plus a stall ahead). */
    if ( f->consumed + NET_FEED_AHEAD < tick )
    {
        return;
    }
    if ( (f->newest > tick) && (f->newest - tick >= NET_RING) )
    {
        return;
    }   /* older than anything kept */
    const int i = (int)(tick % NET_RING);
    if ( f->ring.tick[i] == tick )
    {
        if ( f->ring.flags[i] & F_HAVE )
        {
            return;
        }   /* a repeat */
        if ( f->ring.flags[i] & F_USED )
        {
            /* It came after the race took its tick: the steering is gone, a press of the item is not. */
            f->ring.flags[i] |= F_HAVE;
            f->late++;
            if ( (bits & NET_IN_USE) && (3 > f->pending_use) )
            {
                f->pending_use++;
            }
            return;
        }
    }
    else if ( tick <= f->consumed )
    {
        return;   /* a slot reused long ago */
    }
    f->ring.tick[i] = tick;
    f->ring.bits[i] = bits;
    f->ring.flags[i] = F_HAVE;
    if ( tick > f->newest )
    {
        f->newest = tick;
    }
}

uint8_t net_feed_take(net_feed_t *f, uint32_t want)
{
    bool got = false, use = false;
    uint8_t steer = f->held;
    while ( f->consumed < want )
    {
        const uint32_t t = ++f->consumed;
        const int i = (int)(t % NET_RING);
        if ( (f->ring.tick[i] == t) && (f->ring.flags[i] & F_HAVE) )
        {
            steer = f->ring.bits[i] & (uint8_t)~NET_IN_USE;
            if ( f->ring.bits[i] & NET_IN_USE )
            {
                if ( use && (3 > f->pending_use) )
                {
                    f->pending_use++;
                }   /* two presses in one tick (D shrank): one waits */
                use = true;
            }
            got = true;
        }
        else
        {
            f->ring.tick[i] = t;
            f->ring.bits[i] = 0;
            f->ring.flags[i] = 0;   /* the slot's last occupant is not this tick's input */
            f->missing++;
        }
        f->ring.flags[i] |= F_USED;
    }
    if ( got )
    {
        f->held = steer;
    }
    /* An input long missing (a guest out of reach): let go of everything rather than drive blind on a held gas. */
    if ( !got && (f->newest + 30u < want) )
    {
        f->held = 0;
    }
    if ( !use && f->pending_use )
    {
        f->pending_use--;
        use = true;
    }
    if ( use )
    {
        return (uint8_t)(f->held | NET_IN_USE);
    }
    else
    {
        return (uint8_t)(f->held | 0);
    }
}

/* ---- the link ---------------------------------------------------------------------------------- */

int net_delay_for(uint32_t rtt_us, uint32_t jitter_us)
{
    /* The one-way trip, twice the jitter, and the wait for the host's next frame, which is when the link is served
     * (up to ~20 ms at 50 fps): an input that misses its tick costs the guest a correction. */
    const uint32_t need = rtt_us / 2u + 2u * jitter_us + 20000u;
    int d = (int)((need + NET_STEP_US - 1u) / NET_STEP_US);
    if ( 1 > d )
    {
        return 1;
    }
    else if ( NET_DELAY_MAX < d )
    {
        return NET_DELAY_MAX;
    }
    else
    {
        return d;
    }
}

int32_t net_tick_at(int64_t now_us, int64_t t0_us)
{
    if ( now_us < t0_us )
    {
        return 0;
    }
    const int64_t k = (now_us - t0_us) / NET_STEP_US;
    if ( 0x7FFFFFFF < k )
    {
        return 0x7FFFFFFF;
    }
    else
    {
        return (int32_t)k;
    }
}

/* ---- small messages ------------------------------------------------------------------------------ */

size_t net_input_encode(uint8_t *buf, uint8_t slot, uint8_t race_id, uint32_t last, const uint8_t *bits, int n)
{
    if ( NET_REDUNDANT < n )
    {
        bits += n - NET_REDUNDANT;
        n = NET_REDUNDANT;
    }
    wr_t w = { buf, 0, NET_MAX_BYTES, false };
    w8(&w, NET_VERSION);
    w8(&w, slot);
    w8(&w, race_id);
    w32(&w, last);
    w8(&w, (uint8_t)n);
    for ( int i = 0; i < n; i++ )
    {
        w8(&w, bits[i]);
    }
    if ( w.bad )
    {
        return 0;
    }
    else
    {
        return w.n;
    }
}

bool net_input_decode(const uint8_t *buf, size_t len, uint8_t race_id, uint8_t *slot, net_feed_t *f)
{
    rd_t r = { buf, 0, len, false };
    if ( r8(&r) != NET_VERSION )
    {
        return false;
    }
    const uint8_t s = r8(&r);
    const uint8_t race = r8(&r);
    const uint32_t last = r32(&r);
    const uint8_t n = r8(&r);
    if ( r.bad || (0 == s) || (NET_PLAYERS <= s) || (NET_REDUNDANT < n) || (r.n + n != len) || (last < n) )
    {
        return false;
    }
    if ( race != race_id )
    {
        return false;
    }   /* the race before's, still in the air: its ticks are not this race's */
    *slot = s;
    if ( f )
    {
        for ( int i = 0; i < n; i++ )
        {
            net_feed_put(f, last - (uint32_t)(n - 1 - i), buf[r.n + (size_t)i]);
        }
    }
    return true;
}

static void room_write(wr_t *w, const net_room_t *r)
{
    w8(w, r->racing);
    w8(w, r->cup_mode);
    w8(w, r->cup);
    w8(w, r->circuit);
    w8(w, r->cc);
    w8(w, r->people);
    w8(w, r->race_id);
    w8(w, r->round);
    for ( int i = 0; RACE_KARTS > i; i++ )
    {
        w8(w, r->points[i]);
    }
}

static void room_read(rd_t *rd, net_room_t *r)
{
    r->racing = r8(rd);
    r->cup_mode = r8(rd);
    r->cup = r8(rd);
    r->circuit = r8(rd);
    r->cc = r8(rd);
    r->people = r8(rd);
    r->race_id = r8(rd);
    r->round = r8(rd);
    for ( int i = 0; RACE_KARTS > i; i++ )
    {
        r->points[i] = r8(rd);
    }
    if ( (NET_ROOM_STANDINGS < r->racing) || (RACE_150CC < r->cc) || !(r->people & 1u) || ((1u << NET_PLAYERS) <= r->people) )
    {
        rd->bad = true;
    }
}

size_t net_room_encode(uint8_t *buf, const net_room_t *r)
{
    wr_t w = { buf, 0, NET_MAX_BYTES, false };
    w8(&w, NET_VERSION);
    room_write(&w, r);
    if ( w.bad )
    {
        return 0;
    }
    else
    {
        return w.n;
    }
}

bool net_room_decode(const uint8_t *buf, size_t len, net_room_t *r)
{
    rd_t rd = { buf, 0, len, false };
    if ( r8(&rd) != NET_VERSION )
    {
        return false;
    }
    net_room_t x;
    room_read(&rd, &x);
    if ( rd.bad || (rd.n != len) )
    {
        return false;
    }
    *r = x;
    return true;
}

size_t net_start_encode(uint8_t *buf, const net_start_t *s)
{
    wr_t w = { buf, 0, NET_MAX_BYTES, false };
    w8(&w, NET_VERSION);
    room_write(&w, &s->room);
    w8(&w, s->circuit);
    w32(&w, s->seed);
    w64(&w, (uint64_t)s->t0_us);
    if ( w.bad )
    {
        return 0;
    }
    else
    {
        return w.n;
    }
}

bool net_start_decode(const uint8_t *buf, size_t len, net_start_t *s)
{
    rd_t rd = { buf, 0, len, false };
    if ( r8(&rd) != NET_VERSION )
    {
        return false;
    }
    net_start_t x;
    room_read(&rd, &x.room);
    x.circuit = r8(&rd);
    x.seed = r32(&rd);
    x.t0_us = (int64_t)r64(&rd);
    if ( rd.bad || (rd.n != len) )
    {
        return false;
    }
    *s = x;
    return true;
}

/* ---- the host ----------------------------------------------------------------------------------------- */

void net_host_start(net_host_t *h, const track_t *t, race_cc_t cc, uint32_t seed, uint8_t people, uint8_t race_id)
{
    memset(h, 0, sizeof *h);
    race_init(&h->race, t, cc, seed);
    h->people = (uint8_t)(people & ((1u << NET_PLAYERS) - 1u) & ((1u << RACE_KARTS) - 1u));
    race_people(&h->race, h->people, h->in);
    for ( int s = 0; NET_PLAYERS > s; s++ )
    {
        net_feed_init(&h->feed[s]);
    }
    h->delay = 1;
    h->race_id = race_id;
}

void net_host_link(net_host_t *h, uint32_t rtt_us, uint32_t jitter_us)
{
    const int want = net_delay_for(rtt_us, jitter_us);
    /* D moves a tick at a time, at most every half second: a jump would make the race take two inputs at once or
     * hold one, and a guest's replay would see it as a correction. */
    if ( (want != h->delay) && (h->tick - h->delay_at >= 30u) )
    {
        if ( want > h->delay )
        {
            h->delay += 1;
        }
        else
        {
            h->delay += -1;
        }
        h->delay_at = h->tick;
    }
}

void net_host_leave(net_host_t *h, int slot)
{
    if ( (0 >= slot) || (NET_PLAYERS <= slot) || !(h->people & (1u << slot)) )
    {
        return;
    }
    h->people &= (uint8_t)~(1u << slot);
    racer_t *x = &h->race.r[slot];
    x->cpu = true;   /* a rival drives it home; race_people_done stops waiting for it */
    /* Handed over at a standstill (it coasted, nobody at the wheel), it may face a wall a rival cannot back off:
     * it starts again from the middle of the road, pointing the right way. */
    if ( (fabsf(x->k.speed) < 20.0f) && h->race.t )
    {
        const tk_line_t *g = track_at(h->race.t, x->prog);
        kart_place(&x->k, g->x, g->y, atan2f(g->dy, g->dx));
        x->stuck = 0.0f;
    }
}

static int pair_bit(int i, int j)
{
    return i * RACE_KARTS + j;
}

void net_host_step(net_host_t *h)
{
    race_t *r = &h->race;
    const uint32_t tick = ++h->tick;
    uint32_t want;
    if ( (uint32_t)h->delay < tick )
    {
        want = tick - (uint32_t)h->delay;
    }
    else
    {
        want = 0;
    }
    for ( int s = 1; NET_PLAYERS > s && s < r->n; s++ )
    {
        if ( (h->people & (1u << s)) && (h->feed[s].newest + NET_SILENT_TICKS < tick) )
        {
            net_host_leave(h, s);
            h->silent |= (uint8_t)(1u << s);
        }
    }
    for ( int s = 0; NET_PLAYERS > s && s < r->n; s++ )
    {
        if ( !(h->people & (1u << s)) )
        {
            continue;
        }
        if ( want )
        {
            h->in[s] = net_input_unpack(net_feed_take(&h->feed[s], want));
        }
        else
        {
            h->in[s] = (kart_input_t)
            {
                0
            }
            ;
        }
    }
    /* Before: who was spinning, which shots flew where. */
    float spin0[RACE_KARTS];
    for ( int i = 0; i < r->n; i++ )
    {
        spin0[i] = r->r[i].k.spin;
    }
    item_shot_t shots0[ITEM_MAX_SHOTS];
    memcpy(shots0, r->items.shots, sizeof shots0);
    const uint8_t phase0 = r->phase;

    uint32_t kev, iev;
    (void)race_step(r, &h->in[0], NET_STEP, &kev, &iev);

    /* After: the counters a guest hears its hits, its shots and its bumps by. */
    bool spun[RACE_KARTS] = { false };
    for ( int i = 0; i < r->n; i++ )
    {
        spun[i] = 0.0f >= spin0[i] && 0.0f < r->r[i].k.spin && RACE_RUNNING == phase0;
    }
    for ( int n = 0; ITEM_MAX_SHOTS > n; n++ )
    {
        const item_shot_t *o = &shots0[n];
        if ( (IT_NONE == o->kind) || (r->items.shots[n].kind == o->kind) )
        {
            continue;
        }   /* still flying (or never was) */
        if ( (IT_NONE != r->items.shots[n].kind) && (r->items.shots[n].age < o->age) )
        {
            continue;
        }   /* reused: a new one */
        for ( int i = 0; i < r->n; i++ )
        {
            if ( !spun[i] )
            {
                continue;
            }
            const float dx = r->r[i].k.x - o->x, dy = r->r[i].k.y - o->y;
            if ( dx * dx + dy * dy > 14.0f * 14.0f )
            {
                continue;
            }
            h->count[i].hit++;
            if ( (o->owner != i) && (RACE_KARTS > o->owner) )
            {
                h->count[o->owner].struck++;
            }
            spun[i] = false;   /* one shot, one hit */
            break;
        }
    }
    for ( int i = 0; i < r->n; i++ )
    {
        if ( spun[i] )
        {
            h->count[i].hit++;
        }   /* a golden seed's bump */
    }
    const float touch = 2.0f * KART_RADIUS + 0.05f;
    uint64_t pairs = 0;
    for ( int i = 0; i < r->n; i++ )
    {
        for ( int j = i + 1; j < r->n; j++ )
        {
            const float dx = r->r[i].k.x - r->r[j].k.x, dy = r->r[i].k.y - r->r[j].k.y;
            if ( dx * dx + dy * dy > touch * touch )
            {
                continue;
            }
            const uint64_t bit = 1ull << pair_bit(i, j);
            pairs |= bit;
            if ( !(h->touch_pairs & bit) )
            {
                h->count[i].bump++;
                h->count[j].bump++;
            }
        }
    }
    h->touch_pairs = pairs;
}

/** @brief A racer as it travels to everyone. */
static net_far_t far_of(const racer_t *x)
{
    const kart_t *k = &x->k;
    net_far_t f = { .x = k->x, .y = k->y, .angle = k->angle, .speed = k->speed, .surface = k->surface,
                    .place = x->place, .lap = 0U, .finished = x->finished, .cpu = x->cpu, .finish_cs = 0U,
                    .z = k->z, .air = k->air, .trick = 0 != k->trick, .slip = 0.5f * KART_SLIP_TIME < k->slip };
    /* The lap travels in a byte. */
    if ( 255 < x->lap )
    {
        f.lap = 255U;
    }
    else if ( 0 < x->lap )
    {
        f.lap = (uint8_t)x->lap;
    }
    if ( x->finished )
    {
        f.finish_cs = qcs(x->finish_time);
    }
    if ( 0 > k->drift )
    {
        f.fx |= NET_FX_DRIFT_L;
    }
    if ( 0 < k->drift )
    {
        f.fx |= NET_FX_DRIFT_R;
    }
    const int c = kart_charge_level(k);
    if ( 1 == c )
    {
        f.fx |= NET_FX_BLUE;
    }
    if ( 2 == c )
    {
        f.fx |= NET_FX_ORANGE;
    }
    if ( 0.0f < k->boost )
    {
        f.fx |= NET_FX_BOOST;
    }
    if ( 0.0f < k->star )
    {
        f.fx |= NET_FX_STAR;
    }
    if ( 0.0f < k->spin )
    {
        f.fx |= NET_FX_SPIN;
    }
    if ( 0.0f < k->hop )
    {
        f.fx |= NET_FX_HOP;
    }
    return f;
}

/** @brief A far kart's surface and what it is up to, a bit each. */
static uint8_t far_state(const net_far_t *f)
{
    uint8_t b = f->surface & 7u;
    if ( f->finished )
    {
        b |= 8u;
    }
    if ( f->cpu )
    {
        b |= 16u;
    }
    if ( f->air )
    {
        b |= 32u;
    }
    if ( f->trick )
    {
        b |= 64u;
    }
    if ( f->slip )
    {
        b |= 128u;
    }
    return b;
}

/** @brief The snapshot @p slot gets, as a struct (the host's own view reads it as it is). */
static void host_snap(const net_host_t *h, int slot, net_snap_t *s)
{
    const race_t *r = &h->race;
    memset(s, 0, sizeof *s);
    s->race_id = h->race_id;
    s->tick = h->tick;
    s->acked = h->feed[slot].consumed;
    s->delay = (uint8_t)h->delay;
    s->phase = r->phase;
    s->finishers = r->finishers;
    s->clock = r->clock;
    s->me = r->r[slot];
    s->count = h->count[slot];
    for ( int i = 0; i < r->n; i++ )
    {
        s->far[i] = far_of(&r->r[i]);
    }
    for ( int n = 0; ITEM_MAX_SHOTS > n; n++ )
    {
        const item_shot_t *o = &r->items.shots[n];
        s->shots[n] = (net_shot_t)
        {
            .kind = o->kind, .x = o->x, .y = o->y
        }
        ;
        if ( IT_NONE != o->kind )
        {
            s->n_shots++;
        }
    }
    for ( int b = 0; b < r->items.n_boxes; b++ )
    {
        if ( 0.0f >= r->items.boxes[b].t )
        {
            s->boxes |= (uint16_t)(1u << b);
        }
    }
    for ( int d = 0; d < r->items.n_seeds; d++ )
    {
        if ( 0.0f >= r->items.seeds[d].t )
        {
            s->seeds |= 1ull << d;
        }
    }
}

void net_host_snap(const net_host_t *h, int slot, net_snap_t *s)
{
    host_snap(h, slot, s);
}

size_t net_snap_encode(const net_host_t *h, int slot, uint8_t *buf)
{
    net_snap_t s;
    host_snap(h, slot, &s);
    wr_t w = { buf, 0, NET_MAX_BYTES, false };
    w8(&w, NET_VERSION);
    w8(&w, s.race_id);
    w32(&w, s.tick);
    w32(&w, s.acked);
    w8(&w, s.delay);
    w8(&w, s.phase);
    w8(&w, s.finishers);
    wf(&w, s.clock);
    /* Mine, in full: the replay starts from exactly the host's floats. */
    const racer_t *x = &s.me;
    const kart_t *k = &x->k;
    const float kf[NET_KART_F] = { k->x, k->y, k->angle, k->speed, k->vx, k->vy, k->steer, k->charge, k->boost, k->boost_k,
                                   k->hop, k->spin, k->star, k->z, k->vz, k->air_t, k->tap };
    for ( int i = 0; NET_KART_F > i; i++ )
    {
        wf(&w, kf[i]);
    }
    w8(&w, (uint8_t)k->drift);
    w8(&w, k->seeds);
    w8(&w, (uint8_t)(k->surface | (k->trick << 7)));
    uint8_t held = (uint8_t)(k->wall << 1);   /* the contact with a wall goes on in the replay */
    if ( k->hop_held )
    {
        held |= 1u;
    }
    if ( k->air )
    {
        held |= 64u;
    }
    if ( k->tap_ok )
    {
        held |= 128u;
    }
    w8(&w, held);
    w8(&w, (uint8_t)clampf(k->slip * 160.0f, 0.0f, 255.0f));   /* for the eyes: the host counts it */
    wf(&w, x->gas_from);
    wf(&w, x->roll);
    w8(&w, x->item);
    w8(&w, x->stock);
    w8(&w, x->place);
    w8(&w, x->finished);
    w8(&w, (uint8_t)clampf(x->wrong * 20.0f, 0.0f, 255.0f));
    if ( 0 > x->lap )
    {
        w8(&w, (uint8_t)(0));
    }
    else
    {
        if ( 255 < x->lap )
        {
            w8(&w, (uint8_t)(255));
        }
        else
        {
            w8(&w, (uint8_t)(x->lap));
        }
    }
    w16(&w, qcs(x->finish_time));
    w16(&w, qcs(x->last_lap));
    w16(&w, qcs(x->best_lap));
    w16(&w, qcs(x->lap_t0));
    w16(&w, qcs(x->place_at));
    w8(&w, s.count.hit);
    w8(&w, s.count.struck);
    w8(&w, s.count.bump);
    /* The others. */
    for ( int i = 0; i < h->race.n; i++ )
    {
        if ( i == slot )
        {
            continue;
        }
        const net_far_t *f = &s.far[i];
        w32(&w, qfar(f->x, f->y, f->speed));
        w16(&w, qang(f->angle));
        w8(&w, (uint8_t)clampf(roundf(f->z * 8.0f), 0.0f, 255.0f));
        w8(&w, f->fx);
        w8(&w, far_state(f));
        w8(&w, (uint8_t)((f->place & 7u) | (uint8_t)(clampf((float)f->lap, 0.0f, 31.0f)) << 3));
        w16(&w, f->finish_cs);
    }
    w8(&w, s.n_shots);
    for ( int n = 0; ITEM_MAX_SHOTS > n; n++ )
    {
        const net_shot_t *o = &s.shots[n];
        if ( IT_NONE == o->kind )
        {
            continue;
        }
        if ( IT_ACORN == o->kind )
        {
            w8(&w, (uint8_t)(n | 0x20u));
        }
        else
        {
            w8(&w, (uint8_t)(n | 0x10u));
        }
        const uint32_t at = qspot(o->x, o->y);
        w16(&w, (uint16_t)at);
        w8(&w, (uint8_t)(at >> 16));
    }
    w16(&w, s.boxes);
    for ( int b = 0; 6 > b; b++ )
    {
        w8(&w, (uint8_t)(s.seeds >> (8 * b)));
    }
    if ( w.bad )
    {
        return 0;
    }
    else
    {
        return w.n;
    }
}

bool net_snap_decode(const uint8_t *buf, size_t len, int slot, net_snap_t *out)
{
    if ( (0 > slot) || (RACE_KARTS <= slot) )
    {
        return false;
    }
    rd_t r = { buf, 0, len, false };
    if ( r8(&r) != NET_VERSION )
    {
        return false;
    }
    net_snap_t s;
    memset(&s, 0, sizeof s);
    s.race_id = r8(&r);
    s.tick = r32(&r);
    s.acked = r32(&r);
    s.delay = r8(&r);
    s.phase = r8(&r);
    s.finishers = r8(&r);
    s.clock = rf(&r);
    racer_t *x = &s.me;
    kart_t *k = &x->k;
    float kf[NET_KART_F];
    for ( int i = 0; NET_KART_F > i; i++ )
    {
        kf[i] = rf(&r);
    }
    k->x = kf[0]; k->y = kf[1]; k->angle = kf[2]; k->speed = kf[3]; k->vx = kf[4]; k->vy = kf[5]; k->steer = kf[6];
    k->charge = kf[7]; k->boost = kf[8]; k->boost_k = kf[9]; k->hop = kf[10]; k->spin = kf[11]; k->star = kf[12];
    k->z = kf[13]; k->vz = kf[14]; k->air_t = kf[15]; k->tap = kf[16];
    k->drift = (int8_t)r8(&r);
    k->seeds = r8(&r);
    const uint8_t under = r8(&r);
    k->surface = under & 7u;
    k->trick = under >> 7;
    const uint8_t held = r8(&r);
    k->hop_held = (held & 1u) != 0;
    k->wall = (held >> 1) & 31u;
    k->air = (held & 64u) != 0;
    k->tap_ok = (held & 128u) != 0;
    k->slip = (float)r8(&r) / 160.0f;
    x->gas_from = rf(&r);
    x->roll = rf(&r);
    x->item = r8(&r);
    x->stock = r8(&r);
    x->place = r8(&r);
    x->finished = r8(&r) != 0;
    x->wrong = (float)r8(&r) / 20.0f;
    x->lap = r8(&r);
    x->finish_time = (float)r16(&r) / 100.0f;
    x->last_lap = (float)r16(&r) / 100.0f;
    x->best_lap = (float)r16(&r) / 100.0f;
    x->lap_t0 = (float)r16(&r) / 100.0f;
    x->place_at = (float)r16(&r) / 100.0f;
    x->who = (uint8_t)slot;
    s.count.hit = r8(&r);
    s.count.struck = r8(&r);
    s.count.bump = r8(&r);
    for ( int i = 0; RACE_KARTS > i; i++ )
    {
        if ( i == slot )
        {
            continue;
        }
        net_far_t *f = &s.far[i];
        const uint32_t at = r32(&r);
        f->x = (float)(at & 8191u) / 8.0f;
        f->y = (float)((at >> 13) & 8191u) / 8.0f;
        f->speed = (float)(at >> 26) * 5.0f - 60.0f;
        f->angle = uqang(r16(&r));
        f->z = (float)r8(&r) / 8.0f;
        f->fx = r8(&r);
        const uint8_t b = r8(&r);
        f->surface = b & 7u;
        f->finished = (b & 8u) != 0;
        f->cpu = (b & 16u) != 0;
        f->air = (b & 32u) != 0;
        f->trick = (b & 64u) != 0;
        f->slip = (b & 128u) != 0;
        const uint8_t pl = r8(&r);
        f->place = pl & 7u;
        f->lap = pl >> 3;
        f->finish_cs = r16(&r);
    }
    s.n_shots = r8(&r);
    if ( ITEM_MAX_SHOTS < s.n_shots )
    {
        return false;
    }
    for ( int n = 0; n < s.n_shots; n++ )
    {
        const uint8_t tag = r8(&r);
        const int slot_n = tag & 0x0F;
        uint32_t at = r16(&r);
        at |= (uint32_t)r8(&r) << 16;
        const float sx = (float)(at & 4095u) / 4.0f, sy = (float)(at >> 12) / 4.0f;
        if ( (ITEM_MAX_SHOTS <= slot_n) || !(tag & 0x30) )
        {
            return false;
        }
        s.shots[slot_n] = (net_shot_t) { .kind = IT_PEEL, .x = sx, .y = sy };
        if ( tag & 0x20 )
        {
            s.shots[slot_n].kind = IT_ACORN;
        }
    }
    s.boxes = r16(&r);
    for ( int b = 0; 6 > b; b++ )
    {
        s.seeds |= (uint64_t)r8(&r) << (8 * b);
    }
    if ( r.bad || (r.n != len) )
    {
        return false;
    }
    if ( (RACE_DONE < s.phase) || (-1 > k->drift) || (1 < k->drift) || (IT_COUNT <= x->item) || (1 > x->place) ||
        (RACE_KARTS < x->place) || (NET_DELAY_MAX < s.delay) || (s.acked > s.tick) || (fabsf(k->x) > 4096.0f) ||
        (fabsf(k->y) > 4096.0f) )
    {
        return false;
    }
    s.far[slot] = far_of(x);
    *out = s;
    return true;
}

/* ---- my own kart ---------------------------------------------------------------------------------------- */

void net_pred_init(net_pred_t *p)
{
    memset(p, 0, sizeof *p);
}

#define SLIP_SPENT 1.0f   /* seconds in the wake, of KART_SLIP_TIME, last heard before the push */

void net_pred_auth(net_pred_t *p, uint32_t tick, uint32_t acked, const racer_t *me, float clock, uint8_t phase)
{
    if ( p->have && (tick <= p->auth_tick) )
    {
        return;
    }   /* old news (fast messages can cross) */
    /* The host counts the wake (it sees every kart). Out of one it blows away in half a second at least: gone at once,
     * with a boost, it was spent on the push. */
    if ( p->have && (SLIP_SPENT < p->auth.k.slip) && (0.0f >= me->k.slip) && (0.0f < me->k.boost) )
    {
        p->pushed = true;
    }
    p->have = true;
    p->auth_tick = tick;
    p->auth_acked = acked;
    p->auth = *me;
    p->auth_clock = clock;
    p->auth_phase = phase;
    p->fresh = true;
}

/** @brief One tick of my own kart, as race_step would run it for me alone: the countdown, the item, the kart. */
static uint32_t replay_tick(racer_t *x, float *clock, uint8_t *phase, const kart_input_t *in, const track_t *t,
                            race_cc_t cc, uint32_t *race_ev)
{
    uint32_t ev = 0;
    *clock += NET_STEP;
    if ( RACE_COUNTING == *phase )
    {
        race_grid_gas(x, in->gas, *clock);
        if ( 0.0f > *clock )
        {
            return 0;
        }
        *phase = RACE_RUNNING;
        *clock = 0.0f;
        *race_ev |= RACE_EV_GO | race_launch(x, cc);
    }
    if ( (RACE_DONE == *phase) || x->finished )
    {
        /* Home: a rival's brain drives it, on the host. Carried along its motion until the host says where. */
        x->k.x += x->k.vx * NET_STEP;
        x->k.y += x->k.vy * NET_STEP;
        return ev;
    }
    /* The item: what changes my own kart is foreseen (a turbo, a golden seed); a throw is the host's to show. */
    if ( in->use && (IT_NONE != x->item) && (0.0f >= x->roll) )
    {
        if ( IT_TURBO == x->item )
        {
            kart_boost(&x->k, 1.2f, 1.0f);
        }
        if ( IT_GOLDEN == x->item )
        {
            x->k.star = ITEM_STAR_TIME;
            kart_boost(&x->k, 1.0f, 0.8f);
        }
        if ( 1 < x->stock )
        {
            x->stock--;
        }
        else
        {
            x->item = IT_NONE;
            x->stock = 0;
        }
    }
    const kart_stats_t st = race_stats(cc);
    ev |= kart_step(&x->k, &st, in, t, NET_STEP);
    if ( 0.0f < x->roll )
    {
        x->roll = fmaxf(0.0f, x->roll - NET_STEP);
    }
    return ev;
}

static uint8_t mine_at(const net_pred_t *p, uint32_t tick)
{
    const int i = (int)(tick % NET_RING);
    if ( p->mine.tick[i] == tick )
    {
        return p->mine.bits[i];
    }
    else
    {
        return 0;
    }
}

uint32_t net_pred_frame(net_pred_t *p, uint32_t now, uint8_t bits, const track_t *t, race_cc_t cc, float dt_s,
                        uint32_t *race_ev)
{
    uint32_t ev = 0, rev = 0;
    if ( race_ev )
    {
        *race_ev = 0;
    }
    /* The item's press waits for the next new tick: a frame can come before one (or before T0). */
    if ( bits & NET_IN_USE )
    {
        p->use_held = true;
    }
    if ( (now > p->made) && p->use_held )
    {
        bits |= NET_IN_USE;
        p->use_held = false;
    }
    else
    {
        bits &= (uint8_t)~NET_IN_USE;
    }
    if ( !p->have )
    {
        /* Nothing from the host yet: my inputs still count, from the first tick. */
        for ( uint32_t g = p->made + 1; g <= now; g++ )
        {
            const int i = (int)(g % NET_RING);
            p->mine.tick[i] = g;
            if ( p->made + 1 == g )
            {
                p->mine.bits[i] = bits;
            }
            else
            {
                p->mine.bits[i] = (uint8_t)(bits & ~NET_IN_USE);
            }
        }
        if ( now > p->made )
        {
            p->made = now;
        }
        return 0;
    }
    if ( p->made < p->auth_acked )
    {
        p->made = p->auth_acked;
    }
    /* The new ticks: my input for each (the item's press on the first only), the kart on screen stepped on. */
    for ( uint32_t g = p->made + 1; g <= now; g++ )
    {
        const int i = (int)(g % NET_RING);
        p->mine.tick[i] = g;
        if ( p->made + 1 == g )
        {
            p->mine.bits[i] = bits;
        }
        else
        {
            p->mine.bits[i] = (uint8_t)(bits & ~NET_IN_USE);
        }
        if ( p->pred_ok )
        {
            const kart_input_t in = net_input_unpack(p->mine.bits[i]);
            ev |= replay_tick(&p->pred, &p->pred_clock, &p->pred_phase, &in, t, cc, &rev);
        }
    }
    if ( now > p->made )
    {
        p->made = now;
    }
    if ( p->fresh )
    {
        /* The host's word, replayed through every input it has not taken: where my kart is now, as it will see it. */
        racer_t x = p->auth;
        float clock = p->auth_clock;
        uint8_t phase = p->auth_phase;
        uint32_t from = p->auth_acked + 1;
        if ( p->auth_acked + REPLAY_MAX < p->made )
        {
            from = p->made + 1;
        }   /* too far behind: show the host's word */
        for ( uint32_t g = from; g <= p->made; g++ )
        {
            const kart_input_t in = net_input_unpack(mine_at(p, g));
            uint32_t ignore = 0;
            (void)replay_tick(&x, &clock, &phase, &in, t, cc, &ignore);
        }
        if ( p->pred_ok )
        {
            /* What the screen showed (the old path, stepped to now) against the new truth: the screen keeps
             * showing the old place and pays the difference back over OWED_TAU. */
            const float dx = p->pred.k.x - x.k.x, dy = p->pred.k.y - x.k.y;
            const float da = wrap_pi(p->pred.k.angle - x.k.angle);
            const float d = sqrtf(dx * dx + dy * dy);
            if ( (0.01f < d) || (fabsf(da) > 0.001f) )
            {
                p->corrections++;
                if ( d > p->worst_snap )
                {
                    p->worst_snap = d;
                }
            }
            const float ox = p->ox + dx, oy = p->oy + dy;
            if ( sqrtf(ox * ox + oy * oy) > OWED_SNAP )
            {
                p->ox = p->oy = p->oa = 0.0f;
            }
            else
            {
                p->ox = ox;
                p->oy = oy;
                p->oa = wrap_pi(p->oa + da);
            }
        }
        p->pred = x;
        p->pred_clock = clock;
        p->pred_phase = phase;
        p->pred_ok = true;
        p->fresh = false;
    }
    /* Paid back over OWED_TAU, but never faster than OWED_RATE: a big correction slides, it does not lurch. */
    const float k = expf(-dt_s / OWED_TAU);
    const float owed = sqrtf(p->ox * p->ox + p->oy * p->oy);
    const float pay = fminf(owed * (1.0f - k), OWED_RATE * dt_s);
    float keep;
    if ( 0.0f < owed )
    {
        keep = (owed - pay) / owed;
    }
    else
    {
        keep = 0.0f;
    }
    p->ox *= keep;
    p->oy *= keep;
    p->oa *= k;
    if ( p->pushed )
    {
        ev |= KART_EV_SLIP;
        p->pushed = false;
    }
    if ( race_ev )
    {
        *race_ev = rev;
    }
    return ev;
}

kart_t net_pred_kart(const net_pred_t *p)
{
    kart_t k = p->pred.k;
    k.x += p->ox;
    k.y += p->oy;
    k.angle = wrap_pi(k.angle + p->oa);
    return k;
}

int net_pred_recent(const net_pred_t *p, uint8_t *bits, int n)
{
    int got = 0;
    uint32_t first;
    if ( (uint32_t)n <= p->made )
    {
        first = p->made - (uint32_t)n + 1;
    }
    else
    {
        first = 1;
    }
    for ( uint32_t g = first; g <= p->made && got < n; g++ )
    {
        bits[got++] = mine_at(p, g);
    }
    return got;
}

/* ---- the others ------------------------------------------------------------------------------------------- */

void net_interp_init(net_interp_t *ip)
{
    memset(ip, 0, sizeof *ip);
    ip->buffer = 2.0f;
}

void net_interp_put(net_interp_t *ip, const net_snap_t *s, int64_t now_us)
{
    if ( ip->n && (s->tick <= ip->s[ip->n - 1].tick) )
    {
        if ( ip->s[ip->n - 1].tick - s->tick < 600u )
        {
            return;
        }   /* old news */
        ip->n = 0;   /* the tick went far back: a new race */
        ip->started = false;
    }
    if ( NET_SNAPS == ip->n )
    {
        memmove(&ip->s[0], &ip->s[1], sizeof ip->s[0] * (NET_SNAPS - 1));
        ip->n--;
    }
    ip->s[ip->n].tick = s->tick;
    memcpy(ip->s[ip->n].far, s->far, sizeof s->far);
    memcpy(ip->s[ip->n].shots, s->shots, sizeof s->shots);
    ip->n++;
    /* How late it came, against the earliest any came (the clocks' offset drops out): the jitter, and from it the
     * buffer - a snapshot's gap plus three times the spread, between 1.5 and 8 ticks. */
    const int64_t off = now_us - (int64_t)s->tick * NET_STEP_US;
    if ( !ip->started || (off < ip->arr_base) )
    {
        ip->arr_base = off;
    }
    ip->arr_base += 2;   /* forget a lucky early one slowly (0.12 ms a second at 60 Hz) */
    const float late = (float)(off - ip->arr_base);
    ip->jitter_us += (late - ip->jitter_us) * 0.05f;
    float gap = 1.2f;
    if ( 2 <= ip->n )
    {
        gap = (float)(ip->s[ip->n - 1].tick - ip->s[ip->n - 2].tick);
    }
    const float want = clampf(gap + 0.5f + 3.0f * ip->jitter_us / (float)NET_STEP_US, 1.5f, 8.0f);
    ip->buffer += (want - ip->buffer) * 0.1f;
    if ( !ip->started )
    {
        ip->at = (float)s->tick - ip->buffer;
        ip->started = true;
    }
}

void net_interp_advance(net_interp_t *ip, float dt_s)
{
    if ( !ip->n )
    {
        return;
    }
    const float target = (float)ip->s[ip->n - 1].tick - ip->buffer;
    float step = dt_s / NET_STEP;
    const float err = target - (ip->at + step);
    /* Catch up or ease off at most a quarter of the pace: a spike of lateness is absorbed, never jumped. */
    if ( fabsf(err) > 30.0f )
    {
        ip->at = target;
        return;
    }
    step += clampf(err * 0.1f, -0.25f * step, 0.25f * step);
    ip->at += step;
}

static float lerp_angle(float a, float b, float u)
{
    return wrap_pi(a + wrap_pi(b - a) * u);
}

bool net_interp_far(const net_interp_t *ip, int i, net_far_t *out)
{
    if ( !ip->n || (0 > i) || (RACE_KARTS <= i) )
    {
        return false;
    }
    const float at = ip->at;
    int k = 0;
    while ( (k + 1 < ip->n) && ((float)ip->s[k + 1].tick <= at) )
    {
        k++;
    }
    const net_far_t *a = &ip->s[k].far[i];
    if ( (k + 1 < ip->n) && ((float)ip->s[k].tick <= at) )
    {
        const net_far_t *b = &ip->s[k + 1].far[i];
        const float span = (float)(ip->s[k + 1].tick - ip->s[k].tick);
        const float u = clampf((at - (float)ip->s[k].tick) / span, 0.0f, 1.0f);
        *out = *a;   /* what it is doing: the older of the two */
        const float dx = b->x - a->x, dy = b->y - a->y;
        if ( dx * dx + dy * dy > TELEPORT * TELEPORT )
        {
            return true;
        }
        out->x = a->x + dx * u;
        out->y = a->y + dy * u;
        out->angle = lerp_angle(a->angle, b->angle, u);
        out->speed = a->speed + (b->speed - a->speed) * u;
        out->z = a->z + (b->z - a->z) * u;
        return true;
    }
    *out = *a;
    if ( (ip->n - 1 == k) && ((float)ip->s[k].tick < at) && (2 <= ip->n) )
    {
        /* Past the newest: carried on along its last motion a little way, then held. */
        const net_far_t *p = &ip->s[k - 1].far[i];
        const float span = (float)(ip->s[k].tick - ip->s[k - 1].tick);
        const float ahead = fminf(at - (float)ip->s[k].tick, EXTRAP_MAX);
        const float dx = (a->x - p->x) / span, dy = (a->y - p->y) / span;
        if ( dx * dx + dy * dy < 8.0f * 8.0f )
        {
            out->x += dx * ahead;
            out->y += dy * ahead;
        }
    }
    return true;
}

void net_interp_shots(const net_interp_t *ip, net_shot_t shots[ITEM_MAX_SHOTS])
{
    memset(shots, 0, sizeof(net_shot_t) * ITEM_MAX_SHOTS);
    if ( !ip->n )
    {
        return;
    }
    const float at = ip->at;
    int k = 0;
    while ( (k + 1 < ip->n) && ((float)ip->s[k + 1].tick <= at) )
    {
        k++;
    }
    for ( int n = 0; ITEM_MAX_SHOTS > n; n++ )
    {
        const net_shot_t *a = &ip->s[k].shots[n];
        shots[n] = *a;
        if ( (IT_NONE == a->kind) || (k + 1 >= ip->n) || ((float)ip->s[k].tick > at) )
        {
            continue;
        }
        const net_shot_t *b = &ip->s[k + 1].shots[n];
        if ( b->kind != a->kind )
        {
            continue;
        }
        const float dx = b->x - a->x, dy = b->y - a->y;
        if ( dx * dx + dy * dy > TELEPORT * TELEPORT )
        {
            continue;
        }
        const float u = clampf((at - (float)ip->s[k].tick) / (float)(ip->s[k + 1].tick - ip->s[k].tick), 0.0f, 1.0f);
        shots[n].x = a->x + dx * u;
        shots[n].y = a->y + dy * u;
    }
}

/* ---- the race this Dot draws ------------------------------------------------------------------------------- */

/** @brief @p dt: since the last picture; a far pirouette turns by this Dot's own clock from when it was first seen. */
static void far_to_racer(racer_t *x, const net_far_t *f, uint8_t who, float dt)
{
    kart_t *k = &x->k;
    if ( f->trick && (0 != k->trick) )
    {
        k->air_t += dt;
    }
    else
    {
        k->air_t = 0.0f;
    }
    k->trick = 0;
    if ( f->trick )
    {
        k->trick = 1;
    }
    k->z = f->z;
    k->air = f->air;
    k->slip = 0.0f;
    if ( f->slip )
    {
        k->slip = 0.75f * KART_SLIP_TIME;
    }
    k->x = f->x;
    k->y = f->y;
    k->angle = f->angle;
    k->speed = f->speed;
    k->vx = cosf(f->angle) * f->speed;
    k->vy = sinf(f->angle) * f->speed;
    if ( f->fx & NET_FX_DRIFT_L )
    {
        k->drift = -1;
    }
    else if ( f->fx & NET_FX_DRIFT_R )
    {
        k->drift = 1;
    }
    else
    {
        k->drift = 0;
    }
    if ( f->fx & NET_FX_ORANGE )
    {
        k->charge = KART_DRIFT_ORANGE;
    }
    else if ( f->fx & NET_FX_BLUE )
    {
        k->charge = KART_DRIFT_BLUE;
    }
    else
    {
        k->charge = 0.0f;
    }
    if ( f->fx & NET_FX_BOOST )
    {
        k->boost = 0.5f;
    }
    else
    {
        k->boost = 0.0f;
    }
    if ( f->fx & NET_FX_STAR )
    {
        k->star = 1.0f;
    }
    else
    {
        k->star = 0.0f;
    }
    if ( f->fx & NET_FX_SPIN )
    {
        k->spin = 0.5f;
    }
    else
    {
        k->spin = 0.0f;
    }
    if ( f->fx & NET_FX_HOP )
    {
        k->hop = 0.1f;
    }
    else
    {
        k->hop = 0.0f;
    }
    k->surface = f->surface;
    x->who = who;
    x->cpu = f->cpu;
    x->place = f->place;
    x->lap = f->lap;
    x->finished = f->finished;
    x->finish_time = (float)f->finish_cs / 100.0f;
}

void net_view(race_t *view, const track_t *t, const net_snap_t *snap, int me_slot, const kart_t *mine,
              const net_interp_t *ip, float clock, uint8_t phase, bool fresh)
{
    if ( fresh || (view->t != t) )
    {
        race_init(view, t, RACE_100CC, 1u);   /* the boxes' and seeds' places, the grid until a snapshot comes */
        view->net_in = NULL;
    }
    view->cc = RACE_100CC;
    view->n = RACE_KARTS;
    const float dt = clampf(clock - view->clock, 0.0f, 0.1f);
    view->clock = clock;
    view->phase = phase;
    if ( !snap )
    {
        return;
    }
    view->finishers = snap->finishers;
    /* Me, racer 0: the HUD's numbers from the host, the kart my own. */
    racer_t *me = &view->r[0];
    *me = snap->me;
    me->who = (uint8_t)me_slot;
    me->cpu = false;
    if ( mine )
    {
        me->k = *mine;
    }
    /* The others, in the host's order, after me. */
    int v = 1;
    for ( int i = 0; RACE_KARTS > i && RACE_KARTS > v; i++ )
    {
        if ( i == me_slot )
        {
            continue;
        }
        net_far_t f = snap->far[i];
        if ( ip )
        {
            (void)net_interp_far(ip, i, &f);
        }
        else
        {
            f = snap->far[i];
        }
        /* The ranking is the newest word, whatever the picture's moment. */
        f.place = snap->far[i].place;
        f.lap = snap->far[i].lap;
        f.finished = snap->far[i].finished;
        f.finish_cs = snap->far[i].finish_cs;
        far_to_racer(&view->r[v++], &f, (uint8_t)i, dt);
    }
    /* Progress round the lap from where each kart stands (the minimap, a brain at the wheel), unwrapped by its lap. */
    for ( int i = 0; RACE_KARTS > i; i++ )
    {
        racer_t *x = &view->r[i];
        const uint16_t sp = track_prog(t, x->k.x, x->k.y);
        if ( TK_NO_PROG != sp )
        {
            if ( 1 <= x->lap )
            {
                x->prog = ((x->lap - 1) * t->length) + (int32_t)sp;
            }
            else
            {
                x->prog = (-t->length) + (int32_t)sp;
            }
        }
    }
    items_t *it = &view->items;
    for ( int b = 0; b < it->n_boxes; b++ )
    {
        if ( (snap->boxes >> b) & 1u )
        {
            it->boxes[b].t = 0.0f;
        }
        else
        {
            it->boxes[b].t = 1.0f;
        }
    }
    for ( int d = 0; d < it->n_seeds; d++ )
    {
        if ( (snap->seeds >> d) & 1u )
        {
            it->seeds[d].t = 0.0f;
        }
        else
        {
            it->seeds[d].t = 1.0f;
        }
    }
    net_shot_t shots[ITEM_MAX_SHOTS];
    if ( ip )
    {
        net_interp_shots(ip, shots);
    }
    else
    {
        memcpy(shots, snap->shots, sizeof shots);
    }
    for ( int n = 0; ITEM_MAX_SHOTS > n; n++ )
    {
        item_shot_t *o = &it->shots[n];
        memset(o, 0, sizeof *o);
        o->kind = shots[n].kind;
        o->x = shots[n].x;
        o->y = shots[n].y;
    }
}

uint32_t net_race_events(const net_snap_t *was, const net_snap_t *now, uint8_t laps, uint32_t *item_ev)
{
    uint32_t ev = 0, iev = 0;
    const racer_t *a = &was->me, *b = &now->me;
    if ( now->race_id != was->race_id )
    {
        *item_ev = 0;
        return 0;
    }
    if ( (b->lap > a->lap) && !b->finished && (1 < b->lap) )
    {
        if ( b->lap == laps )
        {
            ev |= RACE_EV_LAP | RACE_EV_FINAL_LAP;
        }
        else
        {
            ev |= RACE_EV_LAP | 0;
        }
    }
    if ( b->finished && !a->finished )
    {
        ev |= RACE_EV_FINISH;
    }
    if ( (b->best_lap != a->best_lap) && (0.0f < b->best_lap) )
    {
        ev |= RACE_EV_BEST_LAP;
    }
    if ( (RACE_RUNNING == now->phase) && (RACE_RUNNING == was->phase) && !b->finished )
    {
        if ( b->place < a->place )
        {
            ev |= RACE_EV_OVERTAKE;
        }
        if ( b->place > a->place )
        {
            ev |= RACE_EV_OVERTAKEN;
        }
    }
    if ( now->count.bump != was->count.bump )
    {
        ev |= RACE_EV_BUMP;
    }
    if ( now->count.hit != was->count.hit )
    {
        iev |= ITEM_EV_HIT;
    }
    if ( now->count.struck != was->count.struck )
    {
        iev |= ITEM_EV_STRUCK;
    }
    if ( (0.0f < b->roll) && (0.0f >= a->roll) )
    {
        iev |= ITEM_EV_BOX;
    }
    if ( (0.0f >= b->roll) && (0.0f < a->roll) && (IT_NONE != b->item) )
    {
        iev |= ITEM_EV_GOT;
    }
    if ( (IT_NONE != a->item) && (0.0f >= a->roll) && (IT_NONE == b->item || (b->item == a->item && b->stock < a->stock)) )
    {
        iev |= ITEM_EV_USE;
    }
    if ( b->k.seeds > a->k.seeds )
    {
        iev |= ITEM_EV_SEED;
    }
    *item_ev = iev;
    return ev;
}
