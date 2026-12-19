/* SPDX-License-Identifier: GPL-3.0-or-later */
/**
 * @file kart_ao.c
 * @brief The race on the glass, from an Active Object of this app.
 *
 * No LVGL: a race redraws the whole glass every frame, and the canvas path
 * (draw buffers a tenth of the glass at a time) held it at 17 fps. The game
 * paints a logical frame half the panel's size (FB_W x FB_H); this doubles
 * every pixel straight into the panel's back buffer and flips it
 * (kdrv_display_back_buffer: no copy). The AO subscribes to the panel and the
 * touch itself, which is all kscreen_start() did.
 *
 * The loop: a static FRAME event posted to itself. kdrv_display_flush_wait()
 * on the previous flip is the pacing (the panel flips at its own frame
 * boundary); one tick of sleep per frame lets the idle task have its turn.
 */
#include "kart_ao.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#include "kdrv_buttons.h"
#include "kdrv_display.h"

#include "esp_async_memcpy.h"
#include "esp_attr.h"
#include "esp_heap_caps.h"
#include "esp_memory_utils.h"
#include "esp_random.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/semphr.h"
#include "freertos/task.h"

#include "bench.h"
#include "font.h"
#include "game.h"
#include "ghost.h"
#include "console.h"
#include "copas.h"
#include "hud.h"
#include "kart.h"
#include "kart_net.h"
#include "race.h"
#include "records.h"
#include "palette.h"
#include "render.h"
#include "screens.h"
#include "sound.h"
#include "track.h"

#define TAG "kart_ao"

#define SC_W 410
#define SC_H 502
#define FB_W RD_W
#define FB_H RD_H
_Static_assert(FB_W * 2 == SC_W && FB_H * 2 == SC_H, "the logical frame is half the glass");

#define FLUSH_WAIT_MS 200
#define FPS_EVERY_MS  5000u

enum KartSignals {
    KART_FRAME_SIG = MAX_SIG,  /**< one frame: step, paint, flip; posted to itself */
    KART_START_SIG,            /**< the console asks for a race: the order waits in s_start */
    KART_BENCH_SIG,            /**< the console asks for the benchmark: the circuit waits in s_bench_circuit */
};

static const QEvt FRAME_EVT = QEVT_INITIALIZER(KART_FRAME_SIG);
static const QEvt START_EVT = QEVT_INITIALIZER(KART_START_SIG);
static const QEvt BENCH_EVT = QEVT_INITIALIZER(KART_BENCH_SIG);
static volatile uint8_t s_press;   /* the console's button + 1 (kart_ao_press), taken by the next frame */

/** @brief The console's one-slot mailbox: written there, read here, then freed. */
static volatile struct { uint8_t busy, mode, cc; } s_start;

typedef struct {
    QActive    super;
    uint16_t  *fb;             /**< FB_W x FB_H, what the game paints */
    uint32_t   fps_t0;
    uint16_t   fps_n;
    uint32_t   busy_us;        /**< paint time over the last second */
    uint32_t   up_us;          /**< doubling into the back buffer, over the last second */
    track_t    track;
    race_t     race;           /**< racer 0 is Kody (a rival too, in the demo behind the title) */
    game_t     game;           /**< which screen, the menu's choices */
    uint32_t   done_at;        /**< when the race ended for the player; 0 = not yet */
    uint8_t    follow;         /**< the racer the camera follows */
    records_t  records;        /**< saved with the SDK */
    ghost_t   *ghost_rec;      /**< the time trial being driven, recorded (PSRAM) */
    ghost_t   *ghost_best;     /**< the circuit's record, played back (PSRAM) */
    uint8_t    fps;            /**< last second's frames */
    uint32_t   news;           /**< REC_NEW_* from the last race */
    uint32_t   led_rgb;        /**< what the LED shows now; 0xFFFFFFFF = not set yet */
    uint32_t   rumble_at;      /**< next off-road buzz */
    uint32_t   bot_down_ms;    /**< when BOT went down; 0 = it is up */
    bool       use_item;       /**< BOT was tapped: use the item next step */
    bool       touching;       /**< a finger is down: one touch, one press */
    uint32_t   race_ev, kart_ev, item_ev;   /**< what happened since the last frame */
    float      cam_angle;      /**< the chase camera's heading: lags the kart's */
    float      cam_kick;       /**< 0..1: how much a turbo widens the view */
    float      shake;          /**< seconds of camera shake left */
    uint32_t   last_ms;
    float      acc;            /**< seconds not yet stepped */
    bool       mp_racing;      /**< a race with friends is on the glass (kart_net.c draws it into `race`) */
    /* The profiler (bench.h): this frame's stages, when the last frame started, the benchmark's state. */
    uint32_t   st[PF_N];
    int64_t    frame_t0;
    uint8_t    bench_state;    /**< BENCH_IDLE .. BENCH_DONE */
    uint8_t    bench_circuit;  /**< 1..24, the menu's numbering */
    int64_t    bench_t0;
    uint32_t   bench_snd0;     /**< g_sound_busy_us at the benchmark's start */
    uint32_t   live_snd0;
} KartAo;

enum { BENCH_IDLE = 0, BENCH_ARMED, BENCH_RUN, BENCH_DONE };

/* In PSRAM (kart_ao's initial transition): ~49 KB the internal RAM keeps for the frame. */
static bench_t       *s_bench;      /* the benchmark's 30 s */
static bench_t       *s_live;       /* the last few seconds, whatever is on the glass */
static bench_result_t s_bres, s_lres;
static uint32_t      *s_scratch;
static float          s_bench_snd, s_live_snd;   /* the sound task's share of a core, % */
static volatile uint8_t s_bench_circuit;
static volatile bool  s_prof_log;
static volatile bool  s_autopilot;   /* the console's: the rivals' brain drives Kody in a race on this Dot alone */

/* The frame path's optimizations, all on; the console can switch them off one by one
 * (`function name="opt" arg=<bits>`) to measure each with the benchmark. */
enum { OPT_SKY = 1u << 2, OPT_DMA = 1u << 3, OPT_PRESENT = 1u << 4, OPT_ALL = OPT_SKY | OPT_DMA | OPT_PRESENT };
static volatile uint32_t s_opt = OPT_ALL;
static uint16_t *s_pano;   /* the sky's panorama (rd_sky_cache()), PSRAM */
static bool s_pano_on;

void kart_ao_opt(uint32_t bits)
{
    s_opt = bits;
}

static inline int64_t now_us(void)
{
    return esp_timer_get_time();
}
static uint32_t hud_clock(void)
{
    return (uint32_t)esp_timer_get_time();
}

static QEvtPtr     l_queue[KQP_AO_QUEUE_LEN];
static StackType_t l_stack[KQP_AO_STACK_BYTES / sizeof(StackType_t)];

static KartAo l_ao;
QActive * const AO_Kart = &l_ao.super;

static QState KartAo_initial(KartAo * const me, void const * const par);
static QState KartAo_running(KartAo * const me, QEvt const * const e);
static QState KartAo_waiting(KartAo * const me, QEvt const * const e);
static QState KartAo_racing(KartAo * const me, QEvt const * const e);

/* ---- the picture ------------------------------------------------------------ */

/* ---- the doubling by DMA ------------------------------------------------------
 * The CPU doubles STRIP logical rows at a time into a small buffer in internal
 * RAM (both copies of each row: they are next to each other on the glass) and
 * the AXI-GDMA carries the strip into the back buffer in PSRAM while the CPU
 * doubles the next one. The CPU never writes the back buffer through the cache,
 * so nothing has to be written back. A DMA strip must be whole cache lines:
 * 8 logical rows are 16 panel rows of 820 bytes = 205 lines; the last
 * FB_H % 8 rows are doubled by the CPU. */
