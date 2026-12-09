// adsb-radar — fetches the latest METAR from the Aviation Weather Center API
// Copyright (C) 2026 Mark Williams
// SPDX-License-Identifier: GPL-3.0-or-later
#include "metar.h"
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static bool normalize_airport(const char *source, char airport[5])
{
    if (strlen(source) != 4) return false;
    for (int i = 0; i < 4; i++) {
        unsigned char c = (unsigned char)source[i];
        if (!isalnum(c)) return false;
        airport[i] = (char)toupper(c);
    }
    airport[4] = '\0';
    return true;
}

static bool fetch_metar(const char *airport, char raw[METAR_MAX_RAW])
{
    char ids_arg[16];
    snprintf(ids_arg, sizeof(ids_arg), "ids=%s", airport);
    const char *args[] = {
        "curl", "--silent", "--show-error", "--fail", "--location",
        "--max-time", "10", "--connect-timeout", "5", "--get",
        "--data-urlencode", ids_arg,
        "--data-urlencode", "format=raw",
        "https://aviationweather.gov/api/data/metar", NULL
    };

    SDL_Process *process = SDL_CreateProcess(args, true);
    if (!process) {
        SDL_LogWarn(SDL_LOG_CATEGORY_APPLICATION,
                    "METAR: could not start curl: %s", SDL_GetError());
        return false;
    }

    int exit_code = -1;
    size_t size = 0;
    char *output = (char *)SDL_ReadProcess(process, &size, &exit_code);
    SDL_DestroyProcess(process);
    if (!output || exit_code != 0 || size == 0) {
        SDL_free(output);
        return false;
    }

    /* The raw endpoint can return several recent reports. Keep its first,
       newest line and discard any control characters from the response. */
    size_t n = 0;
    for (size_t i = 0; i < size && output[i] != '\n' && n < METAR_MAX_RAW - 1; i++) {
        unsigned char c = (unsigned char)output[i];
        if (c == '\r' || c == '\t') c = ' ';
        if (c >= 32 && c < 127)
            raw[n++] = (char)c;
    }
    while (n > 0 && raw[n - 1] == ' ') n--;
    raw[n] = '\0';
    SDL_free(output);
    return n > 0;
}

static bool should_quit(MetarThreadArgs *args)
{
    SDL_LockMutex(args->quit_mutex);
    bool quit = *args->quit;
    SDL_UnlockMutex(args->quit_mutex);
    return quit;
}

int metar_thread_func(void *userdata)
{
    MetarThreadArgs *args = (MetarThreadArgs *)userdata;
    char airport[5];
    if (!normalize_airport(args->config->metar_airport, airport)) {
        SDL_LogWarn(SDL_LOG_CATEGORY_APPLICATION,
                    "METAR: airport '%s' must be a four-character ICAO code",
                    args->config->metar_airport);
        SDL_LockMutex(args->metar->mutex);
        args->metar->request_in_progress = false;
        args->metar->last_fetch_ok = false;
        SDL_UnlockMutex(args->metar->mutex);
        free(args);
        return 0;
    }

    while (!should_quit(args)) {
        char raw[METAR_MAX_RAW] = "";
        bool ok = fetch_metar(airport, raw);
        SDL_LockMutex(args->metar->mutex);
        args->metar->request_in_progress = false;
        args->metar->last_fetch_ok = ok;
        if (ok) {
            snprintf(args->metar->raw, sizeof(args->metar->raw), "%s", raw);
            args->metar->fetched_at = time(NULL);
        }
        SDL_UnlockMutex(args->metar->mutex);

        SDL_LockMutex(args->quit_mutex);
        if (!*args->quit)
            SDL_WaitConditionTimeout(args->wake_cond, args->quit_mutex,
                                     args->config->metar_refresh_interval_ms);
        SDL_UnlockMutex(args->quit_mutex);
    }

    free(args);
    return 0;
}
