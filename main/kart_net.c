/* SPDX-License-Identifier: GPL-3.0-or-later */
/**
 * @file kart_net.c
 * @brief Multiplayer on the Dot: kd_enlace carries net.c's messages, lobby.c's screens follow them.
 *
 * The host (kd_enlace's player 0) runs the race - its own kart, the guests', the rivals - and every frame sends each
 * guest a snapshot on the fast channel; a guest sends its inputs, the last twelve ticks of them, every frame. The
 * room and the start of a race go on the reliable channel. Ticks count from T0 on kd_enlace's common clock, so every
 * Dot agrees which tick is now. Each Dot shows its own kart replayed from the host's word (net_pred_*), the others
 * a buffer behind (net_interp_*); the host shows the others as they are.
 *
 * Everything here runs on the kart AO's thread: kd_enlace's callbacks are delivered by kd_enlace_servir() at the top
 * of every frame (built without LVGL, there is no timer to do it).
 */
#include "kart_net.h"

#include <stdio.h>
#include <string.h>

#include "kode.h"
#include "kode_sys.h"
#include "kd_enlace.h"

#include "esp_heap_caps.h"
#include "esp_random.h"
#include "esp_timer.h"

#include "lobby.h"
#include "mp_cups.h"
#include "mp_screens.h"
#include "net.h"
#include "screens.h"

#define TAG "kart_net"

#define GAME_ID       "KART"       /* the host's network: KODE-KART-xxxx */
#define START_LEAD_US 1800000      /* T0 this far after START: the circuit builds (~0.7 s) and the word goes round */
#define LOST_MS       3000u        /* a guest that has not heard the host this long: the host is gone */
#define RESULTS_MS    2500u        /* the results this long after crossing the line, as alone */
#define WAIT_ALL_MS   20000u       /* the host may go on this long after the first person is home */
#define HELLO_MS      200u         /* a guest tells the host its version this often */
#define MUTE_MS       2500u        /* a Dot in the link this long without a word this game can read: another version */
#define MAX_CATCHUP   120          /* ticks the host's race catches up in one frame, at most */

typedef struct {
    bool          on;
    lobby_t       lobby;
    track_t      *track;
    void        (*load)(int circuit);
    char          status[40];

    bool          racing;          /* a race exists: the race, its results or the cup's standings are drawn */
    net_host_t    H;               /* host: the truth; guest: the grid every Dot builds the same */
    net_start_t   start;
    net_pred_t    pred;
    net_interp_t  ip;
    net_snap_t    snap;            /* the host's latest word for me */
    net_snap_t    heard;           /* the word the race events were last taken from */
    bool          view_fresh;
    uint32_t      last_fed;        /* host: my own inputs pushed into my feed */
    int64_t       last_us;         /* the last frame, local clock */
    uint32_t      heard_ms;        /* guest: the last snapshot */
    uint32_t      link_ok_ms;      /* guest: the link last said it is up */
    uint8_t       silent_told;     /* host: the H.silent bits already logged */
    uint32_t      hello_ms;        /* guest: the last hello */
    uint8_t       known;           /* host: a bit per guest heard in this version: only they are in the room */
    uint8_t       old;             /* host: a bit per Dot in the link that is another version's */
    uint32_t      in_ms[NET_PLAYERS];   /* host: when each unknown Dot came into the link (0: not in it) */
    uint32_t      home_ms;         /* my kart crossed the line for good */
    uint32_t      first_home_ms;   /* host: the first person crossed it */
    int           count;           /* race_count() last frame: a countdown beep */
    bool          room_dirty;      /* host: the room changed, tell everyone */
    bool          direct;          /* opened from the hub's CREATE / JOIN: closing the room goes back to the hub */
    uint32_t      snaps_tx, snaps_rx, inputs_tx;
} kn_t;

static kn_t *K;

/* ---- the console's view ------------------------------------------------------------------ */

static const char *const STAGES[] = { "pick", "opening", "room", "race", "results", "standings", "lost" };