#define STRIP      8
#define STRIP_BUFS 2
#define STRIP_BYTES (STRIP * 2 * SC_W * sizeof(uint16_t))
static async_memcpy_handle_t s_mcp;
static uint16_t *s_strip[STRIP_BUFS];
static SemaphoreHandle_t s_strip_free;   /* counting: strips not in the DMA's hands */
static bool s_dma_bad;

static bool IRAM_ATTR strip_done(async_memcpy_handle_t mcp, async_memcpy_event_t *e, void *arg)
{
    (void)mcp; (void)e; (void)arg;
    BaseType_t woke = pdFALSE;
    xSemaphoreGiveFromISR(s_strip_free, &woke);
    return woke == pdTRUE;
}

static bool dma_ready(void)
{
    if ( s_mcp )
    {
        return true;
    }
    if ( s_dma_bad )
    {
        return false;
    }
    async_memcpy_config_t cfg = ASYNC_MEMCPY_DEFAULT_CONFIG();
    cfg.backlog = STRIP_BUFS + 1;
    cfg.dma_burst_size = 64;
    s_strip_free = xSemaphoreCreateCounting(STRIP_BUFS, STRIP_BUFS);
    for ( int i = 0; STRIP_BUFS > i; i++ )
    {
        s_strip[i] = heap_caps_aligned_alloc(64, STRIP_BYTES, MALLOC_CAP_INTERNAL | MALLOC_CAP_DMA);
    }
    bool bufs = NULL != s_strip_free;
    for ( int i = 0; STRIP_BUFS > i; i++ )
    {
        bufs = bufs && s_strip[i];
    }
    esp_err_t err = ESP_ERR_NO_MEM;
    if ( bufs )
    {
        err = esp_async_memcpy_install_gdma_axi(&cfg, &s_mcp);
    }
    if ( ESP_OK != err )
    {
        KLOG_E(TAG, "no DMA for the doubling (%s): the CPU does it", esp_err_to_name(err));
        s_dma_bad = true;
        s_mcp = NULL;
        return false;
    }
    return true;
}

/* The DMA doubles only a race on this Dot alone: anywhere else (the menus, the lobby, a race
 * with friends) its strips' internal RAM is the radio's, free before CREATE or JOIN can bring
 * the C5 up. Set by the AO every frame, read by whoever flips. */
static volatile bool s_dma_wanted;

/** @brief Give the strips' internal RAM back. */
static void dma_release(void)
{
    if ( !s_mcp )
    {
        return;
    }
    (void)esp_async_memcpy_uninstall(s_mcp);   /* every strip is back: upscale_dma() waits for them */
    s_mcp = NULL;
    for ( int i = 0; STRIP_BUFS > i; i++ )
    {
        heap_caps_free(s_strip[i]);
        s_strip[i] = NULL;
    }
    vSemaphoreDelete(s_strip_free);
    s_strip_free = NULL;
    KLOG_I(TAG, "the doubling's DMA is off outside a race alone: its RAM is the radio's");
}

static void double_rows(const uint16_t *src, uint16_t *dst, int rows)
{
    for ( int y = 0; y < rows; y++ )
    {
        const uint16_t *s = src + y * FB_W;
        uint32_t *d0 = (uint32_t *)(dst + (2 * y) * SC_W);
        for ( int x = 0; FB_W > x; x++ )
        {
            d0[x] = (uint32_t)s[x] * 0x00010001u;
        }
        memcpy(dst + (2 * y + 1) * SC_W, d0, SC_W * sizeof(uint16_t));
    }
}

/** @brief The doubling, strip by strip through the DMA. False: it could not start (the CPU does it). */
static bool upscale_dma(const uint16_t *src, uint16_t *dst)
{
    if ( !dma_ready() )
    {
        return false;
    }
    const int whole = FB_H - FB_H % STRIP;
    int k = 0;
    for ( int y = 0; y < whole; y += STRIP, k++ )
    {
        if ( xSemaphoreTake(s_strip_free, pdMS_TO_TICKS(100)) != pdTRUE )
        {
            KLOG_E(TAG, "the DMA stalled");
            break;
        }
        uint16_t *buf = s_strip[k % STRIP_BUFS];
        double_rows(src + y * FB_W, buf, STRIP);
        if ( esp_async_memcpy(s_mcp, dst + 2 * y * SC_W, buf, STRIP_BYTES, strip_done, NULL) != ESP_OK )
        {
            /* Not taken: do it by hand and give the strip back. */
            memcpy(dst + 2 * y * SC_W, buf, STRIP_BYTES);
            xSemaphoreGive(s_strip_free);
        }
    }
    double_rows(src + whole * FB_W, dst + 2 * whole * SC_W, FB_H - whole);
    /* Every strip back: the frame is whole in PSRAM. */
    for ( int i = 0; STRIP_BUFS > i; i++ )
    {
        (void)xSemaphoreTake(s_strip_free, pdMS_TO_TICKS(100));
    }
    for ( int i = 0; STRIP_BUFS > i; i++ )
    {
        xSemaphoreGive(s_strip_free);
    }
    return true;
}

/** @brief Double every logical pixel into the panel: one word per pixel pair. */
static void upscale(const uint16_t *src, uint16_t *dst)
{
    for ( int y = 0; FB_H > y; y++ )
    {
        const uint16_t *s = src + y * FB_W;
        uint32_t *d0 = (uint32_t *)(dst + (2 * y) * SC_W);
        for ( int x = 0; FB_W > x; x++ )
        {
            d0[x] = (uint32_t)s[x] * 0x00010001u;
        }
        memcpy(dst + (2 * y + 1) * SC_W, d0, SC_W * sizeof(uint16_t));
    }
}

#define STEP      (1.0f / 60.0f)
#define CAM_BACK  22.0f
#define CAM_LAG   6.0f    /* how fast the camera swings round behind the kart, 1/s */

#define HOME_HOLD_MS 1000   /* BOT held this long goes home; shorter uses the item */

/**
 * @brief The buttons, as the kart wants them: TOP is the throttle (the
 *        Dot's "A"), the pad steers, DOWN brakes, UP hops and drifts. BOT
 *        tapped uses the item - that arrives as an edge from the events.
 */
