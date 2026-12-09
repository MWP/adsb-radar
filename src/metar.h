// adsb-radar — METAR state and background fetch thread
// Copyright (C) 2026 Mark Williams
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "config.h"
#include <time.h>
#include <SDL3/SDL.h>

#define METAR_MAX_RAW 256

typedef struct {
    char       raw[METAR_MAX_RAW];
    time_t     fetched_at;
    bool       request_in_progress;
    bool       last_fetch_ok;
    SDL_Mutex *mutex;
} MetarState;

typedef struct {
    const Config  *config;
    MetarState    *metar;
    SDL_Mutex     *quit_mutex;
    SDL_Condition *wake_cond;
    volatile bool *quit;
} MetarThreadArgs;

int metar_thread_func(void *userdata);