static kode_status_t get_mp(char *b, size_t c)
{
    if ( !K || !K->on )
    {
        snprintf(b, c, "off");
        return KODE_OK;
    }
    const lobby_t *l = &K->lobby;
    /* At most 32 characters (KODE_VALUE_STR_MAX): stage, host/guest and slot, people, rtt ms, D, corrections. */
    if ( l->host )
    {
        snprintf(b, c, "%s,%c%u,p%02x,r%u,d%u,f%u", STAGES[l->stage % 7], ('h'), l->me, l->present,
                 (unsigned)kd_enlace_rtt_ms() % 1000u, K->snap.delay, (unsigned)K->pred.corrections % 100000u);
    }
    else
    {
        snprintf(b, c, "%s,%c%u,p%02x,r%u,d%u,f%u", STAGES[l->stage % 7], ('g'), l->me, l->present,
                 (unsigned)kd_enlace_rtt_ms() % 1000u, K->snap.delay, (unsigned)K->pred.corrections % 100000u);
    }
    return KODE_OK;
}

static const kode_variable_t VARIABLES[] = {
    {
        .name = "mp", .get = get_mp, .desc = "stage,h/g+slot,people,rtt ms,D,fixes"
    }
    ,
};

/** @brief The console's order, picked up by the AO on its next frame (kn_console). */
static volatile uint8_t s_cmd;
enum { CMD_NONE = 0, CMD_HOST, CMD_JOIN, CMD_GO, CMD_SOLO, CMD_LEAVE, CMD_COUNT };
static const char *const MP_ARGS[] = { "host", "join", "go", "solo", "leave" };
_Static_assert(sizeof MP_ARGS / sizeof MP_ARGS[0] == CMD_COUNT - 1, "a word per order");

static kode_status_t run_mp(const kode_value_t *a)
{
    if ( !a || (CMD_COUNT - 1 <= a->e) )
    {
        return KODE_DENIED;
    }
    if ( s_cmd )
    {
        return KODE_NO_RESOURCES;
    }
    s_cmd = (uint8_t)(a->e + 1);
    return KODE_OK;
}

static const kode_function_t FUNCTIONS[] = {
    { .name = "multi", .run = run_mp, .arg = KODE_TYPE_ENUM, .enums = MP_ARGS, .n_enums = CMD_COUNT - 1,
      .desc = "host join go solo leave" },
};

/* ---- the link ---------------------------------------------------------------------------- */

static uint8_t present_now(void)
{
    uint8_t m = 0;
    for ( uint8_t j = 0; NET_PLAYERS > j; j++ )
    {
        if ( kd_enlace_presente(j) && (!K->lobby.host || (K->known & (1u << j))) )
        {
            m |= (uint8_t)(1u << j);
        }
    }
    if ( K->lobby.host )
    {
        m |= 1u;
    }
    return m;
}

static void close_link(void)
{
    kd_enlace_cerrar();
    K->racing = false;
    K->status[0] = 0;
    (void)kd_enlace_precalentar();   /* the radio stays warm for the next HOST / JOIN */
}

/** @brief Guest: my version, for the host (an older game never says it, and is left out of the room). */
static void say_hello(uint32_t now)
{
    if ( now - K->hello_ms < HELLO_MS )
    {
        return;
    }
    const uint8_t v = NET_VERSION;
    if ( kd_enlace_rapido_a(0, NET_MSG_HELLO, &v, sizeof v) == ESP_OK )
    {
        K->hello_ms = now;
    }
}

/** @brief Host: a Dot in the link that says nothing this game can read is another version's: say so on screen. */
static void find_old(uint32_t now)
{
    uint8_t old = 0;
    uint8_t who = 0;
    for ( uint8_t j = 1; NET_PLAYERS > j; j++ )
    {
        if ( !kd_enlace_presente(j) || (K->known & (1u << j)) )
        {
            K->in_ms[j] = 0;
            continue;
        }
        if ( !K->in_ms[j] )
        {
            K->in_ms[j] = now | 1u;
        }
        else if ( now - K->in_ms[j] > MUTE_MS )
        {
            old |= (uint8_t)(1u << j);
            who = j + 1;
        }
        else
        {
            /* A moment more: its hello may be on the way. */
        }
    }
    if ( old == K->old )
    {
        return;
    }
    K->old = old;
    if ( old )
    {
        snprintf(K->status, sizeof K->status, "KODE %d: UPDATE ITS KODY KART", who);
        KLOG_W(TAG, "another version of the game in the link: %02x", old);
    }
    else
    {
        snprintf(K->status, sizeof K->status, "%s", kd_enlace_red());
    }
}