static kart_input_t read_input(KartAo * const me)
{
    const uint32_t b = kode_sys_button_read_mask();
    kart_input_t in = { 0 };
    if ( b & (1u << KDRV_BTN_LEFT) )
    {
        in.steer -= 1.0f;
    }
    if ( b & (1u << KDRV_BTN_RIGHT) )
    {
        in.steer += 1.0f;
    }
    in.gas = (b & (1u << KDRV_BTN_TOP)) != 0;
    in.brake = (b & (1u << KDRV_BTN_DOWN)) != 0;
    in.hop = (b & (1u << KDRV_BTN_UP)) != 0;
    in.use = me->use_item;
    me->use_item = false;
    return in;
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

/** @brief The chase camera's own step, one per step of the race. */
static void camera_tick(KartAo * const me)
{
    const kart_t * const k = &me->race.r[me->follow].k;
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
    me->cam_angle = wrap_pi(me->cam_angle + wrap_pi(target - me->cam_angle) * fminf(1.0f, CAM_LAG * STEP));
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
    if ( kick > me->cam_kick )
    {
        me->cam_kick += (kick - me->cam_kick) * fminf(1.0f, 8.0f * STEP);
    }
    else
    {
        me->cam_kick += (kick - me->cam_kick) * fminf(1.0f, 2.5f * STEP);
    }
    me->shake = fmaxf(0.0f, me->shake - STEP);
}

/** @brief Fixed steps of physics for the time that passed. */
static void step(KartAo * const me, uint32_t now)
{
    me->acc += (float)(now - me->last_ms) / 1000.0f;
    me->last_ms = now;
    if ( 4 * STEP < me->acc )
    {
        me->acc = 4 * STEP;
    }   /* a long stall is not a teleport */
    kart_input_t in = { 0 };
    if ( GM_RACE == me->game.screen )
    {
        in = read_input(me);
    }
    if ( kn_racing() )
    {
        /* A race with friends: the host's race, this Dot's kart foreseen (kart_net.c), drawn into me->race. */
        uint32_t re, ke, ie;
        int n;
        if ( GM_RACE == me->game.screen )
        {
            n = kn_race_frame(&me->race, &in, &re, &ke, &ie);
        }
        else
        {
            n = kn_race_frame(&me->race, NULL, &re, &ke, &ie);
        }
        me->race_ev |= re;
        me->kart_ev |= ke;
        me->item_ev |= ie;
        if ( !me->mp_racing )
        {
            me->mp_racing = true;
            me->follow = 0;
            me->cam_angle = me->race.r[0].k.angle;
            me->cam_kick = me->shake = 0.0f;
        }
        for ( int i = 0; i < n; i++ )
        {
            camera_tick(me);
        }
        me->acc = 0.0f;
        return;
    }
    if ( GM_PAUSE == me->game.screen )
    {
        me->acc = 0.0f;
    }
    while ( STEP <= me->acc )
    {
        me->acc -= STEP;
        uint32_t kev, iev;
        me->race_ev |= race_step(&me->race, &in, STEP, &kev, &iev);
        me->kart_ev |= kev;
        me->item_ev |= iev;
        if ( me->ghost_rec && (1 == me->race.n) && (RACE_RUNNING == me->race.phase) && !me->race.r[0].finished )
        {
            ghost_add(me->ghost_rec, me->race.clock, me->race.r[0].k.x, me->race.r[0].k.y, me->race.r[0].k.angle);
        }
        in.use = false;   /* one step only */
        camera_tick(me);
    }
}

static void chase_camera(const KartAo * const me, rd_camera_t *cam, uint32_t now)
{
    cam->angle = me->cam_angle;
    const kart_t * const k = &me->race.r[me->follow].k;
    const float back = CAM_BACK + 5.0f * me->cam_kick;
    cam->x = k->x - cosf(cam->angle) * back;
    cam->y = k->y - sinf(cam->angle) * back;
    cam->height = 17.0f;
    cam->focal = 110.0f - 22.0f * me->cam_kick;
    /* The fly-in: through the countdown's first moments the eye swoops down from
     * high over the grid, swinging round, to its place behind the kart. */
    const race_t * const r = &me->race;
    if ( (RACE_COUNTING == r->phase) && !r->r[0].cpu )
    {
        const float u = fminf(1.0f, (r->clock + RACE_COUNTDOWN) / 1.6f);   /* 0 .. 1 */
        const float e = 1.0f - (1.0f - u) * (1.0f - u) * (1.0f - u);       /* ease out */
        const float far = 1.0f - e;
        const float swing = 1.2f * far;
        cam->angle = me->cam_angle + swing;
        const float dist = back + 90.0f * far;
        cam->x = k->x - cosf(cam->angle) * dist;
        cam->y = k->y - sinf(cam->angle) * dist;
        cam->height = 17.0f + 60.0f * far;
    }
    if ( 0.0f < me->shake )
    {
        /* A jolt: a quick wobble of the eye's height and heading, dying out. */
        const float a = me->shake * 4.0f;
        cam->height += a * sinf((float)now * 0.09f);
        cam->angle += 0.02f * a * sinf((float)now * 0.13f);
    }
}

/* ---- what the player feels and sees on the LED ---------------------------- */

static void buzz(uint16_t ms, uint8_t gain)
{
    (void)kode_sys_haptic_play_buzz(ms, gain);
}

static void feel(KartAo * const me, uint32_t now)
{
    const uint32_t re = me->race_ev, ke = me->kart_ev, ie = me->item_ev;
    const kart_t * const k = &me->race.r[0].k;
    if ( ie & ITEM_EV_HIT )
    {
        me->shake = 0.5f;
    }
    if ( ke & KART_EV_WALL )
    {
        me->shake = fmaxf(me->shake, 0.3f);
    }
    if ( ie & ITEM_EV_HIT )
    {
        buzz(220, 90);
    }
    else if ( ke & KART_EV_WALL )
    {
        buzz(60, 80);
    }
    else if ( ie & (ITEM_EV_GOT | ITEM_EV_USE) )
    {
        buzz(20, 50);
    }
    else if ( re & RACE_EV_GO )
    {
        buzz(90, 70);
    }
    else if ( re & RACE_EV_BUMP )
    {
        buzz(30, 60);
    }
    else if ( ke & (KART_EV_MINITURBO | KART_EV_PAD) )
    {
        buzz(25, 60);
    }
    else if ( (TK_GRASS == k->surface || TK_SAND == k->surface) && (fabsf(k->speed) > 40.0f) && (0.0f >= k->hop) &&
             ((int32_t)(now - me->rumble_at) >= 0) )
    {
        buzz(15, 40);   /* the rough under the wheels */
        me->rumble_at = now + 160u;
    }
}

static uint32_t led_colour(const KartAo * const me, uint32_t now)
{
    const race_t * const r = &me->race;
    const racer_t * const x = &r->r[0];
    if ( RACE_COUNTING == r->phase )
    {
        return 0xC00000;
    }
    if ( x->finished )
    {
        if ( 1 == x->place )
        {
            return 0xFFB000;
        }
        else if ( 2 == x->place )
        {
            return 0xA0A0B0;
        }
        else if ( 3 == x->place )
        {
            return 0xA05020;
        }
        else
        {
            return 0;
        }
    }
    if ( 1.0f > r->clock )
    {
        return 0x00C000;
    }
    if ( race_wrong_way(r) )
    {
        if ( (now / 300u) % 2u )
        {
            return 0xC00000;
        }
        else
        {
            return 0;
        }
    }
    if ( 0.0f < x->k.boost )
    {
        return 0xFFA000;
    }
    switch ( kart_charge_level(&x->k) )
    {
    case 2: return 0xFF5000;
    case 1: return 0x0060FF;
    default: return 0;
    }
}

static void led(KartAo * const me, uint32_t now)
{
    const uint32_t c = led_colour(me, now);
    if ( c == me->led_rgb )
    {
        return;
    }
    if ( kode_sys_led_set_rgb((uint8_t)(c >> 16), (uint8_t)(c >> 8), (uint8_t)c) == KODE_OK )
    {
        me->led_rgb = c;
    }
}

/** @brief In a time trial, where the circuit's record ghost is now (if it was set at this engine). */
static bool trial_ghost(const KartAo * const me, float *x, float *y, float *a)
{
    const ghost_t *g = me->ghost_best;
    if ( !g || (GM_TIME_TRIAL != me->game.mode) || me->race.r[0].cpu || !g->n || (g->cc != me->game.cc) ||
        (g->circuit != me->game.circuit) )
    {
        return false;
    }
    if ( (GM_RACE != me->game.screen) && (GM_PAUSE != me->game.screen) )
    {
        return false;
    }
    if ( RACE_COUNTING == me->race.phase )
    {
        return ghost_at(g, 0.0f, x, y, a);
    }
    else
    {
        return ghost_at(g, (me->race.clock), x, y, a);
    }
}

/** @brief One thing standing on the track: a kart or an item, and how far ahead of the eye. */
typedef struct { float depth; int16_t kind; int16_t i; } drawable_t;

enum { DR_KART = 0, DR_BOX, DR_SEED, DR_SHOT, DR_DECOR, DR_GHOST };
#define MAX_DRAW (RACE_KARTS + ITEM_MAX_BOXES + ITEM_MAX_SEEDS + ITEM_MAX_SHOTS + TK_MAX_DECOR)
#define DRAW_FAR 520.0f

/** @brief Everything on the track, the farthest first, so the near ones cover them. */
static void draw_things(KartAo * const me, const rd_camera_t *cam, uint32_t now)
{
    const float fx = cosf(cam->angle), fy = sinf(cam->angle);
    const items_t *it = &me->race.items;
    drawable_t d[MAX_DRAW];
    int n = 0;
#define ADD(K, I, X, Y)                                                          \
    do {                                                                         \
        const float z = ((X) - cam->x) * fx + ((Y) - cam->y) * fy;               \
        if (z > 4.0f && z < DRAW_FAR) d[n++] = (drawable_t){ z, (K), (int16_t)(I) }; \
    } while (0)
    for ( int i = 0; i < me->race.n; i++ )
    {
        ADD(DR_KART, i, me->race.r[i].k.x, me->race.r[i].k.y);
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
    float gx, gy, ga;
    const bool ghost = trial_ghost(me, &gx, &gy, &ga);
    if ( ghost )
    {
        ADD(DR_GHOST, 0, gx, gy);
    }
    for ( int i = 0; i < me->track.n_decor; i++ )
    {
        /* Only what is in front and roughly in view: the decor is the bulk of the list. */
        const tk_decor_t *dc = &me->track.decor[i];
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
            const racer_t *x = &me->race.r[i];
            const kart_t *kk = &x->k;
            rd_kart_fx_t f = {
                .x = kk->x, .y = kk->y, .angle = kk->angle, .lift = 0.0f,
                .drift = kk->drift, .charge = (uint8_t)kart_charge_level(kk), .boost = 0.0f < kk->boost,
                .rough = (TK_GRASS == kk->surface || TK_SAND == kk->surface) && fabsf(kk->speed) > 30.0f,
                .star = 0.0f < kk->star, .dizzy = 0.0f < kk->spin,
            };
            if ( 0.0f < kk->hop )
            {
                f.lift = 2.0f;   /* a hop lifts the kart off the road */
            }
            rd_kart_fx(me->fb, cam, &f, x->who, now);
            break;
        }
        case DR_BOX: rd_billboard(me->fb, cam, it->boxes[i].x, it->boxes[i].y, bob, RD_BOX, 7.0f); break;
        case DR_SEED: rd_billboard(me->fb, cam, it->seeds[i].x, it->seeds[i].y, 0.5f, RD_SEED, 3.0f); break;
        case DR_DECOR: rd_decor(me->fb, cam, me->track.decor[i].x, me->track.decor[i].y, me->track.decor[i].kind); break;
        case DR_GHOST: rd_kart_ghost(me->fb, cam, gx, gy, ga); break;
        case DR_SHOT:
            if ( IT_PEEL == it->shots[i].kind )
            {
                rd_billboard(me->fb, cam, it->shots[i].x, it->shots[i].y, 0.0f, RD_PEEL, 6.0f);
            }
            else
            {
                rd_billboard(me->fb, cam, it->shots[i].x, it->shots[i].y, 0.0f, RD_ACORN, 4.5f);
            }
            break;
        default: break;
        }
    }
}

