// adsb-radar — TTF label cache: creates, caches, and draws per-aircraft callsign/altitude labels
// Copyright (C) 2026 Mark Williams
// SPDX-License-Identifier: GPL-3.0-or-later
#include "render_labels.h"
#include <string.h>
#include <stdio.h>
#include <math.h>
#include <stdlib.h>
#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

void label_cache_init(LabelCache *cache)
{
    memset(cache, 0, sizeof(*cache));
}

void label_cache_destroy(LabelCache *cache)
{
    for (int i = 0; i < AIRCRAFT_MAX; i++) {
        if (cache->entries[i].text) {
            TTF_DestroyText(cache->entries[i].text);
            cache->entries[i].text = NULL;
        }
    }
}

static LabelEntry *find_or_alloc(LabelCache *cache, const char *hex)
{
    /* First pass: find existing entry by hex prefix of key */
    for (int i = 0; i < AIRCRAFT_MAX; i++) {
        if (cache->entries[i].text &&
            strncmp(cache->entries[i].key, hex, 6) == 0)
            return &cache->entries[i];
    }
    /* Second pass: find empty slot */
    for (int i = 0; i < AIRCRAFT_MAX; i++) {
        if (!cache->entries[i].text) {
            cache->entries[i].key[0] = '\0';
            return &cache->entries[i];
        }
    }
    return NULL;
}

static void geo_dist_bearing(double lat1, double lon1, double lat2, double lon2,
                             double *dist_nm, double *bearing_deg)
{
    const double R = M_PI / 180.0;
    double p1 = lat1 * R, p2 = lat2 * R, dl = (lon2 - lon1) * R;
    double a = sin((p2 - p1) / 2) * sin((p2 - p1) / 2) +
               cos(p1) * cos(p2) * sin(dl / 2) * sin(dl / 2);
    *dist_nm = 2.0 * asin(sqrt(a)) * 3440.065;
    double y = sin(dl) * cos(p2);
    double x = cos(p1) * sin(p2) - sin(p1) * cos(p2) * cos(dl);
    double b = atan2(y, x) / R;
    *bearing_deg = fmod(b + 360.0, 360.0);
}

/* Writes the text for one field; returns false if the value is unknown. */
static bool format_field(LabelField f, const Aircraft *ac, bool metric,
                         double ref_lat, double ref_lon, char *out, size_t cap)
{
    switch (f) {
    case LF_CALLSIGN:
        snprintf(out, cap, "%s", ac->flight[0] ? ac->flight : ac->hex);
        return true;
    case LF_HEX:      if (!ac->hex[0])      return false; snprintf(out, cap, "%s", ac->hex);      return true;
    case LF_TYPE:     if (!ac->type[0])     return false; snprintf(out, cap, "%s", ac->type);     return true;
    case LF_REG:      if (!ac->reg[0])      return false; snprintf(out, cap, "%s", ac->reg);      return true;
    case LF_DESC:     if (!ac->desc[0])     return false; snprintf(out, cap, "%s", ac->desc);     return true;
    case LF_CATEGORY: if (!ac->category[0]) return false; snprintf(out, cap, "%s", ac->category); return true;
    case LF_SQUAWK:   if (!ac->squawk[0])   return false; snprintf(out, cap, "SQ%s", ac->squawk); return true;
    case LF_ALT:
        if (isnan(ac->alt_baro) || ac->alt_baro <= -9999.0f) return false;
        if (metric) snprintf(out, cap, "%dm",  (int)(ac->alt_baro * 0.3048f));
        else        snprintf(out, cap, "%dft", (int)ac->alt_baro);
        return true;
    case LF_ALT_GEOM:
        if (isnan(ac->alt_geom)) return false;
        if (metric) snprintf(out, cap, "G%dm",  (int)(ac->alt_geom * 0.3048f));
        else        snprintf(out, cap, "G%dft", (int)ac->alt_geom);
        return true;
    case LF_VS:
        if (isnan(ac->baro_rate)) return false;
        if (metric) snprintf(out, cap, "%+.1fm/s", ac->baro_rate * 0.3048f / 60.0f);
        else        snprintf(out, cap, "%+dfpm", (int)ac->baro_rate);
        return true;
    case LF_GS:
        if (isnan(ac->gs) || ac->gs < 0.0f) return false;
        if (metric) snprintf(out, cap, "%dkm/h", (int)(ac->gs * 1.852f));
        else        snprintf(out, cap, "%dkt",   (int)ac->gs);
        return true;
    case LF_IAS:
        if (isnan(ac->ias)) return false;
        if (metric) snprintf(out, cap, "I%dkm/h", (int)(ac->ias * 1.852f));
        else        snprintf(out, cap, "I%dkt",   (int)ac->ias);
        return true;
    case LF_TAS:
        if (isnan(ac->tas)) return false;
        if (metric) snprintf(out, cap, "T%dkm/h", (int)(ac->tas * 1.852f));
        else        snprintf(out, cap, "T%dkt",   (int)ac->tas);
        return true;
    case LF_MACH:
        if (isnan(ac->mach)) return false;
        snprintf(out, cap, "M%.2f", ac->mach);
        return true;
    case LF_TRACK:
        if (isnan(ac->track)) return false;
        snprintf(out, cap, "%03d\xC2\xB0", (int)ac->track);
        return true;
    case LF_MAG:
        if (isnan(ac->mag_heading)) return false;
        snprintf(out, cap, "M%03d\xC2\xB0", (int)ac->mag_heading);
        return true;
    case LF_SEL_ALT:
        if (isnan(ac->nav_alt)) return false;
        if (metric) snprintf(out, cap, "SEL%dm",  (int)(ac->nav_alt * 0.3048f));
        else        snprintf(out, cap, "SEL%dft", (int)ac->nav_alt);
        return true;
    case LF_RSSI:
        if (isnan(ac->rssi)) return false;
        snprintf(out, cap, "%ddB", (int)ac->rssi);
        return true;
    case LF_SEEN:
        if (isnan(ac->seen)) return false;
        snprintf(out, cap, "%ds", (int)ac->seen);
        return true;
    case LF_YEAR:
        if (ac->year <= 0) return false;
        snprintf(out, cap, "%d", ac->year);
        return true;
    case LF_DIST:
    case LF_BEARING: {
        if (!ac->has_position || isnan(ref_lat) || isnan(ref_lon)) return false;
        double d, b;
        geo_dist_bearing(ref_lat, ref_lon, ac->lat, ac->lon, &d, &b);
        if (f == LF_BEARING) snprintf(out, cap, "B%03d\xC2\xB0", (int)b);
        else if (metric)     snprintf(out, cap, "%.1fkm", d * 1.852);
        else                 snprintf(out, cap, "%.1fnm", d);
        return true;
    }
    default:
        return false;
    }
}

