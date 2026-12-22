/* SPDX-License-Identifier: GPL-3.0-or-later */
/**
 * @file mp_cups.h
 * @brief The cups and circuits multiplayer offers, read through one door.
 *
 * The lobby and the network only ever say (cup index, circuit index); this
 * file turns those into circuits, reading copas.h's table.
 */
#ifndef MP_CUPS_H_
#define MP_CUPS_H_
#pragma once

#include "track.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief How many cups the host can pick.
 * @return The result.
 */
int mp_cup_count(void);
/**
 * @brief How many races cup @p cup has.
 * @param cup The cup.
 * @return The result.
 */
int mp_cup_len(int cup);
/**
 * @brief The @p i th circuit of cup @p cup, as an index into TK_ALL.
 * @param cup The cup.
 * @param i The i.
 * @return The result.
 */
int mp_cup_circuit(int cup, int i);
/**
 * @brief The cup's name, in capitals for the HUD's font.
 * @param cup The cup.
 * @return The result.
 */
const char *mp_cup_name(int cup);

/**
 * @brief How many circuits a single race can be on (every one).
 * @return The result.
 */
int mp_circuit_count(void);
/**
 * @brief Circuit @p i (an index into TK_ALL), wrapped into range.
 * @param i The i.
 * @return The result.
 */
const tk_def_t *mp_circuit(int i);

#ifdef __cplusplus
}
#endif

#endif /* MP_CUPS_H_ */