/** @brief Host: the room to everyone, until the link takes it. */
static void send_room(void)
{
    if ( !K->room_dirty )
    {
        return;
    }
    uint8_t buf[NET_MAX_BYTES];
    const size_t n = net_room_encode(buf, &K->lobby.room);
    const esp_err_t e = kd_enlace_seguro_a(KD_ENLACE_TODOS, NET_MSG_ROOM, buf, (uint16_t)n);
    if ( ESP_ERR_NO_MEM != e )
    {
        K->room_dirty = false;
    }   /* sent, or no one to send it to */
}

/** @brief A race starts here: the circuit, the grid every Dot builds the same, my kart's word at tick 0. */
static void race_begin(const net_start_t *s)
{
    K->start = *s;
    K->load(s->circuit);
    net_host_start(&K->H, K->track, (race_cc_t)s->room.cc, s->seed, s->room.people, s->room.race_id);
    const uint8_t me = K->lobby.me;
    net_host_snap(&K->H, me, &K->snap);
    K->heard = K->snap;
    net_pred_init(&K->pred);
    net_pred_auth(&K->pred, 0, 0, &K->snap.me, K->snap.clock, K->snap.phase);
    net_interp_init(&K->ip);
    net_interp_put(&K->ip, &K->snap, esp_timer_get_time());
    K->view_fresh = true;
    K->racing = true;
    K->last_fed = 0;
    K->last_us = esp_timer_get_time();
    K->heard_ms = K->link_ok_ms = kode_sys_time_ms();
    K->silent_told = 0;
    K->home_ms = K->first_home_ms = 0;
    K->count = -1;
    lobby_racing(&K->lobby);
    KLOG_I(TAG, "race %u: %s, %ucc, round %u, people %02x, I am %u", s->room.race_id, mp_circuit(s->circuit)->name,
           50u * (s->room.cc + 1u), s->room.round, s->room.people, me);
}

/** @brief Host: a race starts for everyone (the room's circuit, or the cup's round). */
static void host_go(void)
{
    net_start_t s = { .room = K->lobby.room, .circuit = (uint8_t)lobby_circuit(&K->lobby), .seed = esp_random(),
                      .t0_us = kd_enlace_ahora_us() + START_LEAD_US };
    uint8_t buf[NET_MAX_BYTES];
    const size_t n = net_start_encode(buf, &s);
    const esp_err_t e = kd_enlace_seguro_a(KD_ENLACE_TODOS, NET_MSG_START, buf, (uint16_t)n);
    if ( ESP_OK != e )
    {
        KLOG_W(TAG, "START not sent (%d): racing alone", (int)e);
    }
    race_begin(&s);
}

/**
 * @brief The link is up: the room opens, a guest learns its number. From the service, or from the host's first word:
 *        that can come in the same breath the link does, and a guest that took it before knowing its number would
 *        race as the host's kart.
 */
static void link_up(kd_enlace_estado_t st)
{
    lobby_t *l = &K->lobby;
    if ( (LB_OPENING != l->stage) || (!l->host && l->foreign) )
    {
        return;
    }
    if ( l->host && (KD_ENLACE_ESPERANDO == st || KD_ENLACE_LISTO == st) )
    {
        lobby_linked(l, 0);
        (void)lobby_present(l, present_now());
        K->room_dirty = true;
    }
    else if ( !l->host && (KD_ENLACE_LISTO == st) && (kd_enlace_yo() > 0) && (kd_enlace_yo() < NET_PLAYERS) )
    {
        lobby_linked(l, kd_enlace_yo());
        (void)lobby_present(l, present_now());
    }
    if ( LB_OPENING != l->stage )
    {
        K->link_ok_ms = K->heard_ms = kode_sys_time_ms();
        snprintf(K->status, sizeof K->status, "%s", kd_enlace_red());
        if ( l->host )
        {
            KLOG_I(TAG, "%s %s as player %u", "hosting", kd_enlace_red(), l->me);
        }
        else
        {
            KLOG_I(TAG, "%s %s as player %u", "joined", kd_enlace_red(), l->me);
        }
    }
}

/**
 * @brief Guest: my number is the link's. Back in after a moment out, the link may have given me another: the lobby
 *        follows it, and a race I was in under the old one is not mine any more (the room, for the next).
 */
