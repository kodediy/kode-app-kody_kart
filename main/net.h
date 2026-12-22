/* SPDX-License-Identifier: GPL-3.0-or-later */
/**
 * @file net.h
 * @brief Multiplayer's rules over the wire: who simulates what, what travels,
 *        and how each Dot shows a race it does not own.
 *
 * Pure C: no SDK, no radio, no clock of its own (the caller passes ticks and
 * microseconds), so the host tests run whole races between simulated Dots over
 * a simulated network. The radio is kart_net.c (kd_enlace, the two-Dot games'
 * link: a SoftAP on the host, UDP, a fast and a reliable channel, a common clock).
 *
 * The model, the fight game's (kody_pelea) adapted to a racer:
 *  - The HOST owns the race: it runs race_step() at 60 Hz for everyone - its own
 *    kart, the guests', the rivals - and decides every hit, bump, box, seed, lap
 *    and place. Ticks are counted from a start time T0 on the common clock, so
 *    every Dot agrees which tick is now.
 *  - Every person's input enters the race D ticks after it was pressed, the host's
 *    included (D from the slowest guest's measured RTT and jitter): nobody races
 *    with a latency advantage. Inputs travel with their tick, several times over
 *    (a lost packet loses nothing), and the item button as an edge that is never
 *    lost or doubled.
 *  - Each Dot is OPTIMISTIC ABOUT ITS OWN KART: it shows the host's last word on
 *    it replayed forward through the inputs the host has not applied yet, with
 *    the same kart_step() (deterministic: same binary, same floats). When the host
 *    disagrees (a bump, a peel) the difference is absorbed into an offset that
 *    decays in ~120 ms: no visible snap. Hits are never predicted.
 *  - The OTHER karts (and the acorns and peels) are interpolated between the
 *    host's snapshots, a buffer sized from the measured jitter behind, extrapolated
 *    a little through a gap.
 *  - Everything a Dot shows is a race_t with its own kart as racer 0, so the HUD,
 *    the camera, the minimap, the results and the sounds work as they do alone.
 */
#ifndef NET_H_
#define NET_H_
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "kd_enlace_max.h"
#include "race.h"