static bool s_in_flight;   /* a flip was posted and not waited for yet (the AO's or the present task's) */

/** @brief Wait for the last flip, double @p fb into the back buffer, flip. Times in @p st. */
static void present(const uint16_t *fb, uint32_t *st)
{
    const int64_t w0 = now_us();
    if ( s_in_flight )
    {
        (void)kdrv_display_flush_wait(FLUSH_WAIT_MS);
        s_in_flight = false;
    }
    uint16_t * const back = kdrv_display_back_buffer();
    const int64_t u0 = now_us();
    st[PF_WAIT] = (uint32_t)(u0 - w0);
    if ( !back )
    {
        return;
    }
    const bool dma = s_dma_wanted && (s_opt & OPT_DMA);
    if ( !dma )
    {
        dma_release();
    }
    if ( !dma || !upscale_dma(fb, back) )
    {
        upscale(fb, back);
    }
    const int64_t p0 = now_us();
    st[PF_UP] = (uint32_t)(p0 - u0);
    FlushEvt * const ev = Q_NEW_X(FlushEvt, 0U, DISPLAY_FLUSH_SIG);
    if ( !ev )
    {
        return;
    }
    ev->x1 = 0;
    ev->y1 = 0;
    ev->x2 = SC_W;
    ev->y2 = SC_H;
    ev->pixels = (uint8_t *)back;
    ev->last = true;
    QACTIVE_POST(AO_Display, &ev->super, AO_Kart);
    s_in_flight = true;
    st[PF_POST] = (uint32_t)(now_us() - p0);
}

/* ---- the present task: the flip on the other core ------------------------------
 * Two logical frames: the AO paints one while this task waits for the panel's
 * flip, doubles the other into the back buffer and flips it. The AO waits only
 * when it is a whole frame ahead. */
static QueueHandle_t     s_present_q;      /* the frame to show */
static SemaphoreHandle_t s_present_free;   /* given when the task is done with a frame: the AO may paint it */
static uint16_t         *s_fbs[2];
static uint32_t          s_present_st[PF_N];
static bool              s_presenting;     /* the AO hands its frames to the task */
static bool              s_present_bad;

static void present_task(void *arg)
{
    (void)arg;
    for ( ;; )
    {
        const uint16_t *fb;
        if ( xQueueReceive(s_present_q, &fb, portMAX_DELAY) != pdTRUE )
        {
            continue;
        }
        uint32_t st[PF_N] = { 0 };
        present(fb, st);
        s_present_st[PF_WAIT] = st[PF_WAIT];
        s_present_st[PF_UP] = st[PF_UP];
        s_present_st[PF_POST] = st[PF_POST];
        (void)xSemaphoreGive(s_present_free);
    }
}

static bool present_ready(KartAo * const me)
{
    if ( s_present_q )
    {
        return true;
    }
    if ( s_present_bad )
    {
        return false;
    }
    s_fbs[0] = me->fb;
    s_fbs[1] = heap_caps_malloc((size_t)FB_W * FB_H * sizeof(uint16_t), MALLOC_CAP_SPIRAM);   /* as the first */
    s_present_free = xSemaphoreCreateCounting(1, 1);   /* the frame not being painted is free */
    s_present_q = xQueueCreate(1, sizeof(uint16_t *));   /* before the task: it waits on it at once */
    if ( !s_fbs[1] || !s_present_free || !s_present_q ||
        (xTaskCreate(present_task, "kart_flip", 4096, NULL, uxTaskPriorityGet(NULL), NULL) != pdPASS) )
    {
        KLOG_E(TAG, "no present task");
        s_opt &= ~OPT_PRESENT;
        s_present_q = NULL;
        s_present_bad = true;
        return false;
    }
    if ( esp_ptr_internal(s_fbs[1]) )
    {
        KLOG_I(TAG, "present task up; the second frame in %s RAM", "internal");
    }
    else
    {
        KLOG_I(TAG, "present task up; the second frame in %s RAM", "PSRAM");
    }
    return true;
}

/** @brief The frame is painted: flip it here, or hand it to the present task and take the other one. */
static void flip(KartAo * const me)
{
    const bool want = (s_opt & OPT_PRESENT) && present_ready(me);
    if ( s_presenting && !want )
    {
        /* Back to flipping here: wait until the task is done with the last frame. */
        (void)xSemaphoreTake(s_present_free, portMAX_DELAY);
        (void)xSemaphoreGive(s_present_free);
        s_presenting = false;
    }
    if ( !want )
    {
        present(me->fb, me->st);
        me->up_us += me->st[PF_UP];
        if ( s_fbs[0] )
        {
            me->fb = s_fbs[0];
        }   /* back on the first frame (internal RAM) for good */
        return;
    }
    s_presenting = true;
    const int64_t p0 = now_us();
    const uint16_t *done = me->fb;
    (void)xQueueSend(s_present_q, &done, portMAX_DELAY);
    if ( me->fb == s_fbs[0] )
    {
        me->fb = s_fbs[1];
    }
    else
    {
        me->fb = s_fbs[0];
    }
    const int64_t w0 = now_us();
    /* The frame about to be painted must be the task's no longer. */
    (void)xSemaphoreTake(s_present_free, portMAX_DELAY);
    const int64_t w1 = now_us();
    me->st[PF_POST] = (uint32_t)(w0 - p0);
    me->st[PF_WAIT] = (uint32_t)(w1 - w0);
    me->st[PF_UP] = s_present_st[PF_UP];   /* the task's last doubling (on the other core) */
    me->up_us += me->st[PF_UP];
}

