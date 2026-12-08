// adsb-radar — optional offline ICAO24 -> registration/type lookup
// Copyright (C) 2026 Mark Williams
// SPDX-License-Identifier: GPL-3.0-or-later
#include "aircraft_db.h"
#include <SDL3/SDL.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#define DB_MAGIC     "ADSBDB2"
#define DB_HEADER    16
#define DB_RECORD    28

static unsigned char *g_db      = NULL;
static uint32_t       g_count   = 0;
static uint32_t       g_pool    = 0;   /* byte offset of the description pool */
static uint32_t       g_pool_sz = 0;

static uint32_t read_u32(const unsigned char *p)
{
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) |
           ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

bool aircraft_db_load(const char *path)
{
    aircraft_db_free();
    if (!path || !path[0]) return false;

    size_t size = 0;
    void *data = SDL_LoadFile(path, &size);
    if (!data) {
        SDL_LogWarn(SDL_LOG_CATEGORY_APPLICATION,
                    "Aircraft database '%s' not loaded: %s", path, SDL_GetError());
        return false;
    }

    unsigned char *bytes = data;
    if (size < DB_HEADER || memcmp(bytes, DB_MAGIC, 8) != 0) {
        SDL_LogWarn(SDL_LOG_CATEGORY_APPLICATION,
                    "Aircraft database '%s' has a bad header", path);
        SDL_free(data);
        return false;
    }

    uint32_t count   = read_u32(bytes + 8);
    uint32_t pool_sz = read_u32(bytes + 12);
    if ((size - DB_HEADER) / DB_RECORD < count ||
        size - DB_HEADER - (size_t)count * DB_RECORD < pool_sz) {
        SDL_LogWarn(SDL_LOG_CATEGORY_APPLICATION,
                    "Aircraft database '%s' is truncated", path);
        SDL_free(data);
        return false;
    }

    g_db    = bytes;
    g_count = count;
    g_pool    = DB_HEADER + count * DB_RECORD;
    g_pool_sz = pool_sz;
    SDL_Log("Aircraft database: %u aircraft from %s", count, path);
    return true;
}

void aircraft_db_free(void)
{
    if (g_db) SDL_free(g_db);
    g_db    = NULL;
    g_count = 0;
    g_pool = g_pool_sz = 0;
}

static void copy_field(char *dst, size_t cap, const unsigned char *src, size_t n)
{
    size_t len = 0;
    while (len < n && len < cap - 1 && src[len]) len++;
    memcpy(dst, src, len);
    dst[len] = '\0';
}

void aircraft_db_fill(Aircraft *ac)
{
    if (!g_db || (ac->type[0] && ac->reg[0] && ac->desc[0] && ac->year > 0)) return;

    char *end = NULL;
    unsigned long hex = strtoul(ac->hex, &end, 16);
    if (end == ac->hex || *end != '\0') return;

    uint32_t lo = 0, hi = g_count;
    while (lo < hi) {
        uint32_t mid = lo + (hi - lo) / 2;
        const unsigned char *rec = g_db + DB_HEADER + (size_t)mid * DB_RECORD;
        uint32_t key = read_u32(rec);
        if (key == (uint32_t)hex) {
            if (!ac->type[0]) copy_field(ac->type, sizeof(ac->type), rec + 4, 4);
            if (!ac->reg[0])  copy_field(ac->reg,  sizeof(ac->reg),  rec + 8, 12);
            if (!ac->desc[0]) {
                uint32_t off = read_u32(rec + 20);
                if (off < g_pool_sz)
                    copy_field(ac->desc, sizeof(ac->desc), g_db + g_pool + off,
                               g_pool_sz - off);
            }
            if (ac->year <= 0) ac->year = (int)(rec[24] | (rec[25] << 8));
            return;
        }
        if (key < (uint32_t)hex) lo = mid + 1;
        else                     hi = mid;
    }
}
