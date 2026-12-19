/* SPDX-License-Identifier: GPL-3.0-or-later */
/**
 * @file console.c
 * @brief The race on the cable: the SDK's variables and functions.
 *
 *     kode send 'variable name="summary"'   screen,place/racers,lap/laps,speed
 *     kode send "variable_list"             every row below, with its words
 *     kode send 'function name="race" arg=150cc'     start a single race now (an enum: no quotes)
 *     kode send 'function name="circuit" arg=8'      ...on Kody Snow: 1..24, the menu's order
 *
 * Getters run on AO_Console's task and must not block: they read the AO's
 * snapshot. Runners post a static event to the AO and answer at once.
 */
#include "console.h"

#include <stdio.h>

#include "kode.h"
#include "kode_sys.h"

#include "copas.h"
#include "game.h"
#include "kart_ao.h"
#include "items.h"
#include "track.h"

#define TAG "console"

volatile kk_snapshot_t g_kk_snapshot;

static kode_status_t num(char *b, size_t cap, unsigned v)
{
    snprintf(b, cap, "%u", v);
    return KODE_OK;
}
static kode_status_t time_cs(char *b, size_t cap, uint32_t cs)
{
    if ( !cs )
    {
        snprintf(b, cap, "none");
    }
    else
    {
        snprintf(b, cap, "%u:%02u.%02u", (unsigned)(cs / 6000u), (unsigned)(cs / 100u % 60u), (unsigned)(cs % 100u));
    }
    return KODE_OK;
}

static const char *const SCREENS[] = { "hub", "cup", "race", "pause", "results", "standings", "lobby" };
static const char *const ITEMS[IT_COUNT] = { "none", "turbo", "peel", "acorn", "golden" };

static kode_status_t get_screen(char *b, size_t c)
{
    snprintf(b, c, "%s", SCREENS[g_kk_snapshot.screen % 7]);
    return KODE_OK;
}
static kode_status_t get_place(char *b, size_t c)
{
    return num(b, c, g_kk_snapshot.place);
}
static kode_status_t get_lap(char *b, size_t c)
{
    return num(b, c, g_kk_snapshot.lap);
}
static kode_status_t get_speed(char *b, size_t c)
{
    return num(b, c, g_kk_snapshot.speed);
}
static kode_status_t get_seeds(char *b, size_t c)
{
    return num(b, c, g_kk_snapshot.seeds);
}
static kode_status_t get_item(char *b, size_t c)
{
    snprintf(b, c, "%s", ITEMS[g_kk_snapshot.item % IT_COUNT]);
    return KODE_OK;
}
static kode_status_t get_clock(char *b, size_t c)
{
    return time_cs(b, c, g_kk_snapshot.clock_cs);
}
static kode_status_t get_races(char *b, size_t c)
{
    return num(b, c, g_kk_snapshot.races);
}
static kode_status_t get_wins(char *b, size_t c)
{
    return num(b, c, g_kk_snapshot.wins);
}
static kode_status_t get_podiums(char *b, size_t c)
{
    return num(b, c, g_kk_snapshot.podiums);
}
static kode_status_t get_best_race(char *b, size_t c)
{
    return time_cs(b, c, g_kk_snapshot.best_race_cs);
}
static kode_status_t get_best_lap(char *b, size_t c)
{
    return time_cs(b, c, g_kk_snapshot.best_lap_cs);
}
static kode_status_t get_fps(char *b, size_t c)
{
    return num(b, c, g_kk_snapshot.fps);
}

/* The profiler (bench.h, kart_ao_bench_word()). */
static kode_status_t get_bench(char *b, size_t c)
{
    kart_ao_bench_word(0, b, (unsigned)c);
    return KODE_OK;
}
static kode_status_t get_bms1(char *b, size_t c)
{
    kart_ao_bench_word(1, b, (unsigned)c);
    return KODE_OK;
}
static kode_status_t get_bms2(char *b, size_t c)
{
    kart_ao_bench_word(2, b, (unsigned)c);
    return KODE_OK;
}
static kode_status_t get_bms3(char *b, size_t c)
{
    kart_ao_bench_word(3, b, (unsigned)c);
    return KODE_OK;
}
static kode_status_t get_bms4(char *b, size_t c)
{
    kart_ao_bench_word(4, b, (unsigned)c);
    return KODE_OK;
}
static kode_status_t get_prof(char *b, size_t c)
{
    kart_ao_bench_word(5, b, (unsigned)c);
    return KODE_OK;
}
static kode_status_t get_bvs(char *b, size_t c)
{
    kart_ao_bench_word(6, b, (unsigned)c);
    return KODE_OK;
}