static void guest_number(void)
{
    lobby_t *l = &K->lobby;
    const uint8_t yo = kd_enlace_yo();
    if ( l->host || (LB_PICK == l->stage) || (LB_OPENING == l->stage) || (LB_LOST == l->stage) )
    {
        return;
    }
    if ( (kd_enlace_estado() != KD_ENLACE_LISTO) || (0 == yo) || (NET_PLAYERS <= yo) || (yo == l->me) )
    {
        return;
    }
    KLOG_I(TAG, "back in as player %u (was %u)", yo, l->me);
    l->me = yo;
    if ( K->racing )
    {
        K->racing = false;
        l->stage = LB_ROOM;
    }
}

static void on_msg(uint8_t type, uint8_t from, const void *d, uint16_t len, void *ctx)
{
    (void)ctx;
    if ( !K || !K->on )
    {
        return;
    }
    lobby_t *l = &K->lobby;
    if ( (1 <= len) && (((const uint8_t *)d)[0] != NET_VERSION) )
    {
        /* Another Kody Kart: nothing it says can be read. The host hands its kart to a rival (NET_SILENT_TICKS). */
        if ( !l->host && (0 == from) )
        {
            l->foreign = 1;   /* its room cannot be read: this Dot stays out of it, and says why (BOT: give up) */
            K->racing = false;
            if ( LB_PICK != l->stage )
            {
                l->stage = LB_OPENING;
            }
        }
        return;   /* a guest's: find_old() tells */
    }
    if ( l->host && (0 < from) && (NET_PLAYERS > from) )
    {
        K->known |= (uint8_t)(1u << from);
    }
    if ( !l->host && (LB_OPENING == l->stage || LB_LOST == l->stage) && (NET_MSG_ROOM == type || NET_MSG_START == type) )
    {
        /* The host's word: the link is up (or back). In with the number the link gives now. */
        if ( LB_LOST == l->stage )
        {
            l->stage = LB_OPENING;
            K->racing = false;
        }
        link_up(kd_enlace_estado());
        if ( LB_OPENING == l->stage )
        {
            return;
        }   /* not in yet: not my room's word */
    }
    if ( (NET_MSG_ROOM == type) || (NET_MSG_START == type) )
    {
        guest_number();
    }
    switch ( type )
    {
    case NET_MSG_INPUT: {
        uint8_t slot;
        if ( !l->host || !K->racing || (0 == from) || (NET_PLAYERS <= from) || !(K->H.people & (1u << from)) )
        {
            return;
        }
        if ( (2 > len) || (((const uint8_t *)d)[1] != from) )
        {
            return;
        }   /* a Dot speaks for its own kart only */
        (void)net_input_decode(d, len, K->H.race_id, &slot, &K->H.feed[from]);
        return;
    }
    case NET_MSG_SNAP: {
        net_snap_t s;
        if ( l->host || (0 != from) || !K->racing || !net_snap_decode(d, len, l->me, &s) )
        {
            return;
        }
        if ( (s.race_id != K->start.room.race_id) || (s.tick <= K->snap.tick) )
        {
            return;
        }
        K->snap = s;
        K->snaps_rx++;
        K->heard_ms = kode_sys_time_ms();
        net_pred_auth(&K->pred, s.tick, s.acked, &s.me, s.clock, s.phase);
        net_interp_put(&K->ip, &s, esp_timer_get_time());
        return;
    }
    case NET_MSG_ROOM: {
        net_room_t r;
        if ( l->host || (0 != from) || !net_room_decode(d, len, &r) )
        {
            return;
        }
        const uint8_t was = l->stage;
        lobby_room(l, &r);
        if ( (LB_ROOM == l->stage) && (LB_ROOM != was) )
        {
            K->racing = false;
        }
        return;
    }
    case NET_MSG_START: {
        net_start_t s;
        if ( l->host || (0 != from) || !net_start_decode(d, len, &s) )
        {
            return;
        }
        lobby_room(l, &s.room);
        if ( !(s.room.people & (1u << l->me)) )
        {
            return;
        }   /* joined while it was being set up: the next one */
        race_begin(&s);
        return;
    }
    default:
        return;
    }
}