/** @brief BOT held past HOME_HOLD_MS: home to kodeOS. Checked every frame. */
static void home_check(KartAo * const me, uint32_t now)
{
    if ( me->bot_down_ms && (now - me->bot_down_ms >= HOME_HOLD_MS) )
    {
        KLOG_I(TAG, "going home");
        (void)kode_sys_exit_to_os();
    }
}

/* ---- the screens ------------------------------------------------------------ */

/** @brief A new race: the player's (the menu's engine), or the demo behind the title, all rivals. */
/** @brief Build circuit @p which if it is not the one built. ~0.7 s on the Dot. */
static void load_circuit(KartAo * const me, int which)
{
    const tk_def_t *def = TK_ALL[which % TK_CIRCUITS];
    if ( me->track.def == def )
    {
        return;
    }
    const int64_t b0 = esp_timer_get_time();
    track_build(&me->track, def);
    hud_minimap_build(&me->track);
    rd_theme(def->theme);
    KLOG_I(TAG, "%s: lap %d texels, built in %u ms", def->name, me->track.length,
           (unsigned)((esp_timer_get_time() - b0) / 1000));
}

/** @brief kart_net.c builds a race's circuit through here. */
static void kn_load(int circuit)
{
    load_circuit(&l_ao, circuit);
}

static void start_race_seeded(KartAo * const me, bool demo, uint32_t seed)
{
    me->bench_state = BENCH_IDLE;   /* any new race ends a benchmark that was not done */
    load_circuit(me, me->game.circuit);
    if ( demo )
    {
        race_init(&me->race, &me->track, RACE_100CC, seed);
    }
    else
    {
        race_init(&me->race, &me->track, ((race_cc_t)me->game.cc), seed);
    }
    me->race.r[0].cpu = demo;
    if ( !demo && (GM_TIME_TRIAL == me->game.mode) )
    {
        race_time_trial(&me->race);
        if ( me->ghost_rec )
        {
            ghost_start(me->ghost_rec, me->game.circuit, me->game.cc);
        }
        if ( me->ghost_best && ghost_load(me->ghost_best, me->game.circuit) )
        {
            KLOG_I(TAG, "the ghost of %u cs at %ucc", (unsigned)me->ghost_best->time_cs, 50u * (me->ghost_best->cc + 1u));
        }
    }
    me->follow = 0;
    me->cam_angle = me->race.r[0].k.angle;
    me->done_at = 0;
    me->news = 0;
    me->acc = 0.0f;
    me->use_item = false;
    if ( demo )
    {
        KLOG_I(TAG, "the demo race");
    }
    else
    {
        KLOG_I(TAG, "a race: %s, %ucc", game_mode_name((gm_mode_t)me->game.mode),
               50u * (me->game.cc + 1u));
    }
}

static void start_race(KartAo * const me, bool demo)
{
    start_race_seeded(me, demo, esp_random());
}

static void act_on(KartAo * const me, gm_action_t a)
{
    switch ( a )
    {
    case GM_START: start_race(me, false); break;
    case GM_QUIT_RACE: start_race(me, true); break;
    default: break;
    }
    sound_menu(a, me->game.screen);
}

/** @brief A press: the lobby's while multiplayer is on, the game's otherwise. */
static void press(KartAo * const me, gm_button_t b)
{
    if ( !kn_on() )
    {
        gm_action_t a = game_press(&me->game, b);
        if ( (GM_LOBBY_OPEN == a) || (GM_LOBBY_JOIN == a) )
        {
            if ( 4 > me->game.hub )
            {
                a = kn_open_as(GM_LOBBY_OPEN == a, (me->game.hub));
            }
            else
            {
                a = kn_open_as(GM_LOBBY_OPEN == a, (me->game.cup));
            }
            if ( !kn_on() )
            {
                me->game.screen = GM_HUB;
            }
            a = GM_TICK;
        }
        act_on(me, a);
        return;
    }
    const gm_action_t a = kn_press(b);
    if ( !kn_on() )
    {
        me->game.screen = GM_HUB;
    }   /* multiplayer is over: the hub, the demo behind it */
    act_on(me, a);
}

/** @brief Multiplayer: the link's news, and the screen the lobby is on. The demo runs behind the lobby. */
static void multiplayer(KartAo * const me)
{
    const gm_action_t c = kn_console();
    if ( GM_NONE != c )
    {
        if ( kn_on() )
        {
            me->game.mode = GM_MULTI;
        }
        else
        {
            me->game.screen = GM_HUB;
        }
        act_on(me, c);
    }
    if ( !kn_on() )
    {
        return;
    }
    kn_service();
    const uint8_t was = me->game.screen;
    me->game.screen = (uint8_t)kn_screen();
    if ( !kn_racing() )
    {
        if ( me->mp_racing || (GM_LOBBY != was && GM_LOBBY == me->game.screen) )
        {
            start_race(me, true);
        }
        me->mp_racing = false;
    }
}

/** @brief The end of a race: results after a moment; the demo starts over. */
static void race_flow(KartAo * const me, uint32_t now)
{
    race_t * const r = &me->race;
    if ( kn_racing() )
    {
        return;
    }   /* with friends, kart_net.c follows the race's end */
    if ( (GM_HUB == me->game.screen) || (GM_MENU == me->game.screen) || (GM_CUP == me->game.screen) ||
        (GM_LOBBY == me->game.screen) )
    {
        /* The demo: the camera rides with whoever leads. */
        for ( int i = 0; i < r->n; i++ )
        {
            if ( 1 == r->r[i].place )
            {
                me->follow = (uint8_t)i;
            }
        }
        if ( (1 <= r->finishers) && !me->done_at )
        {
            me->done_at = now;
        }
        if ( me->done_at && (now - me->done_at > 4000u) )
        {
            start_race(me, true);
        }
        return;
    }
    if ( r->r[0].finished && !me->done_at && (BENCH_IDLE == me->bench_state) )
    {
        me->done_at = now;
        const racer_t *x = &r->r[0];
        if ( me->ghost_rec && (1 == r->n) )
        {
            me->ghost_rec->time_cs = (uint32_t)(x->finish_time * 100.0f);
        }
        me->news = records_add(&me->records, me->game.circuit, game_record_mode(&me->game), me->game.cc, x->finish_time, x->best_lap,
                               x->place, r->n);
        if ( me->news )
        {
            KLOG_I(TAG, "finished %d of %d in %u cs%s", x->place, r->n, (unsigned)(x->finish_time * 100.0f), ", a record");
        }
        else
        {
            KLOG_I(TAG, "finished %d of %d in %u cs%s", x->place, r->n, (unsigned)(x->finish_time * 100.0f), "");
        }
        if ( !records_save(&me->records) )
        {
            KLOG_W(TAG, "the records were not saved");
        }
        /* A time trial that beat the circuit's record (at any engine) leaves its ghost. */
        if ( me->ghost_rec && me->ghost_best && (1 == r->n) && (me->news & REC_NEW_RACE) )
        {
            memcpy(me->ghost_best, me->ghost_rec, GHOST_BYTES(me->ghost_rec));
            if ( !ghost_save(me->ghost_best) )
            {
                KLOG_W(TAG, "the ghost was not saved");
            }
        }
    }
    if ( (GM_RACE == me->game.screen) && me->done_at && (now - me->done_at > 2500u) )
    {
        uint8_t places[RACE_KARTS];
        for ( int i = 0; i < r->n; i++ )
        {
            places[i] = r->r[i].place;
        }
        game_race_over(&me->game, places, r->n);
    }
}

