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
            cache->entries[i].key[0]   = '\0';
            cache->entries[i].has_slot = false;
            cache->entries[i].shown    = false;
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

#define TREND_FPM 300.0f   /* |vertical rate| above this shows a climb/descent arrow */

/* ICAO wake turbulence category from the ADS-B emitter category. */
static char wake_letter(const Aircraft *ac)
{
    if (ac->category[0] != 'A') return 0;
    switch (ac->category[1]) {
    case '1': return 'L';
    case '2':
    case '3':
    case '4': return 'M';
    case '5': return 'H';
    default:  return 0;
    }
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
        if (f_isnan(ac->alt_baro) || ac->alt_baro <= -9999.0f) return false;
        if (metric) snprintf(out, cap, "%dm",  (int)(ac->alt_baro * 0.3048f));
        else        snprintf(out, cap, "%dft", (int)ac->alt_baro);
        return true;
    case LF_ALT_GEOM:
        if (f_isnan(ac->alt_geom)) return false;
        if (metric) snprintf(out, cap, "G%dm",  (int)(ac->alt_geom * 0.3048f));
        else        snprintf(out, cap, "G%dft", (int)ac->alt_geom);
        return true;
    case LF_VS:
        if (f_isnan(ac->baro_rate)) return false;
        if (metric) snprintf(out, cap, "%+.1fm/s", ac->baro_rate * 0.3048f / 60.0f);
        else        snprintf(out, cap, "%+dfpm", (int)ac->baro_rate);
        return true;
    case LF_GS:
        if (f_isnan(ac->gs) || ac->gs < 0.0f) return false;
        if (metric) snprintf(out, cap, "%dkm/h", (int)(ac->gs * 1.852f));
        else        snprintf(out, cap, "%dkt",   (int)ac->gs);
        return true;
    case LF_IAS:
        if (f_isnan(ac->ias)) return false;
        if (metric) snprintf(out, cap, "I%dkm/h", (int)(ac->ias * 1.852f));
        else        snprintf(out, cap, "I%dkt",   (int)ac->ias);
        return true;
    case LF_TAS:
        if (f_isnan(ac->tas)) return false;
        if (metric) snprintf(out, cap, "T%dkm/h", (int)(ac->tas * 1.852f));
        else        snprintf(out, cap, "T%dkt",   (int)ac->tas);
        return true;
    case LF_MACH:
        if (f_isnan(ac->mach)) return false;
        snprintf(out, cap, "M%.2f", ac->mach);
        return true;
    case LF_TRACK:
        if (f_isnan(ac->track)) return false;
        snprintf(out, cap, "%03d\xC2\xB0", (int)ac->track);
        return true;
    case LF_MAG:
        if (f_isnan(ac->mag_heading)) return false;
        snprintf(out, cap, "M%03d\xC2\xB0", (int)ac->mag_heading);
        return true;
    case LF_SEL_ALT:
        if (f_isnan(ac->nav_alt)) return false;
        if (metric) snprintf(out, cap, "SEL%dm",  (int)(ac->nav_alt * 0.3048f));
        else        snprintf(out, cap, "SEL%dft", (int)ac->nav_alt);
        return true;
    case LF_RSSI:
        if (f_isnan(ac->rssi)) return false;
        snprintf(out, cap, "%ddB", (int)ac->rssi);
        return true;
    case LF_SEEN:
        if (f_isnan(ac->seen)) return false;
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

    case LF_LEVEL: {
        if (f_isnan(ac->alt_baro) || ac->alt_baro <= -9999.0f) return false;
        int lvl = metric ? (int)lroundf(ac->alt_baro * 0.3048f / 10.0f)
                         : (int)lroundf(ac->alt_baro / 100.0f);
        if (lvl < 0) lvl = 0;
        const char *trend = " ";
        if (!f_isnan(ac->baro_rate)) {
            if (ac->baro_rate >  TREND_FPM) trend = "\xE2\x86\x91";
            if (ac->baro_rate < -TREND_FPM) trend = "\xE2\x86\x93";
        }
        snprintf(out, cap, "%03d%s", lvl, trend);
        return true;
    }
    case LF_CLEARED: {
        if (f_isnan(ac->nav_alt)) return false;
        int lvl = metric ? (int)lroundf(ac->nav_alt * 0.3048f / 10.0f)
                         : (int)lroundf(ac->nav_alt / 100.0f);
        if (lvl < 0) lvl = 0;
        snprintf(out, cap, "%03d", lvl);
        return true;
    }
    case LF_WAKE: {
        char w = wake_letter(ac);
        if (!w) return false;
        snprintf(out, cap, "%c", w);
        return true;
    }
    case LF_TYPEWAKE: {
        if (!ac->type[0]) return false;
        char w = wake_letter(ac);
        if (w) snprintf(out, cap, "%s/%c", ac->type, w);
        else   snprintf(out, cap, "%s", ac->type);
        return true;
    }
    default:
        return false;
    }
}