static void on_event(kd_enlace_evento_t ev, uint8_t who, void *ctx)
{
    (void)ctx;
    if ( !K || !K->on )
    {
        return;
    }
    lobby_t *l = &K->lobby;
    if ( !l->host && (0 == who) && (KD_ENLACE_EV_SALE == ev) )
    {
        l->stage = LB_LOST;
        K->racing = false;
        KLOG_I(TAG, "the host left");
        return;
    }
    if ( l->host && (KD_ENLACE_EV_SALE == ev) && (NET_PLAYERS > who) )
    {
        K->known &= (uint8_t)~(1u << who);   /* whoever takes the number next says its own version */
        K->in_ms[who] = 0;
    }
    if ( l->host && (KD_ENLACE_EV_SALE == ev) && K->racing && (NET_PLAYERS > who) )
    {
        net_host_leave(&K->H, who);   /* a rival drives the kart home */
        KLOG_I(TAG, "player %u left: a rival takes the kart", who);
    }
    if ( l->host && (KD_ENLACE_EV_ENTRA == ev) )
    {
        K->room_dirty = true;
    }   /* the newcomer hears the room */
    if ( lobby_present(l, present_now()) == LB_ROOM_CHANGED )
    {
        K->room_dirty = true;
    }
}

/* ---- the AO's side ------------------------------------------------------------------------- */

void kn_init(track_t *track, void (*load_circuit)(int circuit))
{
    if ( K )
    {
        return;
    }
    K = heap_caps_calloc(1, sizeof *K, MALLOC_CAP_SPIRAM);
    if ( !K )
    {
        KLOG_E(TAG, "no PSRAM for multiplayer");
        return;
    }
    K->track = track;
    K->load = load_circuit;
    if ( KODE_VARIABLES_ADD(VARIABLES) != KODE_OK )
    {
        KLOG_W(TAG, "the mp variable was refused");
    }
    if ( KODE_FUNCTIONS_ADD(FUNCTIONS) != KODE_OK )
    {
        KLOG_W(TAG, "the mp function was refused");
    }
}

void kn_open(void)
{
    if ( !K )
    {
        return;
    }
    lobby_init(&K->lobby);
    K->direct = false;
    K->on = true;
    K->racing = false;
    K->status[0] = 0;
    kd_enlace_al_recibir(on_msg, NULL);
    kd_enlace_al_evento(on_event, NULL);
    (void)kd_enlace_precalentar();
}

gm_action_t kn_open_as(bool host, int cup)
{
    if ( !K )
    {
        return GM_NONE;
    }
    kn_open();
    K->direct = true;
    if ( host )
    {
        K->lobby.pick = 0;
    }
    else
    {
        K->lobby.pick = 1;
    }
    if ( (0 <= cup) && (mp_cup_count() > cup) )
    {
        K->lobby.room.cup = (uint8_t)(cup);
    }
    else
    {
        K->lobby.room.cup = (uint8_t)(0);
    }
    return kn_press(GM_B_TOP);
}

void kn_leaving(void)
{
    kd_enlace_cerrar();            /* a room says goodbye; a warm radio is let go */
    kd_enlace_banda_restaurar();   /* at once, whatever the radio's worker still has to do */
}

bool kn_on(void)
{
    return K && K->on;
}

bool kn_racing(void)
{
    return kn_on() && K->racing;
}

gm_screen_t kn_screen(void)
{
    if ( kn_on() )
    {
        return lobby_screen(&K->lobby);
    }
    else
    {
        return GM_MENU;
    }
}

gm_action_t kn_press(gm_button_t b)
{
    if ( !kn_on() )
    {
        return GM_NONE;
    }
    lb_action_t a = lobby_press(&K->lobby, b);
    if ( (LB_CLOSE == a) && K->direct )
    {
        a = LB_LEAVE;
    }   /* from the hub, BOT out of the room is the hub again */
    switch ( a )
    {
    case LB_TICK:
        return GM_TICK;
    case LB_OPEN_HOST:
        K->known = K->old = 0;
        memset(K->in_ms, 0, sizeof K->in_ms);
        if ( kd_enlace_crear(GAME_ID) != ESP_OK )
        {
            snprintf(K->status, sizeof K->status, "THE RADIO WOULD NOT START");
        }
        return GM_TICK;
    case LB_OPEN_JOIN:
        if ( kd_enlace_unirse(GAME_ID) != ESP_OK )
        {
            snprintf(K->status, sizeof K->status, "THE RADIO WOULD NOT START");
        }
        return GM_TICK;
    case LB_CLOSE:
        close_link();
        return GM_TICK;
    case LB_LEAVE:
        kd_enlace_cerrar();
        kd_enlace_precalentar_soltar();
        kd_enlace_al_recibir(NULL, NULL);
        kd_enlace_al_evento(NULL, NULL);
        K->on = false;
        K->racing = false;
        return GM_QUIT_RACE;
    case LB_ROOM_CHANGED:
        K->room_dirty = true;
        return GM_TICK;
    case LB_GO:
        host_go();
        return GM_TICK;
    case LB_TO_STANDINGS:
        K->room_dirty = true;
        return GM_CUP_OVER;
    case LB_TO_ROOM:
        K->racing = false;
        K->room_dirty = true;
        return GM_TICK;
    default:
        return GM_NONE;
    }
}