/** @brief What the console reads, refreshed every frame. */
static void snapshot(const KartAo * const me)
{
    const race_t * const r = &me->race;
    const racer_t * const x = &r->r[0];
    volatile kk_snapshot_t * const s = &g_kk_snapshot;
    s->screen = me->game.screen;
    s->mode = me->game.mode;
    s->cc = me->game.cc;
    s->place = x->place;
    s->racers = r->n;
    if ( 1 > x->lap )
    {
        s->lap = (uint8_t)(1);
    }
    else
    {
        if ( x->lap > r->laps )
        {
            s->lap = (uint8_t)(r->laps);
        }
        else
        {
            s->lap = (uint8_t)(x->lap);
        }
    }
    s->laps = r->laps;
    s->seeds = x->k.seeds;
    if ( 0.0f < x->roll )
    {
        s->item = IT_NONE;
    }
    else
    {
        s->item = x->item;
    }
    s->speed = (uint16_t)fabsf(x->k.speed);
    if ( 0.0f < r->clock )
    {
        if ( x->finished )
        {
            s->clock_cs = (uint32_t)(x->finish_time * 100.0f);
        }
        else
        {
            s->clock_cs = (uint32_t)(r->clock * 100.0f);
        }
    }
    else
    {
        s->clock_cs = 0;
    }
    s->races = me->records.races;
    s->wins = me->records.wins;
    s->podiums = me->records.podiums;
    const int c = me->game.circuit % REC_CIRCUITS, m = game_record_mode(&me->game), e = me->game.cc % REC_CCS;
    s->best_race_cs = me->records.best_race_cs[c][m][e];
    s->best_lap_cs = me->records.best_lap_cs[c][m][e];
    s->fps = me->fps;
}

/* ---- the frame -------------------------------------------------------------- */

/* ---- the profiler and the benchmark (bench.h) ------------------------------- */

static void bench_log(const char *what, const bench_result_t *r, float snd)
{
    KLOG_I(TAG, "%s: %u frames, %.1f fps avg, %.1f 1%% low, %.1f min; refreshes 1/2/3+ %u/%u/%u; sound task %.1f%%",
           what, (unsigned)r->frames, (double)r->avg_fps, (double)r->p1_fps, (double)r->min_fps,
           (unsigned)r->refreshes[0], (unsigned)r->refreshes[1], (unsigned)r->refreshes[2], (double)snd);
    char line[200];
    int n = 0;
    for ( int i = 0; PF_N > i && (int)sizeof line - 24 > n; i++ )
    {
        n += snprintf(line + n, sizeof line - (size_t)n, " %s %.2f/%.1f", PF_NAMES[i], (double)r->ms[i], (double)r->max_ms[i]);
    }
    KLOG_I(TAG, "%s ms mean/worst:%s", what, line);
}

/** @brief After a frame: its stages into the live window and, while one runs, the benchmark. */
static void profile(KartAo * const me, int64_t t0)
{
    uint32_t len;
    if ( me->frame_t0 )
    {
        len = (uint32_t)(t0 - me->frame_t0);
    }
    else
    {
        len = 0;
    }
    me->frame_t0 = t0;
    if ( !s_live || !s_bench || !s_scratch )
    {
        return;
    }
    if ( len )
    {
        bench_frame(s_live, me->st, len);
    }
    if ( (uint64_t)FPS_EVERY_MS * 1000u <= s_live->total_us )
    {
        const uint32_t snd = g_sound_busy_us;
        s_live_snd = (float)(snd - me->live_snd0) * 100.0f / (float)s_live->total_us;
        me->live_snd0 = snd;
        bench_result(s_live, &s_lres, s_scratch);
        if ( s_prof_log )
        {
            bench_log("live", &s_lres, s_live_snd);
        }
        bench_reset(s_live);
    }
    switch ( me->bench_state )
    {
    case BENCH_ARMED:
        /* From the GO: the countdown's fly-in is not the race. */
        if ( RACE_RUNNING == me->race.phase )
        {
            bench_reset(s_bench);
            me->bench_t0 = t0;
            me->bench_snd0 = g_sound_busy_us;
            me->bench_state = BENCH_RUN;
        }
        break;
    case BENCH_RUN:
        if ( len )
        {
            bench_frame(s_bench, me->st, len);
        }
        if ( t0 - me->bench_t0 >= (int64_t)BENCH_SECONDS * 1000000 )
        {
            bench_result(s_bench, &s_bres, s_scratch);
            s_bench_snd = (float)(g_sound_busy_us - me->bench_snd0) * 100.0f / (float)(t0 - me->bench_t0);
            char what[24];
            snprintf(what, sizeof what, "bench %u", (unsigned)me->bench_circuit);
            bench_log(what, &s_bres, s_bench_snd);
            /* Back to the hub and its demo: a benchmark's race is nobody's record. */
            me->game.screen = GM_HUB;
            start_race(me, true);
            me->bench_state = BENCH_DONE;
        }
        break;
    default: break;
    }
}

static void bench_start(KartAo * const me, uint8_t menu_circuit)
{
    const int at = (int)menu_circuit - 1;
    const int k = copa_circuit(at / COPA_CIRCUITS, at % COPA_CIRCUITS);
    if ( (0 > k) || (TK_CIRCUITS <= k) )
    {
        return;
    }
    me->game.circuit = (uint8_t)k;
    me->game.mode = GM_SINGLE;
    me->game.cc = RACE_150CC;
    me->game.screen = GM_RACE;
    start_race_seeded(me, false, BENCH_SEED);
    me->race.r[0].cpu = true;   /* the rivals' brain drives Kody: the same race every time */
    me->bench_circuit = menu_circuit;
    me->bench_state = BENCH_ARMED;
    KLOG_I(TAG, "bench: circuit %u (%s), %u s from the GO", (unsigned)menu_circuit, TK_ALL[k]->name,
           (unsigned)BENCH_SECONDS);
}