#ifdef __cplusplus
extern "C" {
#endif

#define NET_KART_F      17  /* floats of my own kart in a snapshot */
#define NET_VERSION     5   /* 2: inputs carry their race. 3: the walls of 1.2.1, up to six Dots. 4: jumps, slipstreams (1.3.0).
                             * 5: circuits 24.. and longer cups (1.4.0) */
#define NET_PLAYERS     KD_ENLACE_MAX_JUGADORES   /**< Dots in a race: the host and its guests, a kart each */
#define NET_MAX_BYTES   KD_ENLACE_MAX_DATOS       /**< a message */
#define NET_STEP        (1.0f / 60.0f)
#define NET_STEP_US     16667
#define NET_RING        64           /**< inputs kept by tick: a second and a bit */
#define NET_REDUNDANT   12           /**< each input packet repeats the last twelve ticks */
#define NET_DELAY_MAX   10           /**< D never passes 167 ms (each Dot predicts its own kart: D is not felt) */
#define NET_SNAPS       16           /**< snapshots kept for the interpolation */

/** @brief Message types on kd_enlace (all of them are the game's). */
enum {
    NET_MSG_INPUT = 1,   /**< fast, guest -> host: its inputs by tick */
    NET_MSG_SNAP  = 2,   /**< fast, host -> one guest: the race as that guest needs it */
    NET_MSG_ROOM  = 3,   /**< reliable, host -> all: the lobby (who, what race) */
    NET_MSG_START = 4,   /**< reliable, host -> all: a race starts at T0 */
    NET_MSG_HELLO = 5,   /**< fast, guest -> host, five times a second: "I speak NET_VERSION" (nothing else in it) */
};

/* ---- inputs ----------------------------------------------------------------------------------------- */

enum { NET_IN_LEFT = 1u << 0, NET_IN_RIGHT = 1u << 1, NET_IN_GAS = 1u << 2, NET_IN_BRAKE = 1u << 3,
       NET_IN_HOP = 1u << 4, NET_IN_USE = 1u << 5 };

/**
 * @brief net input pack.
 * @param in The in.
 * @return The result.
 */
uint8_t net_input_pack(const kart_input_t *in);
/**
 * @brief net input unpack.
 * @param bits The bits.
 * @return The result.
 */
kart_input_t net_input_unpack(uint8_t bits);

/** @brief Inputs by tick. */
typedef struct {
    uint32_t tick[NET_RING];
    uint8_t  bits[NET_RING];
    uint8_t  flags[NET_RING];
} net_ring_t;

/** @brief One person's inputs as the host consumes them. */
typedef struct {
    net_ring_t ring;
    uint32_t   consumed;      /**< the last input tick the race has taken (by its own input, or by holding the last) */
    uint32_t   newest;        /**< the newest input tick that has arrived */
    uint8_t    held;          /**< what the last input held (without the item edge) */
    uint8_t    pending_use;   /**< item presses that arrived too late for their tick: applied on the next one */
    uint32_t   late, missing; /**< counters: inputs that came after their tick; ticks taken with none */
} net_feed_t;

/** @brief How far ahead of the race an input may be and still be taken: a stall of four seconds. */
#define NET_FEED_AHEAD 240u

/**
 * @brief net feed init.
 * @param f The f.
 */
void net_feed_init(net_feed_t *f);
/**
 * @brief An input for @p tick arrived (the host's own: every tick it is pressed).
 * @param f The f.
 * @param tick The tick.
 * @param bits The bits.
 */
void net_feed_put(net_feed_t *f, uint32_t tick, uint8_t bits);
/**
 * @brief The input the race takes for input tick @p want (every tick up to it is consumed).
 * @param f The f.
 * @param want The want.
 * @return The result.
 */
uint8_t net_feed_take(net_feed_t *f, uint32_t want);

/* ---- the link's numbers ------------------------------------------------------------------------------ */

/**
 * @brief D, in ticks, for a link of @p rtt_us with @p jitter_us (kd_enlace_rtt_us_de,
 *     kd_enlace_jitter_us): the
 * one-way trip, twice the jitter and the wait for the host's frame (~20 ms at worst), rounded up: 2
 *     for
 * the best link, NET_DELAY_MAX at most.
 * @param rtt_us The rtt us.
 * @param jitter_us The jitter us.
 * @return The result.
 */
int net_delay_for(uint32_t rtt_us, uint32_t jitter_us);

/* ---- messages ----------------------------------------------------------------------------------------- */

/**
 * @brief NET_MSG_INPUT: @p n inputs (at most NET_REDUNDANT) of race @p race_id ending at @p last.
 *     @return bytes.
 * @param buf The buf.
 * @param slot The slot.
 * @param race_id The race id.
 * @param last The last.
 * @param bits The bits.
 * @param n The n.
 */
size_t net_input_encode(uint8_t *buf, uint8_t slot, uint8_t race_id, uint32_t last, const uint8_t *bits, int n);
/**
 * @brief Decode into @p f (the input of @p slot). Ticks count from each race's start, so an input of
 *     another race
 * (one still in the air when the next race starts) is refused: it would look like the far future.
 * @return false if it is not one, not well formed, or not of race @p race_id.
 * @param buf The buf.
 * @param len The len.
 * @param race_id The race id.
 * @param slot The slot.
 * @param f The f.
 */
bool net_input_decode(const uint8_t *buf, size_t len, uint8_t race_id, uint8_t *slot, net_feed_t *f);

enum { NET_ROOM_OPEN = 0, NET_ROOM_RACING = 1, NET_ROOM_STANDINGS = 2 };

/** @brief The lobby, as the host tells it. */
typedef struct {
    uint8_t racing;       /**< NET_ROOM_*: in the room, racing (a guest that joins now waits), the cup's standings */
    uint8_t cup_mode;     /**< 1: the cup's circuits in turn, for points; 0: a single race */
    uint8_t cup;          /**< mp_cup index */
    uint8_t circuit;      /**< TK_ALL index (a single race) */
    uint8_t cc;           /**< race_cc_t */
    uint8_t people;       /**< a bit per Dot in the room (bit 0 the host) */
    uint8_t race_id;      /**< bumps with every START */
    uint8_t round;        /**< the cup's race now */
    uint8_t points[RACE_KARTS];   /**< the cup so far, by racer (slot) */
} net_room_t;

/**
 * @brief net room encode.
 * @param buf The buf.
 * @param r The r.
 * @return The result.
 */
size_t net_room_encode(uint8_t *buf, const net_room_t *r);
/**
 * @brief net room decode.
 * @param buf The buf.
 * @param len The len.
 * @param r The r.
 * @return The result.
 */
bool net_room_decode(const uint8_t *buf, size_t len, net_room_t *r);

/** @brief A race starts: everyone builds the same grid and counts from T0. */
typedef struct {
    net_room_t room;
    uint8_t    circuit;   /**< this race's circuit (the cup's round, or the single race's) */
    uint32_t   seed;
    int64_t    t0_us;     /**< common clock: the countdown's first tick */
} net_start_t;

/**
 * @brief net start encode.
 * @param buf The buf.
 * @param s The s.
 * @return The result.
 */
size_t net_start_encode(uint8_t *buf, const net_start_t *s);
/**
 * @brief net start decode.
 * @param buf The buf.
 * @param len The len.
 * @param s The s.
 * @return The result.
 */
bool net_start_decode(const uint8_t *buf, size_t len, net_start_t *s);

/**
 * @brief The tick at common time @p now_us for a race that counts from @p t0_us (0 or less before it).
 * @param now_us The now us.
 * @param t0_us The t0 us.
 * @return The result.
 */
int32_t net_tick_at(int64_t now_us, int64_t t0_us);

/* ---- the host ------------------------------------------------------------------------------------------ */

/** @brief Counters that only rise, per racer: a guest turns their changes into sounds and buzzes. */
typedef struct {
    uint8_t hit;      /**< spun by a peel or an acorn (or a golden seed's bump) */
    uint8_t struck;   /**< its shot spun someone */
    uint8_t bump;     /**< touched another kart */
} net_count_t;

typedef struct {
    race_t       race;              /**< the truth */
    kart_input_t in[RACE_KARTS];    /**< this tick's input per racer (race.net_in) */
    net_feed_t   feed[NET_PLAYERS];
    uint8_t      people;            /**< a bit per person still racing (slot = racer index) */
    uint32_t     tick;              /**< ticks simulated */
    int          delay;             /**< D */
    uint32_t     delay_at;          /**< the tick D last moved */
    net_count_t  count[RACE_KARTS];
    uint8_t      touching;          /**< pairs touching last tick, a bit per pair (i * RACE_KARTS + j folded) */
    uint64_t     touch_pairs;
    uint8_t      race_id;
    uint8_t      silent;            /**< a bit per person handed to a rival for saying nothing (NET_SILENT_TICKS) */
} net_host_t;

/**
 * @brief A guest that has sent no input for this long (6 s) is handed to a rival: a Dot of another version (its
 *        inputs are refused), one that lost the host, one whose radio went quiet. The race does not wait for it.
 */
#define NET_SILENT_TICKS 360u

/**
 * @brief A race: @p people are the slots racing (bit 0 the host). race_init() + race_people().
 * @param h The h.
 * @param t The t.
 * @param cc The cc.
 * @param seed The seed.
 * @param people The people.
 * @param race_id The race id.
 */
void net_host_start(net_host_t *h, const track_t *t, race_cc_t cc, uint32_t seed, uint8_t people, uint8_t race_id);
/**
 * @brief Each frame: D for the slowest guest (@p rtt_us, @p jitter_us its link's numbers). Moves a
 *     tick a half second.
 * @param h The h.
 * @param rtt_us The rtt us.
 * @param jitter_us The jitter us.
 */
void net_host_link(net_host_t *h, uint32_t rtt_us, uint32_t jitter_us);
/**
 * @brief One tick of the race (h->tick + 1), every person's input taken D ticks late.
 * @param h The h.
 */
void net_host_step(net_host_t *h);
/**
 * @brief A person left: a rival drives their kart home.
 * @param h The h.
 * @param slot The slot.
 */
void net_host_leave(net_host_t *h, int slot);
/**
 * @brief The snapshot for @p slot: the race now, that guest's kart in full. @return bytes (<=
 *     NET_MAX_BYTES).
 * @param h The h.
 * @param slot The slot.
 * @param buf The buf.
 */
size_t net_snap_encode(const net_host_t *h, int slot, uint8_t *buf);

/* ---- what a Dot shows ------------------------------------------------------------------------------------ */

/** @brief One racer as a snapshot carries it: enough to draw it, place it and rank it. */
typedef struct {
    float    x, y, angle, speed;
    uint8_t  fx;          /**< NET_FX_* */
    uint8_t  surface;
    uint8_t  place, lap, finished, cpu;
    uint16_t finish_cs;
    float    z;           /**< texels up: a ramp, a jump */
    bool     air, trick, slip;   /**< flying; in a pirouette; in a wake, over half way to its push */
} net_far_t;

enum { NET_FX_DRIFT_L = 1u << 0, NET_FX_DRIFT_R = 1u << 1, NET_FX_BLUE = 1u << 2, NET_FX_ORANGE = 1u << 3,
       NET_FX_BOOST = 1u << 4, NET_FX_STAR = 1u << 5, NET_FX_SPIN = 1u << 6, NET_FX_HOP = 1u << 7 };

typedef struct {
    uint8_t kind;   /**< IT_PEEL, IT_ACORN, or IT_NONE */
    float   x, y;
} net_shot_t;

/** @brief A decoded snapshot. */
typedef struct {
    uint8_t     race_id;
    uint32_t    tick;          /**< the host's tick */
    uint32_t    acked;         /**< my last input tick the race has taken */
    uint8_t     delay;
    uint8_t     phase;
    uint8_t     finishers;
    float       clock;
    racer_t     me;            /**< my racer: the kart in full (the replay starts from it) and what the HUD shows */
    net_count_t count;         /**< mine */
    net_far_t   far[RACE_KARTS];   /**< by racer index; mine is filled from `me` */
    uint8_t     n_shots;
    net_shot_t  shots[ITEM_MAX_SHOTS];   /**< by slot */
    uint16_t    boxes;         /**< a bit per box that is there */
    uint64_t    seeds;         /**< a bit per seed that is there */
} net_snap_t;

/**
 * @brief net snap decode.
 * @param buf The buf.
 * @param len The len.
 * @param slot The slot.
 * @param s The s.
 * @return The result.
 */
bool net_snap_decode(const uint8_t *buf, size_t len, int slot, net_snap_t *s);

/**
 * @brief What @p slot's snapshot says, as a struct (the host draws its own race from it).
 * @param h The h.
 * @param slot The slot.
 * @param s The s.
 */
void net_host_snap(const net_host_t *h, int slot, net_snap_t *s);

/** @brief My own kart: the host's word on it, replayed through what the host has not taken yet. */
typedef struct {
    net_ring_t mine;           /**< my inputs by tick */
    uint32_t   made;           /**< the newest input tick */
    bool       have;
    uint32_t   auth_tick, auth_acked;
    racer_t    auth;
    float      auth_clock;
    uint8_t    auth_phase;
    bool       fresh;          /**< a word from the host since the last frame */
    bool       pushed;         /**< the host gave my kart the slipstream's push: heard at the next frame */
    bool       use_held;       /**< an item press waiting for a tick to carry it (a frame can add none) */
    racer_t    pred;           /**< the replayed racer, at input tick `made` */
    bool       pred_ok;
    float      pred_clock;
    uint8_t    pred_phase;
    float      ox, oy, oa;     /**< what the screen still owes the replay (decays to 0) */
    float      worst_snap;     /**< the biggest correction absorbed (texels), for the tests and the log */
    uint32_t   corrections;
} net_pred_t;

/**
 * @brief net pred init.
 * @param p The p.
 */
void net_pred_init(net_pred_t *p);
/**
 * @brief The host's word: my racer at its tick @p tick, my inputs taken up to @p acked, its clock and
 *     phase.
 * @param p The p.
 * @param tick The tick.
 * @param acked The acked.
 * @param me The me.
 * @param clock The clock.
 * @param phase The phase.
 */
void net_pred_auth(net_pred_t *p, uint32_t tick, uint32_t acked, const racer_t *me, float clock, uint8_t phase);
/**
 * @brief This frame: my input for every tick up to @p now (@p bits for the new ones), the kart
 *     replayed.
 * @param dt_s the frame's seconds, for the offset's decay.
 * @param race_ev if not NULL: RACE_EV_GO / ROCKET / STALL of the new ticks (my start, foreseen).
 * @return KART_EV_* of the new ticks.
 * @param p The p.
 * @param now The now.
 * @param bits The bits.
 * @param t The t.
 * @param cc The cc.
 */
uint32_t net_pred_frame(net_pred_t *p, uint32_t now, uint8_t bits, const track_t *t, race_cc_t cc, float dt_s,
                        uint32_t *race_ev);
/**
 * @brief The kart to draw: the replay plus what is still owed.
 * @param p The p.
 * @return The result.
 */
kart_t net_pred_kart(const net_pred_t *p);
/**
 * @brief The last @p n input ticks' bits, newest last (for NET_MSG_INPUT). @return how many.
 * @param p The p.
 * @param bits The bits.
 * @param n The n.
 */
int net_pred_recent(const net_pred_t *p, uint8_t *bits, int n);

/** @brief The others: the host's snapshots, shown a buffer behind. */
typedef struct {
    struct { uint32_t tick; net_far_t far[RACE_KARTS]; net_shot_t shots[ITEM_MAX_SHOTS]; } s[NET_SNAPS];
    int      n;                 /**< snapshots held, s[0] the oldest */
    float    at;                /**< the tick shown */
    float    buffer;            /**< ticks behind the newest */
    int64_t  arr_base;          /**< arrival - tick * step, its running minimum (us) */
    float    jitter_us;         /**< how far arrivals stray above it */
    bool     started;
} net_interp_t;

/**
 * @brief net interp init.
 * @param ip The ip.
 */
void net_interp_init(net_interp_t *ip);
/**
 * @brief A snapshot arrived at local time @p now_us.
 * @param ip The ip.
 * @param s The s.
 * @param now_us The now us.
 */
void net_interp_put(net_interp_t *ip, const net_snap_t *s, int64_t now_us);
/**
 * @brief Each frame: advance what is shown by @p dt_s.
 * @param ip The ip.
 * @param dt_s The dt s.
 */
void net_interp_advance(net_interp_t *ip, float dt_s);
/**
 * @brief Racer @p i (and the shots) at the tick shown. @return false before any snapshot.
 * @param ip The ip.
 * @param i The i.
 * @param out The out.
 */
bool net_interp_far(const net_interp_t *ip, int i, net_far_t *out);
/**
 * @brief net interp shots.
 * @param ip The ip.
 * @param shots The shots.
 */
void net_interp_shots(const net_interp_t *ip, net_shot_t shots[ITEM_MAX_SHOTS]);

/**
 * @brief The race this Dot draws, its own racer as racer 0: @p me_slot's racer from @p snap (the HUD's
 *     numbers)
 * with the kart @p mine, every other kart from @p ip, the boxes and seeds from @p snap. @p view keeps
 *     its
 * boxes' and seeds' places (race_items_init) between calls: @p fresh rebuilds them.
 * @param clock the race clock to show (this Dot's tick).
 * @param view The view.
 * @param t The t.
 * @param snap The snap.
 * @param me_slot The me slot.
 * @param mine The mine.
 * @param ip The ip.
 * @param phase The phase.
 * @param fresh The fresh.
 */
void net_view(race_t *view, const track_t *t, const net_snap_t *snap, int me_slot, const kart_t *mine,
              const net_interp_t *ip, float clock, uint8_t phase, bool fresh);

/**
 * @brief The race events for me between two of the host's words on my racer (laps, places, items,
 *     hits).
 * @param was The was.
 * @param now The now.
 * @param laps The laps.
 * @param item_ev The item ev.
 * @return The result.
 */
uint32_t net_race_events(const net_snap_t *was, const net_snap_t *now, uint8_t laps, uint32_t *item_ev);

#ifdef __cplusplus
}
#endif

#endif /* NET_H_ */
