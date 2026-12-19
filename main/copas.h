/* SPDX-License-Identifier: GPL-3.0-or-later */
/**
 * @file copas.h
 * @brief The cups: four of six circuits each, easiest first.
 *
 * Pure C, no other header: a cup is a name and six indices into TK_ALL
 * (track.h). The cup order is not TK_ALL's order: TK_ALL's indices are what
 * the records and the ghosts are filed under, so they never move, while a
 * circuit can change cups. The menu, the Grand Prix and multiplayer's lobby
 * read the cups through these accessors only.
 */
#ifndef COPAS_H_
#define COPAS_H_
#pragma once

#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

#define COPA_CIRCUITS 6   /**< circuits in a cup: a Grand Prix's races */

/**
 * @brief How many cups there are.
 * @return The result.
 */
int copa_count(void);

/**
 * @brief How many races cup @p c has: COPA_CIRCUITS, or 0 out of range.
 * @param c The c.
 * @return The result.
 */
int copa_len(int c);

/**
 * @brief Cup @p c's name ("ACORN CUP"), or NULL out of range.
 * @param c The c.
 * @return The result.
 */
const char *copa_name(int c);

/**
 * @brief The TK_ALL index of cup @p c's race @p i (0 .. COPA_CIRCUITS - 1), or -1 out of range.
 * @param c The c.
 * @param i The i.
 * @return The result.
 */
int copa_circuit(int c, int i);

/**
 * @brief Which cup TK_ALL[@p circuit] is in, and its race there. @return false for a circuit in none.
 * @param circuit The circuit.
 * @param c The c.
 * @param i The i.
 */
bool copa_of(int circuit, int *c, int *i);

#ifdef __cplusplus
}
#endif

#endif /* COPAS_H_ */