void kn_service(void)
{
    if ( !kn_on() )
    {
        return;
    }
    kd_enlace_servir();
    lobby_t *l = &K->lobby;
    const kd_enlace_estado_t st = kd_enlace_estado();
    if ( LB_OPENING == l->stage )
    {
        if ( kd_enlace_ultimo_error() != ESP_OK )
        {
            snprintf(K->status, sizeof K->status, "NO RADIO: BOT, THEN TRY AGAIN");
        }
        else
        {
            link_up(st);
        }
    }
    guest_number();
    if ( !l->host && (KD_ENLACE_LISTO == st) )
    {
        say_hello(kode_sys_time_ms());
    }
    else
    {
        K->hello_ms = kode_sys_time_ms() - HELLO_MS;   /* the first one as soon as the link is up */
    }
    if ( !l->host && (LB_PICK != l->stage) && (LB_OPENING != l->stage) && (LB_LOST != l->stage) )
    {
        /* The host is gone: silent mid race, or the link down for a while (the link says nothing else: no one tells
         * a guest the host left). Its next word, if it comes back, brings the room again (on_msg). */
        const uint32_t now = kode_sys_time_ms();
        if ( KD_ENLACE_LISTO == st )
        {
            K->link_ok_ms = now;
        }
        if ( now - K->link_ok_ms > LOST_MS )
        {
            KLOG_I(TAG, "the host is gone");
            l->stage = LB_LOST;
            K->racing = false;
        }
        else if ( K->racing && (LB_RACE == l->stage) && (now - K->heard_ms > LOST_MS) && (KD_ENLACE_LISTO == st) &&
                   (kd_enlace_yo() > 0) && (kd_enlace_yo() < NET_PLAYERS) )
        {
            /* The link is up but the race says nothing to me (I was out a moment and a rival took my kart, or the
             * host stalled): the room, for the next race. */
            KLOG_I(TAG, "out of the race: the room");
            l->me = kd_enlace_yo();
            l->stage = LB_ROOM;
            K->racing = false;
        }
    }
    if ( l->host && K->racing && (K->H.silent != K->silent_told) )
    {
        for ( int g = 1; NET_PLAYERS > g; g++ )
        {
            if ( (K->H.silent & ~K->silent_told) & (1u << g) )
            {
                KLOG_W(TAG, "player %d said nothing for %u ticks: a rival drives", g, NET_SILENT_TICKS);
                snprintf(K->status, sizeof K->status, "PLAYER %d WENT QUIET", g + 1);
            }
        }
        K->silent_told = K->H.silent;
    }
    if ( l->host )
    {
        if ( LB_ROOM == l->stage )
        {
            find_old(kode_sys_time_ms());
        }
        if ( lobby_present(l, present_now()) == LB_ROOM_CHANGED )
        {
            K->room_dirty = true;
        }
        send_room();
    }
}

/** @brief Every racer's place, by slot. */
static void places(const net_snap_t *s, uint8_t *out)
{
    for ( int i = 0; RACE_KARTS > i; i++ )
    {
        out[i] = s->far[i].place;
    }
}

