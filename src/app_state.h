// adsb-radar — AppState struct aggregating all subsystem handles
// Copyright (C) 2026 Mark Williams
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <stdbool.h>
#include <SDL3/SDL.h>
#include <SDL3_ttf/SDL_ttf.h>
#include "config.h"
#include "aircraft.h"
#include "projection.h"
#include "map_geometry.h"
#include "render_labels.h"
#include "input.h"
#include "gps.h"
#include "metar.h"

#define COVERAGE_BINS 72   /* 5 degree sectors */

typedef enum {
    CLOCK_MODE_FACE = 0,
    CLOCK_MODE_SECONDS,
    CLOCK_MODE_MINUTES,
    CLOCK_MODE_COUNT
} ClockMode;

typedef struct AppState {
    Config           config;

    SDL_Window      *window;
    SDL_Renderer    *renderer;
    TTF_TextEngine  *text_engine;
    TTF_Font        *font;
    TTF_Font        *clock_font; /* oversized monospace clock display; may equal font */
    TTF_Font        *label_font; /* aircraft labels; may equal font */
    TTF_Font        *list_font;  /* for aircraft list panel; may equal font */
    TTF_Font        *metar_font; /* slightly larger METAR text; may equal font */

    AircraftList     aircraft_list;
    MapGeometry     *map_layers[MAX_MAP_LAYERS];
    TTF_Font        *map_layer_fonts[MAX_MAP_LAYERS]; /* NULL or font for layer names */
    int              map_layer_count;
    ProjectionState  proj;
    LabelCache       label_cache;
    InputState       input;
    bool             ac_list_open;
    bool             night_mode;
    ClockMode        clock_mode;
    char             selected_hex[7]; /* aircraft with a pinned full label; empty = none */

    GPSState         gps;
    SDL_Thread      *gps_thread;
    MetarState       metar;
    SDL_Thread      *metar_thread;
    double           max_range_km;   /* running max; main thread only */
    double           bearing_range_km[COVERAGE_BINS]; /* farthest aircraft per bearing bin; 0 = none seen */
    bool             show_coverage;  /* coverage polygon toggle */

    SDL_Thread      *net_thread;
    SDL_Condition   *wake_cond;
    SDL_Mutex       *quit_mutex;
    volatile bool    quit;
} AppState;

/* Initialise all subsystems.  Returns true on success. */
bool app_state_init(AppState *app, int argc, char **argv);

/* Shutdown and free all resources. */
void app_state_destroy(AppState *app);
