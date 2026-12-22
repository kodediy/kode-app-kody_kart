/* SPDX-License-Identifier: GPL-3.0-or-later */
/**
 * @file kart_ao.h
 * @brief The Active Object that owns the race and the glass.
 */
#ifndef KART_AO_H_
#define KART_AO_H_
#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "kode_sys.h"
#include "kaos.h"
#include "kqp.h"

#ifdef __cplusplus
extern "C" {
#endif

extern QActive * const AO_Kart;

/**
 * @brief KartAo ctor.
 */
void KartAo_ctor(void);
/**
 * @brief KartAo start.
 */
void KartAo_start(void);

/**
 * @brief From the console: start a race of @p mode (gm_mode_t) at @p cc now. Any task.
 * @param mode The mode.
 * @param cc The cc.
 * @return The result.
 */
bool kart_ao_start(uint8_t mode, uint8_t cc);

/**
 * @brief From the console: the menu's circuit (index into TK_ALL). Any task.
 * @param circuit The circuit.
 */
void kart_ao_circuit(uint8_t circuit);

/**
 * @brief The console presses button @p b (gm_button_t: up, down, left, right, top, bot) on the next
 *     frame.
 * @return false while the last one waits.
 * @param b The b.
 */
bool kart_ao_press(uint8_t b);

/**
 * @brief From the console: the benchmark on menu circuit @p menu_circuit (1..28): bench.h. Any task.
 * @param menu_circuit The menu circuit.
 * @return The result.
 */
bool kart_ao_bench(uint8_t menu_circuit);

/**
 * @brief From the console: the optimizations under trial, a bit each (kart_ao.c's OPT_*).
 * @param bits The bits.
 */
void kart_ao_opt(uint32_t bits);

/**
 * @brief From the console: the live profile's log line every few seconds, on or off.
 * @param on The on.
 */
void kart_ao_prof(bool on);

/**
 * @brief The console's autopilot: in a race on this Dot alone the rivals' brain drives Kody (a whole
 * race, its records and its ghost, from the cable). Off: from the next race, Kody is yours.
 * @param on The on.
 */
void kart_ao_autopilot(bool on);

/**
 * @brief The benchmark's and the profiler's numbers as console words (<= 32 chars, no spaces).
 * @p which: 0 "bench" state,circuit,frames,avg,p1low,min; 1..3 the stages' mean ms
 * (upd,sky,gnd,spr / wx,hud,map,misc / wait,up,post,yld); 4 sound%,busy ms,worst frame ms;
 * 5 the live profile: fps,busy ms,wait ms,up ms,sound %; 6 the benchmark's frames of 1,2,3+ refreshes.
 * @param which The which.
 * @param buf The buf.
 * @param cap The cap.
 */
void kart_ao_bench_word(int which, char *buf, unsigned cap);

#ifdef __cplusplus
}
#endif

#endif /* KART_AO_H_ */