#define LABEL_PAD 3.0f

void label_cache_begin_frame(LabelCache *cache)
{
    for (int i = 0; i < AIRCRAFT_MAX; i++)
        cache->entries[i].shown = false;
}

LabelEntry *label_prepare(LabelCache *cache,
                          TTF_Font *font,
                          TTF_TextEngine *engine,
                          const Aircraft *ac,
                          const Config *cfg,
                          double ref_lat, double ref_lon,
                          bool compact, bool detailed,
                          float *w, float *h)
{
    const int line_count = detailed ? cfg->detail_line_count : cfg->label_line_count;
    const int *field_count = detailed ? cfg->detail_field_count : cfg->label_field_count;
    const LabelField (*fields)[LABEL_MAX_FIELDS] =
        detailed ? cfg->detail_fields : cfg->label_fields;

    char label[256] = "";
    size_t len = 0;

    if (compact) {
        char tok[48];
        static const LabelField compact_fields[] = { LF_CALLSIGN, LF_LEVEL };
        for (size_t i = 0; i < sizeof(compact_fields) / sizeof(compact_fields[0]); i++) {
            if (!format_field(compact_fields[i], ac, cfg->units_metric, ref_lat, ref_lon,
                              tok, sizeof(tok)))
                continue;
            int n = snprintf(label + len, sizeof(label) - len, "%s%s", len ? " " : "", tok);
            if (n > 0 && len + (size_t)n < sizeof(label)) len += (size_t)n;
        }
    }

    for (int l = 0; !compact && l < line_count; l++) {
        char line[128] = "";
        size_t ll = 0;
        for (int i = 0; i < field_count[l]; i++) {
            char tok[48];
            if (!format_field(fields[l][i], ac, cfg->units_metric,
                              ref_lat, ref_lon, tok, sizeof(tok)))
                continue;
            int n = snprintf(line + ll, sizeof(line) - ll, "%s%s", ll ? " " : "", tok);
            if (n > 0 && ll + (size_t)n < sizeof(line)) ll += (size_t)n;
        }
        if (!ll) continue;
        int n = snprintf(label + len, sizeof(label) - len, "%s%s", len ? "\n" : "", line);
        if (n > 0 && len + (size_t)n < sizeof(label)) len += (size_t)n;
    }
    if (!len) return NULL;

    bool emergency = aircraft_is_emergency(ac);

    char key[sizeof(((LabelEntry *)0)->key)];
    snprintf(key, sizeof(key), "%.6s:%c%s", ac->hex, emergency ? '!' : '.', label);

    LabelEntry *entry = find_or_alloc(cache, ac->hex);
    if (!entry) return NULL;

    /* Recreate TTF_Text only if content changed */
    if (!entry->text || strcmp(entry->key, key) != 0) {
        if (entry->text) {
            TTF_DestroyText(entry->text);
            entry->text = NULL;
        }
        entry->text = TTF_CreateText(engine, font, label, 0);
        if (!entry->text) return NULL;
        strncpy(entry->key, key, sizeof(entry->key) - 1);
        entry->key[sizeof(entry->key) - 1] = '\0';
    }

    int tw = 0, th = 0;
    if (!TTF_GetTextSize(entry->text, &tw, &th)) return NULL;
    *w = (float)tw + 2.0f * LABEL_PAD;
    *h = (float)th + 2.0f * LABEL_PAD;
    return entry;
}

static float overlap_area(const SDL_FRect *a, const SDL_FRect *b)
{
    float x0 = fmaxf(a->x, b->x), y0 = fmaxf(a->y, b->y);
    float x1 = fminf(a->x + a->w, b->x + b->w);
    float y1 = fminf(a->y + a->h, b->y + b->h);
    return (x1 > x0 && y1 > y0) ? (x1 - x0) * (y1 - y0) : 0.0f;
}

static bool rect_contains(const SDL_FRect *r, float x, float y, float margin)
{
    return x >= r->x - margin && x <= r->x + r->w + margin &&
           y >= r->y - margin && y <= r->y + r->h + margin;
}

#define LABEL_SLOTS 8

/* Candidate positions around the symbol, in order of preference:
   NE, SE, NW, SW, E, W, N, S. */
