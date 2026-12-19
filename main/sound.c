/* SPDX-License-Identifier: GPL-3.0-or-later */
/**
 * @file sound.c
 * @brief sfx.h on the Dot: a task that feeds the SDK's audio stream.
 *
 * The C5 is reset once at boot (sound_amp_on()). The speaker's amplifier is
 * enabled by the C5's IO4, which the C5's firmware raises at its own boot, and
 * kodeOS leaves it low while it is not playing; the C5 keeps running across the
 * jump into the app. An app without AO_Radio gets that reset from the SDK
 * (kaos_park_c5()); this app has AO_Radio, for multiplayer, and AO_Radio only
 * resets the C5 when it brings the link up, which a race alone never does. So
 * the app pulses the C5's reset itself, as kaos_park_c5() does, before
 * kode_init(): no AO_Radio exists yet and nothing is on the C5's link.
 *
 * The SDK applies kodeOS's stored volume and mute when the audio comes up, so
 * the game never sets the volume. It only reads the same setting to stay
 * quiet: at 0 or muted it opens no stream at all.
 */
#include "sound.h"

#include <string.h>

#include "kode.h"
#include "kode_log.h"
#include "kdrv_radio.h"
#include "khal_nvs.h"
#include "khal_time.h"

#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#include "sfx.h"
#include "sfx_game.h"

#define TAG "kart.sound"

#define BLOCK         240u     /* 5 ms a write */
#define AHEAD_MS      40u      /* how far ahead of the speaker: what an effect may lag */
#define IDLE_CLOSE_MS 3000u    /* silence this long outside a race closes the stream */
#define STATS_EVERY_MS 10000u
#define TASK_PRIO     4        /* above the game's AO (3): short bursts, never long */
#define TASK_STACK    6144     /* kode.h's calls format their errors on this stack */
#define STREAM_FULL   "the stream is full"   /* kode_error() when a write ran out of room (kode.h) */

static sfx_t      s_sfx;
static sfx_game_t s_game;
static int16_t    s_buf[BLOCK];
volatile uint32_t g_sound_busy_us;
static uint32_t   s_t_c5;      /* when the C5 was let go */
static kode_status_t s_amp_rc = KODE_OK;
static bool       s_silent;    /* kodeOS's volume is 0 or muted: the game makes no sound at all */

static uint32_t now_ms(void)
{
    return (uint32_t)(esp_timer_get_time() / 1000);
}

void sound_amp_on(void)
{
    s_amp_rc = kdrv_radio_c5_hold(true);
    if ( KODE_OK == s_amp_rc )
    {
        khal_delay_ms(KDRV_RADIO_C5_PULSE_MS);
        s_amp_rc = kdrv_radio_c5_hold(false);
    }
    s_t_c5 = now_ms();
}

