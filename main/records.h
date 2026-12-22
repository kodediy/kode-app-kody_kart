/* SPDX-License-Identifier: GPL-3.0-or-later */
/**
 * @file records.h
 * @brief The player's records: best race and best lap per mode and engine,
 *        races run, wins. The rules are pure; records_load/save are the SDK.
 *
 * The saved blob carries a version: it only grows at the end, under a new
 * RECORDS_VERSION (Kodegotchi's rule for pet_t).
 */
#ifndef RECORDS_H_
#define RECORDS_H_
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define RECORDS_VERSION 4
#define REC_CIRCUITS 48   /**< room for TK_CIRCUITS to grow to eight cups of six with no new version */
#define REC_MODES 2
#define REC_CCS   3

typedef struct {
    uint16_t version;
    uint16_t races, wins, podiums;
    uint32_t best_race_cs[REC_CIRCUITS][REC_MODES][REC_CCS];   /**< centiseconds; 0 = none yet */
    uint32_t best_lap_cs[REC_CIRCUITS][REC_MODES][REC_CCS];
} records_t;

/** @brief Version 3, 1.0 to 1.3.0: room for the first twenty-four circuits. */
#define REC_V3_CIRCUITS 24
typedef struct {
    uint16_t version;
    uint16_t races, wins, podiums;
    uint32_t best_race_cs[REC_V3_CIRCUITS][REC_MODES][REC_CCS];
    uint32_t best_lap_cs[REC_V3_CIRCUITS][REC_MODES][REC_CCS];
} records_v3_t;

/**
 * @brief Read a saved blob of any version into @p r: every circuit keeps its TK_ALL index, the later ones start empty.
 * @param r The r.
 * @param blob The blob, aligned as a records_t.
 * @param len Its bytes.
 * @return false, and @p r untouched, when it is none of them.
 */
bool records_read(records_t *r, const void *blob, size_t len);

/** @brief Version 2, saved before the cups: room for four circuits, the first three used. */
#define REC_V2_CIRCUITS 4
typedef struct {
    uint16_t version;
    uint16_t races, wins, podiums;
    uint32_t best_race_cs[REC_V2_CIRCUITS][REC_MODES][REC_CCS];
    uint32_t best_lap_cs[REC_V2_CIRCUITS][REC_MODES][REC_CCS];
} records_v2_t;

/**
 * @brief Carry a version 2 record over into @p r: every circuit keeps its TK_ALL index.
 * @param r The r.
 * @param v2 The v2.
 */
void records_from_v2(records_t *r, const records_v2_t *v2);

/** @brief Version 1, saved before there was a second circuit: its records are Kody Circuit's. */
typedef struct {
    uint16_t version;
    uint16_t races, wins, podiums;
    uint32_t best_race_cs[REC_MODES][REC_CCS];
    uint32_t best_lap_cs[REC_MODES][REC_CCS];
} records_v1_t;

/**
 * @brief Carry a version 1 record over into @p r.
 * @param r The r.
 * @param v1 The v1.
 */
void records_from_v1(records_t *r, const records_v1_t *v1);

enum { REC_NEW_RACE = 1u << 0, REC_NEW_LAP = 1u << 1 };

/**
 * @brief records init.
 * @param r The r.
 */
void records_init(records_t *r);

/**
 * @brief A finished race: count it, keep what beat the record. @return REC_NEW_* bits.
 * @param r The r.
 * @param circuit The circuit.
 * @param mode The mode.
 * @param cc The cc.
 * @param race_s The race s.
 * @param best_lap_s The best lap s.
 * @param place The place.
 * @param racers The racers.
 */
uint32_t records_add(records_t *r, int circuit, int mode, int cc, float race_s, float best_lap_s, int place,
                     int racers);

/**
 * @brief Read the saved records into @p r (fresh ones when nothing usable is saved).
 * @param r The r.
 */
void records_load(records_t *r);

/**
 * @brief Save @p r. @return false when the write failed.
 * @param r The r.
 */
bool records_save(const records_t *r);

#ifdef __cplusplus
}
#endif

#endif /* RECORDS_H_ */