int kn_race_frame(race_t *view, const kart_input_t *in, uint32_t *race_ev, uint32_t *kart_ev, uint32_t *item_ev)
{
    *race_ev = *kart_ev = *item_ev = 0;
    if ( !kn_racing() )
    {
        return 0;
    }
    lobby_t *l = &K->lobby;
    const int64_t local = esp_timer_get_time();
    float dt = (float)(local - K->last_us) / 1e6f;
    K->last_us = local;
    if ( (0.0f > dt) || (0.1f < dt) )
    {
        dt = 0.1f;
    }
    const int32_t t = net_tick_at(kd_enlace_ahora_us(), K->start.t0_us);
    uint32_t tick;
    if ( 0 < t )
    {
        tick = (uint32_t)t;
    }
    else
    {
        tick = 0u;
    }
    uint8_t bits;
    if ( in )
    {
        bits = net_input_pack(in);
    }
    else
    {
        bits = 0;
    }
    const uint32_t made0 = K->pred.made;
    uint32_t start_ev = 0;
    *kart_ev = net_pred_frame(&K->pred, tick, bits, K->track, (race_cc_t)K->start.room.cc, dt, &start_ev);
    if ( l->host )
    {
        /* My own inputs into my feed, the race up to now, my word, a snapshot to each friend. */
        for ( uint32_t g = K->last_fed + 1; g <= K->pred.made; g++ )
        {
            const int i = (int)(g % NET_RING);
            if ( K->pred.mine.tick[i] == g )
            {
                net_feed_put(&K->H.feed[0], g, (K->pred.mine.bits[i]));
            }
            else
            {
                net_feed_put(&K->H.feed[0], g, 0);
            }
        }
        K->last_fed = K->pred.made;
        net_host_link(&K->H, kd_enlace_rtt_us(), kd_enlace_jitter_us());
        for ( int n = 0; (int32_t)K->H.tick < (int32_t)tick && MAX_CATCHUP > n; n++ )
        {
            net_host_step(&K->H);
        }
        net_host_snap(&K->H, 0, &K->snap);
        net_pred_auth(&K->pred, K->snap.tick, K->snap.acked, &K->snap.me, K->snap.clock, K->snap.phase);
        /* No new ticks in this one: all it can add is the slipstream's push. */
        *kart_ev |= net_pred_frame(&K->pred, tick, (uint8_t)(bits & ~NET_IN_USE), K->track,
                                   (race_cc_t)K->start.room.cc, 0.0f, NULL);
        for ( uint8_t g = 1; NET_PLAYERS > g; g++ )
        {
            if ( !(K->H.people & (1u << g)) )
            {
                continue;
            }
            uint8_t buf[NET_MAX_BYTES];
            const size_t n = net_snap_encode(&K->H, g, buf);
            if ( n && (kd_enlace_rapido_a(g, NET_MSG_SNAP, buf, (uint16_t)n) == ESP_OK) )
            {
                K->snaps_tx++;
            }
        }
    }
    else
    {
        uint8_t recent[NET_REDUNDANT], buf[NET_MAX_BYTES];
        const int n = net_pred_recent(&K->pred, recent, NET_REDUNDANT);
        if ( (0 < n) && (0 < K->pred.made) )
        {
            const size_t len = net_input_encode(buf, l->me, K->start.room.race_id, K->pred.made, recent, n);
            if ( len && (kd_enlace_rapido_a(0, NET_MSG_INPUT, buf, (uint16_t)len) == ESP_OK) )
            {
                K->inputs_tx++;
            }
        }
        net_interp_advance(&K->ip, dt);
    }
    /* What this Dot draws: my kart replayed, the others interpolated (the host's as they are). */
    const kart_t mine = net_pred_kart(&K->pred);
    float clock;
    if ( K->pred.pred_ok )
    {
        clock = K->pred.pred_clock;
    }
    else
    {
        clock = K->snap.clock;
    }
    uint8_t phase;
    if ( K->pred.pred_ok )
    {
        phase = K->pred.pred_phase;
    }
    else
    {
        phase = K->snap.phase;
    }
    if ( K->pred.pred_ok )
    {
        if ( l->host )
        {
            net_view(view, K->track, &K->snap, l->me, &mine, NULL, clock, phase,
                     K->view_fresh);
        }
        else
        {
            net_view(view, K->track, &K->snap, l->me, &mine, (&K->ip), clock, phase,
                     K->view_fresh);
        }
    }
    else
    {
        if ( l->host )
        {
            net_view(view, K->track, &K->snap, l->me, NULL, NULL, clock, phase,
                     K->view_fresh);
        }
        else
        {
            net_view(view, K->track, &K->snap, l->me, NULL, (&K->ip), clock, phase,
                     K->view_fresh);
        }
    }
    view->laps = K->H.race.laps;
    K->view_fresh = false;
    /* What happened to me: my start foreseen, the rest from the host's word as it changed. */
    *race_ev = start_ev;
    const int count = race_count(view);
    if ( (RACE_COUNTING == phase) && (0 <= K->count) && (count != K->count) )
    {
        *race_ev |= RACE_EV_COUNT;
    }
    K->count = count;
    if ( K->snap.tick != K->heard.tick )
    {
        uint32_t iev = 0;
        *race_ev |= net_race_events(&K->heard, &K->snap, K->H.race.laps, &iev) & ~(uint32_t)RACE_EV_GO;
        *item_ev |= iev;
        K->heard = K->snap;
    }
    /* The end: my results a moment after I am home; the host goes on once everyone is (or has waited enough). */
    const uint32_t now = kode_sys_time_ms();
    if ( K->snap.me.finished && !K->home_ms )
    {
        if ( now )
        {
            K->home_ms = now;
        }
        else
        {
            K->home_ms = 1;
        }
    }
    if ( K->home_ms && (now - K->home_ms > RESULTS_MS) )
    {
        lobby_race_over(l);
    }
    if ( l->host )
    {
        bool anyone = false;
        for ( int i = 0; NET_PLAYERS > i; i++ )
        {
            if ( (K->H.people & (1u << i)) && K->H.race.r[i].finished )
            {
                anyone = true;
            }
        }
        if ( anyone && !K->first_home_ms )
        {
            if ( now )
            {
                K->first_home_ms = now;
            }
            else
            {
                K->first_home_ms = 1;
            }
        }
        if ( (LB_RESULTS == l->stage) && !l->can_next &&
            (RACE_DONE == K->H.race.phase || (K->first_home_ms && now - K->first_home_ms > WAIT_ALL_MS)) )
        {
            uint8_t p[RACE_KARTS];
            places(&K->snap, p);
            lobby_score(l, p, K->H.race.n);
        }
    }
    const uint32_t ticks = K->pred.made - made0;
    if ( 8u < ticks )
    {
        return (int)(8u);
    }
    else
    {
        return (int)(ticks);
    }
}

