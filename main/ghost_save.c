/* SPDX-License-Identifier: GPL-3.0-or-later */
/**
 * @file ghost_save.c
 * @brief A circuit's ghost on the Dot: one blob per circuit in khal_nvs,
 *        only the samples it kept (~7 KB for a race).
 *
 * Every circuit's ghost would not fit the 64 KB the Dot's khal_nvs
 * shares with kodeOS, so it keeps GHOST_SLOTS of them: the circuits raced
 * against or beaten most lately ("ghostidx", most lately first). A ghost
 * found without the index - saved before it, or a write cut short - joins
 * the list as the oldest, so nothing is ever left behind taking room.
 */
#include "ghost.h"

#include <stdio.h>

#include "khal_nvs.h"
#include "track.h"

#define NS  "kodykart"
#define IDX "ghostidx"
#define ROOM 32   /* circuits a list can name while it is put in order */

/** @brief The number a circuit's ghost is kept under: a reworked circuit's apart from the one 1.2.x left. */
static int slot_of(int circuit)
{
    if ( 0 != TK_ALL[circuit]->rules )
    {
        return 100 + circuit;
    }
    return circuit;
}

static void key_for(char *key, size_t cap, int circuit)
{
    snprintf(key, cap, "ghost%d", circuit);
}

/** @brief The saved ghosts, most lately used first: the index, then any ghost it does not name. */
static int saved_ghosts(uint8_t *lru)
{
    uint8_t idx[1 + GHOST_SLOTS] = { 0 };   /* n, then the circuits */
    size_t len = sizeof idx;
    int n = 0;
    if ( (khal_nvs_get_blob(NS, IDX, idx, &len) == KODE_OK) && (sizeof idx == len) )
    {
        for ( int i = 0; i < idx[0] && GHOST_SLOTS > i; i++ )
        {
            lru[n++] = idx[1 + i];
        }
    }
    char key[16];
    for ( uint16_t k = 0; ROOM > n && khal_nvs_key(NS, k, key, sizeof key) == KODE_OK; k++ )
    {
        int c;
        char tail;
        if ( (sscanf(key, "ghost%d%c", &c, &tail) != 1) || (0 > c) || (255 < c) )
        {
            continue;
        }
        bool known = false;
        for ( int i = 0; i < n && !known; i++ )
        {
            known = lru[i] == c;
        }
        if ( !known )
        {
            lru[n++] = (uint8_t)c;
        }
    }
    return n;
}

/** @brief @p circuit's ghost was just used: first in the index, and the ghosts past GHOST_SLOTS erased. */
static void touch(int circuit)
{
    uint8_t lru[ROOM], out[ROOM];
    int n = saved_ghosts(lru), n_out = 0;
    if ( (0 < n) && (lru[0] == circuit) && (GHOST_SLOTS >= n) )
    {
        return;
    }   /* already first, nothing to drop */
    n = ghost_lru_touch(lru, n, ROOM, circuit, out, &n_out);
    char key[12];
    for ( int i = 0; i < n_out; i++ )
    {
        key_for(key, sizeof key, out[i]);
        (void)khal_nvs_erase(NS, key);
    }
    uint8_t idx[1 + GHOST_SLOTS] = { (uint8_t)n };
    for ( int i = 0; i < n; i++ )
    {
        idx[1 + i] = lru[i];
    }
    (void)khal_nvs_set_blob(NS, IDX, idx, sizeof idx);
}

bool ghost_load(ghost_t *g, int circuit)
{
    char key[12];
    key_for(key, sizeof key, slot_of(circuit));
    size_t len = sizeof *g;
    if ( (khal_nvs_get_blob(NS, key, g, &len) != KODE_OK) || (GHOST_VERSION != g->version) || (GHOST_MAX < g->n) ||
        (GHOST_BYTES(g) != len) || (g->circuit != circuit) )
    {
        g->n = 0;
        g->time_cs = 0;
        return false;
    }
    touch(slot_of(circuit));
    return true;
}

bool ghost_save(const ghost_t *g)
{
    /* Room first: the index makes this circuit the latest and erases the one it pushes out. */
    touch(slot_of(g->circuit));
    char key[12];
    key_for(key, sizeof key, slot_of(g->circuit));
    return khal_nvs_set_blob(NS, key, g, GHOST_BYTES(g)) == KODE_OK;
}
