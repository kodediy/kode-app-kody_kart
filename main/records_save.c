/* SPDX-License-Identifier: GPL-3.0-or-later */
/**
 * @file records_save.c
 * @brief The records on the Dot: one blob in khal_nvs, namespace "kodykart".
 */
#include "records.h"

#include <string.h>

#include "esp_heap_caps.h"
#include "khal_nvs.h"
#include "track.h"

_Static_assert(REC_CIRCUITS >= TK_CIRCUITS, "a record for every circuit");

#define NS    "kodykart"
#define KEY   "records14"   /* 1.4.0: room for 48 circuits */
#define KEY13 "records13"   /* 1.3.0's, with its reworked circuits' own times */
#define KEY12 "records"     /* 1.2.x's; both stay as they were, for whoever goes back a version */

/** @brief Read the blob under @p key, of whatever version. */
static bool load(records_t *r, const char *key, void *buf)
{
    size_t len = sizeof(records_t);   /* the biggest there has been */
    return (khal_nvs_get_blob(NS, key, buf, &len) == KODE_OK) && records_read(r, buf, len);
}

void records_load(records_t *r)
{
    records_init(r);
    void *buf = heap_caps_malloc(sizeof(records_t), MALLOC_CAP_SPIRAM);
    if ( !buf )
    {
        return;
    }
    if ( !load(r, KEY, buf) && !load(r, KEY13, buf) && load(r, KEY12, buf) )
    {
        /* Straight from 1.2.x: the circuits that are no longer the same start afresh. */
        for ( int c = 0; TK_CIRCUITS > c; c++ )
        {
            if ( 0 != TK_ALL[c]->rules )
            {
                memset(r->best_race_cs[c], 0, sizeof r->best_race_cs[c]);
                memset(r->best_lap_cs[c], 0, sizeof r->best_lap_cs[c]);
            }
        }
    }
    heap_caps_free(buf);
}

bool records_save(const records_t *r)
{
    return khal_nvs_set_blob(NS, KEY, r, sizeof *r) == KODE_OK;
}