/** @brief Everything in one word: screen,place/racers,lap/laps,speed. */
static kode_status_t get_summary(char *b, size_t c)
{
    snprintf(b, c, "%s,%u/%u,%u/%u,%u", SCREENS[g_kk_snapshot.screen % 7], g_kk_snapshot.place,
             g_kk_snapshot.racers, g_kk_snapshot.lap, g_kk_snapshot.laps, g_kk_snapshot.speed);
    return KODE_OK;
}

static const kode_variable_t VARIABLES[] = {
    {
        .name = "summary", .get = get_summary, .desc = "screen,place/racers,lap/laps,speed"
    }
    ,
    {
        .name = "screen", .get = get_screen, .desc = "hub cup race pause results standings lobby"
    }
    ,
    {
        .name = "place", .get = get_place, .desc = "1-6 in the race"
    }
    ,
    {
        .name = "lap", .get = get_lap, .desc = "the lap Kody is on"
    }
    ,
    {
        .name = "speed", .get = get_speed, .desc = "texels a second"
    }
    ,
    {
        .name = "seeds", .get = get_seeds, .desc = "0-10, +2% top speed each"
    }
    ,
    {
        .name = "item", .get = get_item, .desc = "none turbo peel acorn golden"
    }
    ,
    {
        .name = "clock", .get = get_clock, .desc = "the race clock"
    }
    ,
    {
        .name = "races", .get = get_races, .desc = "races finished, ever"
    }
    ,
    {
        .name = "wins", .get = get_wins, .desc = "Grand Prix wins"
    }
    ,
    {
        .name = "podiums", .get = get_podiums, .desc = "Grand Prix top three"
    }
    ,
    {
        .name = "best_race", .get = get_best_race, .desc = "record, the menu's mode and engine"
    }
    ,
    {
        .name = "best_lap", .get = get_best_lap, .desc = "best lap, the menu's mode and engine"
    }
    ,
    {
        .name = "fps", .get = get_fps, .desc = "frames a second on the glass"
    }
    ,
    {
        .name = "bench", .get = get_bench, .desc = "state,circuit,frames,avg,1%low,min fps"
    }
    ,
    {
        .name = "bms1", .get = get_bms1, .desc = "bench ms/frame: update,sky,floor,sprites"
    }
    ,
    {
        .name = "bms2", .get = get_bms2, .desc = "bench ms/frame: weather,hud,minimap,misc"
    }
    ,
    {
        .name = "bms3", .get = get_bms3, .desc = "bench ms/frame: flipwait,upscale,post,yield"
    }
    ,
    {
        .name = "bms4", .get = get_bms4, .desc = "bench: sound %,busy ms,worst ms,int.block KB"
    }
    ,
    {
        .name = "bvs", .get = get_bvs, .desc = "bench frames of 1,2,3+ panel refreshes"
    }
    ,
    {
        .name = "prof", .get = get_prof, .desc = "last 5 s: fps,busy ms,flipwait,upscale,snd%"
    }
    ,
};

static const char *const ENGINES[] = { "50cc", "100cc", "150cc" };

static kode_status_t start(const kode_value_t *a, bool trial)
{
    unsigned cc = 1;
    if ( a )
    {
        if ( 3 > a->e )
        {
            cc = a->e;
        }
        else
        {
            cc = 1;
        }
    }
    if ( trial )
    {
        if ( kart_ao_start((uint8_t)(GM_TIME_TRIAL), (uint8_t)cc) )
        {
            return KODE_OK;
        }
        else
        {
            return KODE_NO_RESOURCES;
        }
    }
    else
    {
        if ( kart_ao_start((uint8_t)(GM_SINGLE), (uint8_t)cc) )
        {
            return KODE_OK;
        }
        else
        {
            return KODE_NO_RESOURCES;
        }
    }
}
static kode_status_t run_race(const kode_value_t *a)
{
    return start(a, false);
}
static kode_status_t run_trial(const kode_value_t *a)
{
    return start(a, true);
}

/* A number, not a word per circuit: an enum lists at most KODE_VALUE_ENUMS_MAX words.
 * 1..24 counts the cups in order, six each: the menu's order. */