static void sound_task(void *arg)
{
    (void)arg;
    /* A sound before the C5 has booted would go into an amplifier still off. */
    const uint32_t since = now_ms() - s_t_c5;
    if ( KDRV_RADIO_C5_BOOT_MS > since )
    {
        vTaskDelay(pdMS_TO_TICKS(KDRV_RADIO_C5_BOOT_MS - since));
    }

    bool open = false;
    uint64_t t0_us = 0;          /* when the stream started playing */
    uint64_t written = 0;        /* frames handed to it since */
    uint32_t quiet_since = 0, stats_at = now_ms();
    uint32_t blocks = 0, render_us = 0, worst_us = 0, underruns = 0, opens = 0;

    for ( ;; )
    {
        if ( s_silent )
        {
            vTaskDelay(pdMS_TO_TICKS(100));
            continue;
        }
        const bool busy = sfx_busy(&s_sfx);
        if ( !open )
        {
            if ( !busy )
            {
                vTaskDelay(pdMS_TO_TICKS(10));
                continue;
            }
            if ( !kode_audio_stream_open(1u) )
            {
                KLOG_W(TAG, "the stream would not open (%s); trying again", kode_error());
                vTaskDelay(pdMS_TO_TICKS(500));
                continue;
            }
            open = true;
            opens++;
            t0_us = (uint64_t)esp_timer_get_time();
            written = 0;
            quiet_since = 0;
            KLOG_I(TAG, "the stream is open");
        }

        /* Keep AHEAD_MS of sound queued, no more: what the game posts now is heard that soon. */
        const uint64_t played = ((uint64_t)esp_timer_get_time() - t0_us) * SFX_RATE_HZ / 1000000u;
        if ( played > written )
        {
            /* The task fell behind (the speaker covered it with silence): start counting again from here. */
            if ( written )
            {
                underruns++;
            }
            t0_us = (uint64_t)esp_timer_get_time() - written * 1000000u / SFX_RATE_HZ;
        }
        uint64_t ahead;
        if ( written > played )
        {
            ahead = written - played;
        }
        else
        {
            ahead = 0;
        }
        while ( (uint64_t)AHEAD_MS * SFX_RATE_HZ / 1000u > ahead )
        {
            const int64_t r0 = esp_timer_get_time();
            sfx_render(&s_sfx, s_buf, BLOCK);
            const uint32_t dt = (uint32_t)(esp_timer_get_time() - r0);
            render_us += dt;
            g_sound_busy_us += dt;
            if ( dt > worst_us )
            {
                worst_us = dt;
            }
            blocks++;
            uint32_t taken = 0;
            const bool all_in = kode_audio_stream_write(s_buf, BLOCK, 50, &taken);
            written += taken;
            ahead += taken;
            if ( !all_in )
            {
                if ( strncmp(kode_error(), STREAM_FULL, sizeof STREAM_FULL - 1u) == 0 )
                {
                    /* The ring was full: the speaker is further behind than the clock said. Count from it. */
                    t0_us = (uint64_t)esp_timer_get_time() + 200000u - written * 1000000u / SFX_RATE_HZ;
                    break;
                }
                KLOG_W(TAG, "the stream refused a write (%s); it closes", kode_error());
                open = false;
                break;
            }
        }

        const uint32_t now = now_ms();
        if ( now - stats_at >= STATS_EVERY_MS )
        {
            if ( blocks )
            {
                KLOG_I(TAG, "%u blocks, render %u us a block (worst %u), %u underruns, %u opens, %u dropped",
                       (unsigned)blocks, (unsigned)(render_us / blocks), (unsigned)worst_us, (unsigned)underruns,
                       (unsigned)opens, (unsigned)s_sfx.dropped);
            }
            blocks = render_us = worst_us = 0;
            stats_at = now;
        }

        if ( open && !sfx_busy(&s_sfx) )
        {
            if ( !quiet_since )
            {
                if ( now )
                {
                    quiet_since = now;
                }
                else
                {
                    quiet_since = 1;
                }
            }
            if ( now - quiet_since >= IDLE_CLOSE_MS )
            {
                (void)kode_audio_stream_close();   /* plays out what it holds: silence */
                open = false;
                KLOG_I(TAG, "the stream is closed (quiet)");
                continue;
            }
        }
        else
        {
            quiet_since = 0;
        }
        if ( open )
        {
            vTaskDelay(pdMS_TO_TICKS(5));
        }
    }
}

/*
 * kodeOS's own volume and mute, as its settings menu stored them ("kset": "vol" 0..100, "mute").
 * AO_Audio applies them itself; the game only reads them so that at 0 or muted it makes no sound at all.
 */
static void follow_system_volume(void)
{
    uint8_t vol = 100U;
    uint8_t mute = 0U;
    const bool has_vol = (KODE_OK == khal_nvs_get_u8("kset", "vol", &vol));
    const bool has_mute = (KODE_OK == khal_nvs_get_u8("kset", "mute", &mute));

    s_silent = (0U == vol) || (0U != mute);
    if ( !has_vol && !has_mute )
    {
        KLOG_I(TAG, "kodeOS has stored no volume: the game plays at the SDK's default");
    }
    else if ( s_silent )
    {
        KLOG_I(TAG, "kodeOS's volume is %u, mute %u: the game is silent", (unsigned)vol, (unsigned)mute);
    }
    else
    {
        KLOG_I(TAG, "kodeOS's volume is %u: the game plays at it", (unsigned)vol);
    }
}

void sound_start(void)
{
    follow_system_volume();
    /* Said here: before kode_init() there is no log yet. */
    if ( KODE_OK == s_amp_rc )
    {
        KLOG_I(TAG, "the C5 was reset, so its boot raises the speaker's amplifier (IO4)");
    }
    else
    {
        KLOG_W(TAG, "the C5 would not reset (%d): the speaker may stay silent", (int)s_amp_rc);
    }
    sfx_init(&s_sfx, (uint32_t)esp_timer_get_time() | 1u);
    sfx_game_init(&s_game);
    if ( xTaskCreate(sound_task, "kart_sound", TASK_STACK, NULL, TASK_PRIO, NULL) != pdPASS )
    {
        KLOG_E(TAG, "no task for the sound: the race is silent");
    }
}

void sound_frame(int screen, const race_t *r, uint32_t race_ev, uint32_t kart_ev, uint32_t item_ev)
{
    sfx_game_frame(&s_game, &s_sfx, screen, r, race_ev, kart_ev, item_ev);
}

void sound_menu(int action, int screen_after)
{
    sfx_game_menu(&s_game, &s_sfx, action, screen_after);
}