static void frame(KartAo * const me)
{
    const int64_t t0 = esp_timer_get_time();
    profile(me, t0);
    home_check(me, kode_sys_time_ms());
    if ( s_press )
    {
        const uint8_t b = (uint8_t)(s_press - 1u);
        s_press = 0;
        if ( (GM_B_BOT == b) && (GM_RACE == me->game.screen) )
        {
            me->use_item = true;
        }
        else
        {
            press(me, (gm_button_t)b);
        }
    }
    multiplayer(me);
    if ( s_autopilot && (GM_MULTI != me->game.mode) && (GM_RACE == me->game.screen) )
    {
        me->race.r[0].cpu = true;
    }
    const uint32_t t_ms = kode_sys_time_ms();
    step(me, t_ms);
    race_flow(me, t_ms);
    rd_camera_t cam;
    chase_camera(me, &cam, t_ms);
    const bool pano = (s_opt & OPT_SKY) && s_pano;
    if ( pano != s_pano_on )
    {
        if ( pano )
        {
            rd_sky_cache(s_pano);
        }
        else
        {
            rd_sky_cache(NULL);
        }
        s_pano_on = pano;
    }
    int64_t a = now_us(), b;
    me->st[PF_UPD] = (uint32_t)(a - t0);
    rd_sky(me->fb, &cam, t_ms);
    b = now_us(); me->st[PF_SKY] = (uint32_t)(b - a); a = b;
    rd_ground(me->fb, &me->track, &cam);
    b = now_us(); me->st[PF_GND] = (uint32_t)(b - a); a = b;
    draw_things(me, &cam, t_ms);
    b = now_us(); me->st[PF_SPR] = (uint32_t)(b - a); a = b;
    rd_weather(me->fb, &cam, t_ms);
    b = now_us(); me->st[PF_WX] = (uint32_t)(b - a); a = b;
    hud_minimap_us = 0;
    const bool playing = GM_RACE == me->game.screen || GM_PAUSE == me->game.screen || GM_RESULTS == me->game.screen ||
                         GM_CUP == me->game.screen;
    if ( kn_on() && (GM_RACE != me->game.screen) )
    {
        kn_draw(me->fb, &me->race, t_ms);
    }
    else switch ( me->game.screen )
    {
    case GM_HUB: screens_hub(me->fb, &me->game, t_ms); break;
    case GM_MENU: screens_menu(me->fb, &me->game, &me->records, t_ms); break;
    case GM_RACE: hud_draw(me->fb, &me->race, t_ms); break;
    case GM_PAUSE: hud_draw(me->fb, &me->race, t_ms); screens_pause(me->fb); break;
    case GM_RESULTS: screens_results(me->fb, &me->race, &me->game, me->news, t_ms); break;
    case GM_CUP: screens_cup(me->fb, &me->game, t_ms); break;
    default: break;
    }
    b = now_us(); me->st[PF_HUD] = (uint32_t)(b - a); a = b;
    me->st[PF_MAP] = hud_minimap_us;
    sound_frame(me->game.screen, &me->race, me->race_ev, me->kart_ev, me->item_ev);
    if ( GM_RACE == me->game.screen )
    {
        feel(me, t_ms);
    }
    /* BOT held: a bar fills toward home, so a hold is not a mystery. */
    if ( me->bot_down_ms && (t_ms - me->bot_down_ms > 250u) )
    {
        const int w = (int)((t_ms - me->bot_down_ms) * 100u / HOME_HOLD_MS);
        const int x0 = RD_W / 2 - 50, y0 = RD_H / 2 - 4;
        for ( int y = y0 - 1; y0 + 9 > y; y++ )
        {
            for ( int x = x0 - 1; x0 + 101 > x; x++ )
            {
                const bool in = y >= y0 && y0 + 8 > y && x >= x0 && x0 + 100 > x;
                if ( !in )
                {
                    me->fb[y * RD_W + x] = RGB565(PAL_INK);
                }
                else if ( (x - x0) < w )
                {
                    me->fb[y * RD_W + x] = RGB565(PAL_YELLOW);
                }
                else
                {
                    me->fb[y * RD_W + x] = RGB565(0x404048);
                }
            }
        }
        font_draw_centred(me->fb, RD_W, RD_H, RD_W / 2, y0 - 14, "HOME", 1, RGB565(PAL_WHITE), RGB565(PAL_INK));
    }
    if ( playing )
    {
        led(me, t_ms);
    }
    else if ( (0 != me->led_rgb) && (kode_sys_led_set_rgb(0, 0, 0) == KODE_OK) )
    {
        me->led_rgb = 0;
    }
    me->race_ev = me->kart_ev = me->item_ev = 0;
    snapshot(me);
    b = now_us(); me->st[PF_MISC] = (uint32_t)(b - a);
    me->busy_us += (uint32_t)(b - t0);
    me->st[PF_WAIT] = me->st[PF_UP] = me->st[PF_POST] = 0;
    s_dma_wanted = !kn_on() && (GM_RACE == me->game.screen || GM_PAUSE == me->game.screen);
    flip(me);
    const uint32_t now = kode_sys_time_ms();
    me->fps_n++;
    if ( now - me->fps_t0 >= FPS_EVERY_MS )
    {
        /* Every few seconds, not every one: a log line can cut a screenshot's record on the cable. */
        KLOG_I(TAG, "fps %u, paint %u us, double %u us a frame", (unsigned)(me->fps_n * 1000u / FPS_EVERY_MS),
               (unsigned)(me->busy_us / me->fps_n), (unsigned)(me->up_us / me->fps_n));
        me->up_us = 0;
        me->fps = (uint8_t)(me->fps_n * 1000u / FPS_EVERY_MS);
        me->fps_n = 0;
        me->busy_us = 0;
        me->fps_t0 = now;
    }
    const int64_t y0 = now_us();
    vTaskDelay(1);
    me->st[PF_YIELD] = (uint32_t)(now_us() - y0);
    QACTIVE_POST(&me->super, &FRAME_EVT, &me->super);
}

/* ---- the AO ----------------------------------------------------------------- */

void KartAo_ctor(void)
{
    KartAo * const me = &l_ao;
    QActive_ctor(&me->super, Q_STATE_CAST(&KartAo_initial));
    me->led_rgb = 0xFFFFFFFFu;
}

static volatile uint8_t s_circuit = 0xFF;   /* the console's choice, picked up on the next start */

void kart_ao_circuit(uint8_t circuit)
{
    s_circuit = circuit;
}

bool kart_ao_press(uint8_t b)
{
    if ( s_press || (GM_B_BOT < b) )
    {
        return false;
    }
    s_press = (uint8_t)(b + 1u);
    return true;
}

bool kart_ao_start(uint8_t mode, uint8_t cc)
{
    if ( s_start.busy )
    {
        return false;
    }
    s_start.mode = mode;
    s_start.cc = cc;
    s_start.busy = 1;
    if ( !QACTIVE_POST_X(AO_Kart, &START_EVT, 1U, (void *)0) )
    {
        s_start.busy = 0;
        return false;
    }
    return true;
}

bool kart_ao_bench(uint8_t menu_circuit)
{
    if ( (1 > menu_circuit) || (copa_count() * COPA_CIRCUITS < menu_circuit) )
    {
        return false;
    }
    s_bench_circuit = menu_circuit;
    return QACTIVE_POST_X(AO_Kart, &BENCH_EVT, 1U, (void *)0);
}

void kart_ao_prof(bool on)
{
    s_prof_log = on;
}
void kart_ao_autopilot(bool on)
{
    s_autopilot = on;
}

void kart_ao_bench_word(int which, char *buf, unsigned cap)
{
    static const char *const STATE[] = { "idle", "armed", "run", "done" };
    const bench_result_t *r = &s_bres;
    switch ( which )
    {
    case 0:
        snprintf(buf, cap, "%s,%u,%u,%.1f,%.1f,%.1f", STATE[l_ao.bench_state & 3u], (unsigned)l_ao.bench_circuit,
                 (unsigned)r->frames, (double)r->avg_fps, (double)r->p1_fps, (double)r->min_fps);
        break;
    case 1: case 2: case 3: {
        const int i = (which - 1) * 4;
        snprintf(buf, cap, "%.2f,%.2f,%.2f,%.2f", (double)r->ms[i], (double)r->ms[i + 1], (double)r->ms[i + 2],
                 (double)r->ms[i + 3]);
        break;
    }
    case 4: {
        float busy = 0.0f;
        for ( int i = 0; PF_N > i; i++ )
        {
            if ( (PF_MAP != i) && (PF_WAIT != i) && (PF_YIELD != i) )
            {
                busy += r->ms[i];
            }
        }
        if ( 0.0f < r->min_fps )
        {
            if ( esp_ptr_internal(l_ao.fb) )
            {
                snprintf(buf, cap, "%.1f,%.2f,%.1f,%u%c", (double)s_bench_snd, (double)busy, (1000.0 / (double)r->min_fps),
                         (unsigned)(heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL) / 1024u), ('i'));
            }
            else
            {
                snprintf(buf, cap, "%.1f,%.2f,%.1f,%u%c", (double)s_bench_snd, (double)busy, (1000.0 / (double)r->min_fps),
                         (unsigned)(heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL) / 1024u), ('p'));
            }
        }
        else
        {
            if ( esp_ptr_internal(l_ao.fb) )
            {
                snprintf(buf, cap, "%.1f,%.2f,%.1f,%u%c", (double)s_bench_snd, (double)busy, 0.0,
                         (unsigned)(heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL) / 1024u), ('i'));
            }
            else
            {
                snprintf(buf, cap, "%.1f,%.2f,%.1f,%u%c", (double)s_bench_snd, (double)busy, 0.0,
                         (unsigned)(heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL) / 1024u), ('p'));
            }
        }
        break;
    }
    case 6:
        snprintf(buf, cap, "%u,%u,%u", (unsigned)r->refreshes[0], (unsigned)r->refreshes[1],
                 (unsigned)r->refreshes[2]);
        break;
    default: {
        const bench_result_t *l = &s_lres;
        float busy = 0.0f;
        for ( int i = 0; PF_N > i; i++ )
        {
            if ( (PF_MAP != i) && (PF_WAIT != i) && (PF_YIELD != i) )
            {
                busy += l->ms[i];
            }
        }
        snprintf(buf, cap, "%.1f,%.2f,%.2f,%.2f,%.1f", (double)l->avg_fps, (double)busy, (double)l->ms[PF_WAIT],
                 (double)l->ms[PF_UP], (double)s_live_snd);
        break;
    }
    }
}

