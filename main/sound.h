/* SPDX-License-Identifier: GPL-3.0-or-later */
/**
 * @file sound.h
 * @brief The race's sound on the Dot: sfx.h's synth fed to the SDK's audio
 *        stream (kode_audio_stream_*) from a task of its own.
 *
 * The game never waits on audio: it posts effects and writes the engine's
 * state (sfx_game.h); the task renders a few tens of milliseconds ahead of the
 * speaker and does all the blocking. Outside a race the stream closes after a
 * moment of silence, and a click in the menus opens it again.
 */
#ifndef SOUND_H_
#define SOUND_H_
#pragma once

#include <stdint.h>

#include "race.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Once, first thing in app_main, before kode_init(): resets the C5 so its
 *        boot raises the speaker's amplifier (see sound.c).
 */
void sound_amp_on(void);

/** @brief Once, from app_main after kode_init(): the synth and its task. */
void sound_start(void);

/**
 * @brief Every frame: this frame's events and the engine (see sfx_game_frame()).
 * @param screen The screen.
 * @param r The r.
 * @param race_ev The race ev.
 * @param kart_ev The kart ev.
 * @param item_ev The item ev.
 */
void sound_frame(int screen, const race_t *r, uint32_t race_ev, uint32_t kart_ev, uint32_t item_ev);

/** @brief The sound task's synth time since boot, us (the profiler reads its rate). */
extern volatile uint32_t g_sound_busy_us;

/**
 * @brief A press in the menus (see sfx_game_menu()).
 * @param action The action.
 * @param screen_after The screen after.
 */
void sound_menu(int action, int screen_after);

#ifdef __cplusplus
}
#endif

#endif /* SOUND_H_ */