static void slot_origin(int s, float x, float y, float w, float h, float d,
                        float *ox, float *oy)
{
    const float side = d * 1.4f;
    switch (s) {
    case 0:  *ox = x + d;          *oy = y - d - h;     break;
    case 1:  *ox = x + d;          *oy = y + d;         break;
    case 2:  *ox = x - d - w;      *oy = y - d - h;     break;
    case 3:  *ox = x - d - w;      *oy = y + d;         break;
    case 4:  *ox = x + side;       *oy = y - h * 0.5f;  break;
    case 5:  *ox = x - side - w;   *oy = y - h * 0.5f;  break;
    case 6:  *ox = x - w * 0.5f;   *oy = y - d - h;     break;
    default: *ox = x - w * 0.5f;   *oy = y + d;         break;
    }
}

void label_layout(LabelItem *items, int n, int screen_w, int screen_h,
                  float dot_radius, bool declutter, const SDL_FRect *avoid)
{
    const SDL_FRect screen = { 0.0f, 0.0f, (float)screen_w, (float)screen_h };
    const float gap = dot_radius + 10.0f;
    const int slots = declutter ? LABEL_SLOTS : 1;

    for (int i = 0; i < n; i++) {
        LabelItem *it = &items[i];
        int   best_slot  = 0;
        float best_score = 0.0f;
        bool  have_best  = false;
        SDL_FRect best_box = { 0, 0, it->w, it->h };
        slot_origin(0, it->dot_x, it->dot_y, it->w, it->h, gap, &best_box.x, &best_box.y);

        int item_slots = slots;
        if (!declutter && avoid) {
            SDL_FRect first = { 0, 0, it->w, it->h };
            slot_origin(0, it->dot_x, it->dot_y, it->w, it->h, gap,
                        &first.x, &first.y);
            if (overlap_area(&first, avoid) > 0.0f)
                item_slots = LABEL_SLOTS;
        }

        for (int s = 0; s < item_slots; s++) {
            SDL_FRect box = { 0, 0, it->w, it->h };
            slot_origin(s, it->dot_x, it->dot_y, it->w, it->h, gap, &box.x, &box.y);

            float score = (float)s * 6.0f;
            if (it->entry->has_slot && it->entry->slot != s) score += 40.0f;
            score += (it->w * it->h - overlap_area(&box, &screen)) * 20.0f;
            if (avoid) {
                float avoid_overlap = overlap_area(&box, avoid);
                if (avoid_overlap > 0.0f)
                    score += 10000000.0f + avoid_overlap * 1000.0f;
            }

            if (declutter) {
                SDL_FRect padded = { box.x - 2.0f, box.y - 2.0f, box.w + 4.0f, box.h + 4.0f };
                for (int j = 0; j < i; j++)
                    score += overlap_area(&padded, &items[j].box) * 4.0f;
                for (int j = 0; j < n; j++) {
                    if (j == i) continue;
                    if (rect_contains(&box, items[j].dot_x, items[j].dot_y, dot_radius + 3.0f))
                        score += 600.0f;
                    if (rect_contains(&box, items[j].tip_x, items[j].tip_y, 2.0f))
                        score += 150.0f;
                }
                if (rect_contains(&box, it->tip_x, it->tip_y, 2.0f))
                    score += 150.0f;
            }

            /* !(a >= b) rather than a < b: a NaN score must not leave the box unplaced */
            if (!have_best || !(score >= best_score)) {
                have_best  = true;
                best_score = score;
                best_slot  = s;
                best_box   = box;
            }
        }

        /* If every nearby slot touches the clock, move the best candidate to
           the nearest clear edge of the reserved area. */
        if (avoid && overlap_area(&best_box, avoid) > 0.0f) {
            const float edge_gap = 4.0f;
            SDL_FRect clear[4] = {
                { avoid->x - it->w - edge_gap, best_box.y, it->w, it->h },
                { avoid->x + avoid->w + edge_gap, best_box.y, it->w, it->h },
                { best_box.x, avoid->y - it->h - edge_gap, it->w, it->h },
                { best_box.x, avoid->y + avoid->h + edge_gap, it->w, it->h },
            };
            float clear_score = INFINITY;
            SDL_FRect clear_box = best_box;
            for (int c = 0; c < 4; c++) {
                float dx = clear[c].x - best_box.x;
                float dy = clear[c].y - best_box.y;
                float score = sqrtf(dx * dx + dy * dy) * 10.0f;
                score += (it->w * it->h - overlap_area(&clear[c], &screen)) * 20.0f;
                if (declutter) {
                    SDL_FRect padded = { clear[c].x - 2.0f, clear[c].y - 2.0f,
                                         clear[c].w + 4.0f, clear[c].h + 4.0f };
                    for (int j = 0; j < i; j++)
                        score += overlap_area(&padded, &items[j].box) * 4.0f;
                    for (int j = 0; j < n; j++) {
                        if (j == i) continue;
                        if (rect_contains(&clear[c], items[j].dot_x, items[j].dot_y,
                                          dot_radius + 3.0f))
                            score += 600.0f;
                        if (rect_contains(&clear[c], items[j].tip_x, items[j].tip_y, 2.0f))
                            score += 150.0f;
                    }
                }
                if (score < clear_score) {
                    clear_score = score;
                    clear_box = clear[c];
                }
            }
            best_box = clear_box;
        }

        it->box             = best_box;
        it->entry->slot     = best_slot;
        it->entry->has_slot = true;
    }
}