void kn_draw(uint16_t *fb, const race_t *view, uint32_t now_ms)
{
    if ( !kn_on() )
    {
        return;
    }
    const lobby_t *l = &K->lobby;
    switch ( lobby_screen(l) )
    {
    case GM_LOBBY: {
        /* The network's name is for a host still alone; with friends in, only what needs saying. */
        const char *say = K->status;
        if ( (LB_ROOM == l->stage) && l->host && (0 != (l->present & ~1u)) && (0 == strcmp(say, kd_enlace_red())) )
        {
            say = "";
        }
        mp_screens_lobby(fb, l, say, now_ms);
        break;
    }
    case GM_RESULTS: {
        /* The single player's results, the cup's race number from the room; then what comes next. */
        game_t g = { .screen = GM_RESULTS, .mode = GM_SINGLE, .cc = l->room.cc, .round = l->room.round };
        if ( l->room.cup_mode )
        {
            g.mode = GM_GRAND_PRIX;
        }
        screens_results(fb, view, &g, 0, now_ms);
        mp_screens_results_note(fb, l, now_ms);
        break;
    }
    case GM_CUP:
        mp_screens_cup(fb, l, now_ms);
        break;
    default:
        break;
    }
}

gm_action_t kn_console(void)
{
    const uint8_t c = s_cmd;
    if ( !c )
    {
        return GM_NONE;
    }
    s_cmd = 0;
    if ( !K )
    {
        return GM_NONE;
    }
    lobby_t *l = &K->lobby;
    switch ( c )
    {
    case CMD_HOST:
    case CMD_JOIN:
        if ( !K->on )
        {
            kn_open();
        }
        if ( LB_PICK != l->stage )
        {
            return GM_NONE;
        }
        l->pick = CMD_JOIN == c;
        return kn_press(GM_B_TOP);
    case CMD_GO:
        if ( !K->on || !l->host )
        {
            return GM_NONE;
        }
        if ( LB_ROOM == l->stage )
        {
            l->row = LB_ROW_START;
        }
        return kn_press(GM_B_TOP);
    case CMD_SOLO:
        /* The host's race path with no one else: for measuring it on one Dot. */
        if ( !K->on || !l->host || (LB_ROOM != l->stage) )
        {
            return GM_NONE;
        }
        lobby_begin(l, false);
        host_go();
        return GM_TICK;
    case CMD_LEAVE:
        if ( !K->on )
        {
            return GM_NONE;
        }
        l->stage = LB_PICK;
        return kn_press(GM_B_BOT);
    default:
        return GM_NONE;
    }
}