static kode_status_t run_circuit(const kode_value_t *a)
{
    if ( !a || (1 > a->i) || (copa_count() * COPA_CIRCUITS < a->i) )
    {
        return KODE_DENIED;
    }
    const int at = (int)a->i - 1, k = copa_circuit(at / COPA_CIRCUITS, at % COPA_CIRCUITS);
    if ( (0 > k) || (TK_CIRCUITS <= k) )
    {
        return KODE_DENIED;
    }
    kart_ao_circuit((uint8_t)k);
    return KODE_OK;
}

/* A button, as if pressed: the hub, a cup's screen, the lobby and the race can be driven from the cable. */
static const char *const BUTTONS[] = { "up", "down", "left", "right", "top", "bot" };
static kode_status_t run_press(const kode_value_t *a)
{
    if ( !a || (6 <= a->e) )
    {
        return KODE_DENIED;
    }
    if ( kart_ao_press((uint8_t)a->e) )
    {
        return KODE_OK;
    }
    else
    {
        return KODE_NO_RESOURCES;
    }
}

/* The benchmark: circuit 1..24 at 150cc, a fixed seed, Kody on the rivals' brain, 30 s from the GO. */
static kode_status_t run_bench(const kode_value_t *a)
{
    if ( !a || (1 > a->i) || (copa_count() * COPA_CIRCUITS < a->i) )
    {
        return KODE_DENIED;
    }
    if ( kart_ao_bench((uint8_t)a->i) )
    {
        return KODE_OK;
    }
    else
    {
        return KODE_NO_RESOURCES;
    }
}

static kode_status_t run_opt(const kode_value_t *a)
{
    if ( !a || (0 > a->i) || (255 < a->i) )
    {
        return KODE_DENIED;
    }
    kart_ao_opt((uint32_t)a->i);
    return KODE_OK;
}

static const char *const ONOFF[] = { "off", "on" };
static kode_status_t run_autopilot(const kode_value_t *a)
{
    if ( !a || (1 < a->e) )
    {
        return KODE_DENIED;
    }
    kart_ao_autopilot(1 == a->e);
    return KODE_OK;
}
static kode_status_t run_prof(const kode_value_t *a)
{
    if ( !a || (2 <= a->e) )
    {
        return KODE_DENIED;
    }
    kart_ao_prof(1 == a->e);
    return KODE_OK;
}

static const kode_function_t FUNCTIONS[] = {
    { .name = "press", .run = run_press, .arg = KODE_TYPE_ENUM, .enums = BUTTONS, .n_enums = 6,
      .desc = "A button: arg=up down left right top bot" },
    { .name = "circuit", .run = run_circuit, .arg = KODE_TYPE_INT, .min = 1, .max = TK_CIRCUITS,
      .desc = "The next race's circuit: arg=1..24, cup by cup" },
    { .name = "race", .run = run_race, .arg = KODE_TYPE_ENUM, .enums = ENGINES, .n_enums = 3,
      .desc = "A single race now: arg=100cc (no quotes)" },
    { .name = "trial", .run = run_trial, .arg = KODE_TYPE_ENUM, .enums = ENGINES, .n_enums = 3,
      .desc = "A time trial now: arg=150cc (no quotes)" },
    { .name = "run_bench", .run = run_bench, .arg = KODE_TYPE_INT, .min = 1, .max = TK_CIRCUITS,
      .desc = "Benchmark: arg=1..24, 30 s at 150cc, read bench" },
    { .name = "prof_log", .run = run_prof, .arg = KODE_TYPE_ENUM, .enums = ONOFF, .n_enums = 2,
      .desc = "Log the frame's stages every 5 s: arg=on off" },
    { .name = "autopilot", .run = run_autopilot, .arg = KODE_TYPE_ENUM, .enums = ONOFF, .n_enums = 2,
      .desc = "on: the rivals' brain drives Kody" },
    { .name = "opt", .run = run_opt, .arg = KODE_TYPE_INT, .min = 0, .max = 255,
      .desc = "Frame optimizations: arg=bits, 28 all, 0 none" },
};

void console_start(void)
{
    if ( KODE_VARIABLES_ADD(VARIABLES) != KODE_OK )
    {
        KLOG_E(TAG, "variables refused");
    }
    if ( KODE_FUNCTIONS_ADD(FUNCTIONS) != KODE_OK )
    {
        KLOG_E(TAG, "functions refused");
    }
}