void label_draw(const LabelItem *item,
                SDL_Renderer *renderer,
                const Aircraft *ac,
                const Config *cfg,
                float dot_radius,
                bool selected)
{
    LabelEntry *entry = item->entry;
    const SDL_FRect *box = &item->box;
    bool emergency = aircraft_is_emergency(ac);

    const Uint8 *c = emergency ? cfg->col_label_emergency : cfg->col_label;
    float fade = ac->fade_alpha;
    if (emergency && ((SDL_GetTicks() / 450) & 1))
        fade *= 0.3f;
    Uint8 alpha = (Uint8)(fade * (float)c[3]);

    entry->box   = *box;
    entry->dot_x = item->dot_x;
    entry->dot_y = item->dot_y;
    entry->shown = true;

    SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);

    const float lim = 1.0e5f;
    bool sane = fabsf(box->x) < lim && fabsf(box->y) < lim &&
                fabsf(item->dot_x) < lim && fabsf(item->dot_y) < lim;
    if (!sane) return;

    if (cfg->label_declutter) {
        float px = fminf(fmaxf(item->dot_x, box->x), box->x + box->w);
        float py = fminf(fmaxf(item->dot_y, box->y), box->y + box->h);
        float dx = px - item->dot_x, dy = py - item->dot_y;
        float len = sqrtf(dx * dx + dy * dy);
        if (len > dot_radius + 2.0f) {
            float sx = item->dot_x + dx / len * (dot_radius + 1.0f);
            float sy = item->dot_y + dy / len * (dot_radius + 1.0f);
            SDL_SetRenderDrawColor(renderer, c[0], c[1], c[2], (Uint8)(alpha * 0.8f));
            SDL_RenderLine(renderer, sx, sy, px, py);
        }
    }

    if (cfg->col_label_bg[3] > 0) {
        SDL_SetRenderDrawColor(renderer, cfg->col_label_bg[0], cfg->col_label_bg[1],
                               cfg->col_label_bg[2],
                               (Uint8)(ac->fade_alpha * (float)cfg->col_label_bg[3]));
        SDL_RenderFillRect(renderer, box);
        SDL_SetRenderDrawColor(renderer, c[0], c[1], c[2], (Uint8)(alpha / 3));
        SDL_RenderRect(renderer, box);
    }
    if (selected) {
        SDL_FRect inner = { box->x + 1.0f, box->y + 1.0f, box->w - 2.0f, box->h - 2.0f };
        SDL_SetRenderDrawColor(renderer, c[0], c[1], c[2], alpha);
        SDL_RenderRect(renderer, box);
        SDL_RenderRect(renderer, &inner);
    }

    float tx = box->x + LABEL_PAD, ty = box->y + LABEL_PAD;
    if (cfg->label_halo && cfg->col_label_bg[3] < 255) {
        const Uint8 *bg = cfg->col_background;
        TTF_SetTextColor(entry->text, bg[0], bg[1], bg[2], (Uint8)(fade * 230.0f));
        TTF_DrawRendererText(entry->text, tx - 1.0f, ty);
        TTF_DrawRendererText(entry->text, tx + 1.0f, ty);
        TTF_DrawRendererText(entry->text, tx, ty - 1.0f);
        TTF_DrawRendererText(entry->text, tx, ty + 1.0f);
    }
    TTF_SetTextColor(entry->text, c[0], c[1], c[2], alpha);
    TTF_DrawRendererText(entry->text, tx, ty);
}

bool label_hit_test(const LabelCache *cache, float x, float y, char hex_out[7])
{
    const float symbol_reach = 18.0f;
    float best = 1e30f;
    bool  found = false;

    for (int i = 0; i < AIRCRAFT_MAX; i++) {
        const LabelEntry *e = &cache->entries[i];
        if (!e->text || !e->shown) continue;

        float dx = x - e->dot_x, dy = y - e->dot_y;
        float d  = sqrtf(dx * dx + dy * dy);
        bool  hit = d <= symbol_reach || rect_contains(&e->box, x, y, 4.0f);
        if (!hit) continue;
        if (d < best) {
            best = d;
            memcpy(hex_out, e->key, 6);
            hex_out[6] = '\0';
            found = true;
        }
    }
    return found;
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
