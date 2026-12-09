// adsb-radar — LabelCache struct, label layout and label draw declarations
// Copyright (C) 2026 Mark Williams
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <SDL3/SDL.h>
#include <SDL3_ttf/SDL_ttf.h>
#include "aircraft.h"
#include "config.h"

/* Per-aircraft label cache entry */
typedef struct {
    char       key[320];      /* "hex:" + rendered text; detects content changes */
    TTF_Text  *text;
    SDL_FRect  box;           /* last placed box, used for hit testing */
    float      dot_x, dot_y;  /* last symbol position */
    int        slot;          /* last placement slot; only valid when has_slot */
    bool       has_slot;
    bool       shown;         /* drawn this frame */
} LabelEntry;

typedef struct {
    LabelEntry entries[AIRCRAFT_MAX];
    int        count;
} LabelCache;

/* One label to place and draw this frame.  Fill entry, dot, tip, w and h
   (from label_prepare); label_layout fills box. */
typedef struct {
    LabelEntry *entry;
    float       dot_x, dot_y;   /* aircraft symbol */
    float       tip_x, tip_y;   /* end of heading line (== dot when none) */
    float       w, h;           /* box size including padding */
    SDL_FRect   box;
} LabelItem;

void label_cache_init(LabelCache *cache);
void label_cache_destroy(LabelCache *cache);

/* Call once per frame before label_prepare. */
void label_cache_begin_frame(LabelCache *cache);

/* Build or refresh the cached text for an aircraft.  Content comes from
   cfg->label_fields (callsign + level only when compact); ref_lat/ref_lon feed
   dist/bearing.  Returns NULL when there is nothing to draw. */
LabelEntry *label_prepare(LabelCache *cache,
                          TTF_Font *font,
                          TTF_TextEngine *engine,
                          const Aircraft *ac,
                          const Config *cfg,
                          double ref_lat, double ref_lon,
                          bool compact, bool detailed,
                          float *w, float *h);

/* Choose a box position for every item.  Items must be in priority order
   (most important first); earlier items win contested space. */
void label_layout(LabelItem *items, int n, int screen_w, int screen_h,
                  float dot_radius, bool declutter, const SDL_FRect *avoid);

/* Draw the box, leader line and text of one placed item. */
void label_draw(const LabelItem *item,
                SDL_Renderer *renderer,
                const Aircraft *ac,
                const Config *cfg,
                float dot_radius,
                bool selected);

/* Aircraft whose label box or symbol is at (x, y); writes its hex and returns
   true. */
bool label_hit_test(const LabelCache *cache, float x, float y, char hex_out[7]);

/* Remove cache entries for aircraft that are no longer active. */
void label_cache_prune(LabelCache *cache,
                        const Aircraft *entries, int count);