void render_label(LabelCache *cache,
                  TTF_Font *font,
                  SDL_Renderer *renderer,
                  TTF_TextEngine *engine,
                  const Aircraft *ac,
                  float sx, float sy,
                  const Config *cfg,
                  double ref_lat, double ref_lon,
                  bool compact)
{
    char label[256] = "";
    size_t len = 0;

    if (compact) {
        char tok[48];
        if (format_field(LF_CALLSIGN, ac, cfg->units_metric, ref_lat, ref_lon,
                         tok, sizeof(tok)))
            snprintf(label, sizeof(label), "%s", tok);
        len = strlen(label);
    }

    for (int l = 0; !compact && l < cfg->label_line_count; l++) {
        char line[128] = "";
        size_t ll = 0;
        for (int i = 0; i < cfg->label_field_count[l]; i++) {
            char tok[48];
            if (!format_field(cfg->label_fields[l][i], ac, cfg->units_metric,
                              ref_lat, ref_lon, tok, sizeof(tok)))
                continue;
            int n = snprintf(line + ll, sizeof(line) - ll, "%s%s", ll ? " " : "", tok);
            if (n > 0 && ll + (size_t)n < sizeof(line)) ll += (size_t)n;
        }
        if (!ll) continue;
        int n = snprintf(label + len, sizeof(label) - len, "%s%s", len ? "\n" : "", line);
        if (n > 0 && len + (size_t)n < sizeof(label)) len += (size_t)n;
    }
    if (!len) return;

    bool emergency = aircraft_is_emergency(ac);

    char key[sizeof(((LabelEntry *)0)->key)];
    snprintf(key, sizeof(key), "%.6s:%c%s", ac->hex, emergency ? '!' : '.', label);

    LabelEntry *entry = find_or_alloc(cache, ac->hex);
    if (!entry) return;

    /* Recreate TTF_Text only if content changed */
    if (!entry->text || strcmp(entry->key, key) != 0) {
        if (entry->text) {
            TTF_DestroyText(entry->text);
            entry->text = NULL;
        }
        entry->text = TTF_CreateText(engine, font, label, 0);
        if (!entry->text) return;
        strncpy(entry->key, key, sizeof(entry->key) - 1);
        entry->key[sizeof(entry->key) - 1] = '\0';
    }

    const Uint8 *c = emergency ? cfg->col_label_emergency : cfg->col_label;
    Uint8 alpha = (Uint8)(ac->fade_alpha * (float)c[3]);
    TTF_SetTextColor(entry->text, c[0], c[1], c[2], alpha);

    float tx = sx + 8.0f, ty = sy - 8.0f;
    if (cfg->col_label_bg[3] > 0) {
        int tw = 0, th = 0;
        if (TTF_GetTextSize(entry->text, &tw, &th)) {
            const float pad = 3.0f;
            SDL_FRect box = { tx - pad, ty - pad, (float)tw + 2 * pad, (float)th + 2 * pad };
            SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
            SDL_SetRenderDrawColor(renderer, cfg->col_label_bg[0], cfg->col_label_bg[1],
                                   cfg->col_label_bg[2],
                                   (Uint8)(ac->fade_alpha * (float)cfg->col_label_bg[3]));
            SDL_RenderFillRect(renderer, &box);
            SDL_SetRenderDrawColor(renderer, c[0], c[1], c[2], (Uint8)(alpha / 3));
            SDL_RenderRect(renderer, &box);
        }
    }
    TTF_DrawRendererText(entry->text, tx, ty);
}

void label_cache_prune(LabelCache *cache,
                        const Aircraft *entries, int count)
{
    for (int i = 0; i < AIRCRAFT_MAX; i++) {
        if (!cache->entries[i].text) continue;

        char hex[7];
        strncpy(hex, cache->entries[i].key, 6);
        hex[6] = '\0';

        bool found = false;
        for (int j = 0; j < count; j++) {
            if (entries[j].active &&
                strcmp(entries[j].hex, hex) == 0) {
                found = true;
                break;
            }
        }
        if (!found) {
            TTF_DestroyText(cache->entries[i].text);
            cache->entries[i].text = NULL;
            cache->entries[i].key[0] = '\0';
        }
    }
}