void KartAo_start(void)
{
    QActive_setAttr(AO_Kart, TASK_NAME_ATTR, "kart_ao");
    QACTIVE_START(AO_Kart, KODE_PRIO_USER_GUI, l_queue, Q_DIM(l_queue), l_stack, sizeof(l_stack),
                  (void *)0);
}

static QState KartAo_initial(KartAo * const me, void const * const par)
{
    (void)par;
    hud_minimap_memory(heap_caps_malloc(64 * 64, MALLOC_CAP_SPIRAM));
    /* PSRAM, on purpose: in internal RAM the frame (103 KB) leaves the radio too little to bring
     * the C5 up for a race with friends (ESP-Hosted's SDIO buffers fail an assert, 2026-12-18). */
    me->fb = heap_caps_malloc((size_t)FB_W * FB_H * sizeof(uint16_t), MALLOC_CAP_SPIRAM);
    if ( !me->fb )
    {
        KLOG_E(TAG, "no frame buffer: nothing will show");
    }
    track_t * const t = &me->track;
    t->tex = heap_caps_malloc((size_t)TK_SIZE * TK_SIZE, MALLOC_CAP_SPIRAM);
    t->prog = heap_caps_malloc((size_t)TK_SIZE * TK_SIZE * sizeof(uint16_t), MALLOC_CAP_SPIRAM);
    t->off = heap_caps_malloc((size_t)TK_SIZE * TK_SIZE, MALLOC_CAP_SPIRAM);
    t->line = heap_caps_malloc(sizeof(tk_line_t) * TK_MAX_LINE, MALLOC_CAP_SPIRAM);
    if ( esp_ptr_internal(me->fb) )
    {
        KLOG_I(TAG, "the frame is in %s RAM; %u KB internal free, the largest block %u KB", "internal", (unsigned)(heap_caps_get_free_size(MALLOC_CAP_INTERNAL) / 1024u),
               (unsigned)(heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL) / 1024u));
    }
    else
    {
        KLOG_I(TAG, "the frame is in %s RAM; %u KB internal free, the largest block %u KB", "PSRAM", (unsigned)(heap_caps_get_free_size(MALLOC_CAP_INTERNAL) / 1024u),
               (unsigned)(heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL) / 1024u));
    }
    s_bench = heap_caps_calloc(1, sizeof(bench_t), MALLOC_CAP_SPIRAM);
    s_live = heap_caps_calloc(1, sizeof(bench_t), MALLOC_CAP_SPIRAM);
    s_scratch = heap_caps_calloc(BENCH_MAX, sizeof(uint32_t), MALLOC_CAP_SPIRAM);
    s_pano = heap_caps_malloc((size_t)RD_PANO_PX * RD_HORIZON * sizeof(uint16_t), MALLOC_CAP_SPIRAM);
    rd_init();
    hud_clock_us = hud_clock;
    me->ghost_rec = heap_caps_calloc(1, sizeof(ghost_t), MALLOC_CAP_SPIRAM);
    me->ghost_best = heap_caps_calloc(1, sizeof(ghost_t), MALLOC_CAP_SPIRAM);
    if ( !t->tex || !t->prog || !t->off || !t->line )
    {
        KLOG_E(TAG, "no PSRAM for the circuit");
        me->fb = NULL;
    }
    else
    {
        t->def = NULL;
        game_init(&me->game);
        records_load(&me->records);
        start_race(me, true);
        kn_init(&me->track, kn_load);
    }
    QActive_subscribe(&me->super, BUTTON_EVT_SIG);
    QActive_subscribe(&me->super, DISPLAY_STATE_SIG);
    QActive_subscribe(&me->super, TOUCH_EVT_SIG);
    /* The panel was announced from inside kode_init(), before this AO existed. */
    display_state_request();
    return Q_TRAN(&KartAo_waiting);
}

/** @brief Parent of every state: BOT tapped uses the item, held goes home. */
static QState KartAo_running(KartAo * const me, QEvt const * const e)
{
    switch ( e->sig )
    {
    case BUTTON_EVT_SIG: {
        ButtonEvt const * const be = (ButtonEvt const *)e;
        const uint32_t now = kode_sys_time_ms();
        if ( (uint8_t)KDRV_BTN_BOT == be->id )
        {
            /* BOT acts on its release, so a hold can mean home instead. */
            if ( be->pressed )
            {
                if ( now )
                {
                    me->bot_down_ms = now;
                }
                else
                {
                    me->bot_down_ms = 1;
                }
            }
            else
            {
                if ( me->bot_down_ms && (now - me->bot_down_ms < HOME_HOLD_MS) )
                {
                    if ( GM_RACE == me->game.screen )
                    {
                        me->use_item = true;
                    }
                    else
                    {
                        press(me, GM_B_BOT);
                    }
                }
                me->bot_down_ms = 0;
            }
            return Q_HANDLED();
        }
        static const gm_button_t MAP[KDRV_BTN_COUNT] = {
            [KDRV_BTN_UP] = GM_B_UP, [KDRV_BTN_DOWN] = GM_B_DOWN, [KDRV_BTN_LEFT] = GM_B_LEFT,
            [KDRV_BTN_RIGHT] = GM_B_RIGHT, [KDRV_BTN_TOP] = GM_B_TOP,
        };
        if ( be->pressed && (KDRV_BTN_COUNT > be->id) )
        {
            press(me, MAP[be->id]);
        }
        return Q_HANDLED();
    }
    case KART_START_SIG:
        s_start.busy = 0;   /* no glass yet: the order is dropped, the mailbox freed */
        return Q_HANDLED();
    default:
        return Q_SUPER(&QHsm_top);
    }
}

static QState KartAo_waiting(KartAo * const me, QEvt const * const e)
{
    switch ( e->sig )
    {
    case DISPLAY_STATE_SIG: {
        DisplayStateEvt const * const st = (DisplayStateEvt const *)e;
        if ( me->fb && st->up )
        {
            return Q_TRAN(&KartAo_racing);
        }
        return Q_HANDLED();
    }
    default:
        return Q_SUPER(&KartAo_running);
    }
}

static QState KartAo_racing(KartAo * const me, QEvt const * const e)
{
    switch ( e->sig )
    {
    case Q_ENTRY_SIG:
        me->fps_t0 = me->last_ms = kode_sys_time_ms();
        QACTIVE_POST(&me->super, &FRAME_EVT, &me->super);
        return Q_HANDLED();
    case KART_FRAME_SIG:
        frame(me);
        return Q_HANDLED();
    case KART_BENCH_SIG:
        if ( !kn_on() )
        {
            bench_start(me, s_bench_circuit);
        }
        return Q_HANDLED();
    case KART_START_SIG:
        if ( kn_on() )
        {   /* a race with friends is not the console's to replace */
            s_start.busy = 0;
            return Q_HANDLED();
        }
        if ( TK_CIRCUITS > s_circuit )
        {
            me->game.circuit = s_circuit;
        }
        s_circuit = 0xFF;
        me->game.mode = s_start.mode;
        me->game.cc = s_start.cc;
        s_start.busy = 0;
        me->game.screen = GM_RACE;
        start_race(me, false);
        return Q_HANDLED();
    case TOUCH_EVT_SIG: {
        TouchEvt const * const te = (TouchEvt const *)e;
        if ( te->pressed && !me->touching )
        {
            press(me, GM_B_TOUCH);
        }
        me->touching = te->pressed;
        return Q_HANDLED();
    }
    default:
        return Q_SUPER(&KartAo_running);
    }
}
