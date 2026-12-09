// adsb-radar — SDL render pipeline: map layers, aircraft dots, trails, labels, HUD, and buttons
// Copyright (C) 2026 Mark Williams
// SPDX-License-Identifier: GPL-3.0-or-later
#define _POSIX_C_SOURCE 200809L
#include "render.h"
#include "app_state.h"
#include "gps.h"
#include <ctype.h>
#include <math.h>
#include <string.h>
#include <stdlib.h>
#include <stdio.h>
#include <time.h>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif


void draw_filled_circle(SDL_Renderer *renderer, float cx, float cy, float r)
{
    int ir = (int)(r + 0.5f);
    for (int dy = -ir; dy <= ir; dy++) {
        int half = (int)sqrtf((float)(ir * ir - dy * dy));
        SDL_RenderLine(renderer, cx - half, cy + dy, cx + half, cy + dy);
    }
}

void draw_circle_approx(SDL_Renderer *renderer,
                        float cx, float cy, float r, int segments)
{
    if (segments < 8)   segments = 8;
    if (segments > 256) segments = 256;
    SDL_FPoint pts[257];   /* max 256 segments + closing point, on the stack */
    for (int i = 0; i <= segments; i++) {
        double angle = 2.0 * M_PI * i / segments;
        pts[i].x = cx + (float)(r * cos(angle));
        pts[i].y = cy + (float)(r * sin(angle));
    }
    SDL_RenderLines(renderer, pts, segments + 1);
}

#define KM_PER_NM 1.852f

/* scale = pixels/radian of longitude (correct after projection_init fix).
   In a Mercator projection the local scale factor at centre lat is 1/cos(lat),
   so pixels per radian of true arc = scale/cos(lat).
   1 nm = π/10800 radians of arc. */
static float nm_to_pixels(const ProjectionState *p, float nm)
{
    double cos_lat = cos(p->center_lat * M_PI / 180.0);
    if (cos_lat < 1e-6) cos_lat = 1e-6;
    return (float)(nm * p->scale * M_PI / (10800.0 * cos_lat));
}

static float km_to_pixels(const ProjectionState *p, float km)
{
    return nm_to_pixels(p, km / KM_PER_NM);
}

/* Draw a short text label using a transient TTF_Text. */
static void draw_text(AppState *app, const char *str,
                      float x, float y,
                      Uint8 r, Uint8 g, Uint8 b, Uint8 a)
{
    TTF_Text *t = TTF_CreateText(app->text_engine, app->font, str, 0);
    if (!t) return;
    TTF_SetTextColor(t, r, g, b, a);
    TTF_DrawRendererText(t, x, y);
    TTF_DestroyText(t);
}

static void draw_text_f(AppState *app, TTF_Font *font, const char *str,
                        float x, float y,
                        Uint8 r, Uint8 g, Uint8 b, Uint8 a)
{
    TTF_Text *t = TTF_CreateText(app->text_engine, font, str, 0);
    if (!t) return;
    TTF_SetTextColor(t, r, g, b, a);
    TTF_DrawRendererText(t, x, y);
    TTF_DestroyText(t);
}

static void draw_crosshair(AppState *app)
{
    float cx = (float)(app->proj.screen_w / 2);
    float cy = (float)(app->proj.screen_h / 2);
    const Uint8 *rc = app->config.col_range_circle;

    SDL_SetRenderDrawBlendMode(app->renderer, SDL_BLENDMODE_BLEND);
    /* Slightly brighter than range circle colour */
    Uint8 r = (Uint8)SDL_min(255, (int)rc[0] + 80);
    Uint8 g = (Uint8)SDL_min(255, (int)rc[1] + 80);
    Uint8 b = (Uint8)SDL_min(255, (int)rc[2] + 80);
    SDL_SetRenderDrawColor(app->renderer, r, g, b, 220);

    const float arm = 20.0f, gap = 6.0f;
    SDL_RenderLine(app->renderer, cx - arm, cy, cx - gap, cy);
    SDL_RenderLine(app->renderer, cx + gap, cy, cx + arm, cy);
    SDL_RenderLine(app->renderer, cx, cy - arm, cx, cy - gap);
    SDL_RenderLine(app->renderer, cx, cy + gap, cx, cy + arm);
}

/* Map altitude (feet) to an RGB colour.
   Gradient: red (0 m) → green (~5000 m) → blue (~10000 m) → purple (15000 m).
   Uses HSV with hue sweeping 0°→270° across [0, 15000 m]. */
static void altitude_color(float alt_ft, Uint8 *r, Uint8 *g, Uint8 *b)
{
    if (f_isnan(alt_ft)) { *r = 0; *g = 220; *b = 0; return; }   /* default green */

    float alt_m = alt_ft * 0.3048f;
    float t = alt_m / 15000.0f;
    if (t < 0.0f) t = 0.0f;
    if (t > 1.0f) t = 1.0f;

    float hue = t * 270.0f;          /* 0 = red, 120 = green, 240 = blue, 270 = purple */
    float h   = hue / 60.0f;
    int   i   = (int)h;
    float f   = h - (float)i;
    float q   = 1.0f - f;            /* S=1, V=1 → p=0 */

    float rv, gv, bv;
    switch (i) {
    case 0:  rv=1; gv=f; bv=0; break;
    case 1:  rv=q; gv=1; bv=0; break;
    case 2:  rv=0; gv=1; bv=f; break;
    case 3:  rv=0; gv=q; bv=1; break;
    default: rv=f; gv=0; bv=1; break;   /* covers case 4 (blue→purple) */
    }
    *r = (Uint8)(rv * 255.0f);
    *g = (Uint8)(gv * 255.0f);
    *b = (Uint8)(bv * 255.0f);
}

/* Colour for an aircraft symbol or trail point: altitude gradient, or the
   label colour like a real scope. */
static void track_color(const Config *cfg, float alt_ft, Uint8 *r, Uint8 *g, Uint8 *b)
{
    if (cfg->altitude_color) {
        altitude_color(alt_ft, r, g, b);
    } else {
        *r = cfg->col_label[0];
        *g = cfg->col_label[1];
        *b = cfg->col_label[2];
    }
}

/* Aircraft symbol: filled square or circle, plus a bracket when selected. */
static void draw_symbol(SDL_Renderer *renderer, const Config *cfg,
                        float x, float y, bool selected)
{
    const float r = cfg->aircraft_dot_radius;
    if (cfg->dot_square) {
        SDL_FRect sq = { floorf(x - r), floorf(y - r), 2.0f * r, 2.0f * r };
        SDL_RenderFillRect(renderer, &sq);
    } else {
        draw_filled_circle(renderer, x, y, r);
    }
    if (selected) {
        const float b = r + 5.0f, arm = 4.0f;
        const float x0 = floorf(x - b), x1 = floorf(x + b);
        const float y0 = floorf(y - b), y1 = floorf(y + b);
        SDL_RenderLine(renderer, x0, y0, x0 + arm, y0); SDL_RenderLine(renderer, x0, y0, x0, y0 + arm);
        SDL_RenderLine(renderer, x1, y0, x1 - arm, y0); SDL_RenderLine(renderer, x1, y0, x1, y0 + arm);
        SDL_RenderLine(renderer, x0, y1, x0 + arm, y1); SDL_RenderLine(renderer, x0, y1, x0, y1 - arm);
        SDL_RenderLine(renderer, x1, y1, x1 - arm, y1); SDL_RenderLine(renderer, x1, y1, x1, y1 - arm);
    }
}

static void draw_range_circles(AppState *app)
{
    float cx = (float)(app->proj.screen_w / 2);
    float cy = (float)(app->proj.screen_h / 2);
    const Config *cfg = &app->config;
    bool  metric      = cfg->units_metric;

    SDL_SetRenderDrawColor(app->renderer,
                           cfg->col_range_circle[0],
                           cfg->col_range_circle[1],
                           cfg->col_range_circle[2],
                           cfg->col_range_circle[3]);
    SDL_SetRenderDrawBlendMode(app->renderer, SDL_BLENDMODE_BLEND);

    /* ── Dynamic ring spacing ───────────────────────────────────────
       Pick the smallest "nice" interval that spaces rings ~150 px apart. */
    static const float nm_nice[] = {
        0.5f, 1.0f, 2.0f, 5.0f, 10.0f, 20.0f, 50.0f,
        100.0f, 200.0f, 500.0f, 1000.0f
    };
    static const float km_nice[] = {
        1.0f, 2.0f, 5.0f, 10.0f, 20.0f, 50.0f,
        100.0f, 200.0f, 500.0f, 1000.0f, 2000.0f
    };
    const float *nice      = metric ? km_nice : nm_nice;
    const int    nice_n    = metric ? 11 : 11;
    const char  *unit_str  = metric ? "km" : "nm";

    /* Pixels per one display unit (km or nm) */
    float px_per_unit = metric ? km_to_pixels(&app->proj, 1.0f)
                                : nm_to_pixels(&app->proj, 1.0f);

    float ideal = 150.0f / (px_per_unit > 0.001f ? px_per_unit : 0.001f);
    float interval = nice[nice_n - 1];
    for (int i = 0; i < nice_n; i++) {
        if (nice[i] >= ideal) { interval = nice[i]; break; }
    }

    /* Draw up to 5 rings */
    Uint8 lr = (Uint8)SDL_min(255, (int)cfg->col_range_circle[0] + 60);
    Uint8 lg = (Uint8)SDL_min(255, (int)cfg->col_range_circle[1] + 60);
    Uint8 lb = (Uint8)SDL_min(255, (int)cfg->col_range_circle[2] + 60);

    for (int i = 1; i <= 5; i++) {
        float dist = interval * (float)i;
        float r_px = metric ? km_to_pixels(&app->proj, dist)
                             : nm_to_pixels(&app->proj, dist);

        if (r_px < 20.0f) continue;
        if (r_px > (float)app->proj.screen_w * 2.0f) break;

        draw_circle_approx(app->renderer, cx, cy, r_px, 128);

        /* Distance label — integer if >= 2 units, one decimal below */
        char lbl[24];
        if (dist < 2.0f)
            snprintf(lbl, sizeof(lbl), "%.1f%s", dist, unit_str);
        else
            snprintf(lbl, sizeof(lbl), "%d%s", (int)dist, unit_str);

        /* Place label at top of circle, shifted slightly right */
        float ly = cy - r_px - 16.0f;
        if (ly < 4.0f) ly = cy - r_px + 4.0f;   /* flip below if off-screen */
        draw_text(app, lbl, cx + 4.0f, ly, lr, lg, lb, 220);
    }
}

/* Equirectangular distance between two lat/lon points in km.
   Accurate to ~0.5% for ranges up to 500 km — sufficient for display. */
static double dist_km(double lat1, double lon1, double lat2, double lon2)
{
    double dlat = lat2 - lat1;
    double dlon = (lon2 - lon1) * cos((lat1 + lat2) * 0.5 * M_PI / 180.0);
    return sqrt(dlat * dlat + dlon * dlon) * 111.195;
}

/* Geographic reference point for max-range: GPS fix if enabled, else INI centre. */
static void max_range_ref(AppState *app, double *lat, double *lon)
{
    *lat = app->config.center_lat;
    *lon = app->config.center_lon;
    if (app->config.gps_enabled) {
        SDL_LockMutex(app->gps.gps_mutex);
        if (app->gps.fix_status == GPS_STATUS_FIX) {
            *lat = app->gps.lat;
            *lon = app->gps.lon;
        }
        SDL_UnlockMutex(app->gps.gps_mutex);
    }
}

/* Distance in km from (ref_lat, ref_lon) to the farthest viewport corner.
   When max_range_km exceeds this, the circle completely surrounds the viewport. */
static double max_viewport_km(AppState *app, double ref_lat, double ref_lon)
{
    float sw = (float)app->proj.screen_w;
    float sh = (float)app->proj.screen_h;
    float cx[4] = { 0,  sw, 0,  sw };
    float cy[4] = { 0,  0,  sh, sh };
    double best = 0.0;
    for (int i = 0; i < 4; i++) {
        double lat, lon;
        screen_to_geo(&app->proj, cx[i], cy[i], &lat, &lon);
        double d = dist_km(ref_lat, ref_lon, lat, lon);
        if (d > best) best = d;
    }
    return best;
}

/* Convert km to screen pixels at the given latitude. */
static float km_to_px_at(const ProjectionState *p, double km, double lat)
{
    double cos_lat = cos(lat * M_PI / 180.0);
    if (cos_lat < 1e-6) cos_lat = 1e-6;
    return (float)(km / KM_PER_NM * p->scale * M_PI / (10800.0 * cos_lat));
}

static void draw_max_range_fill(AppState *app)
{
    if (!app->config.max_range_circle || !app->config.max_range_fill
        || app->max_range_km <= 0.0) return;

    double ref_lat, ref_lon;
    max_range_ref(app, &ref_lat, &ref_lon);

    float r_px = km_to_px_at(&app->proj, app->max_range_km, ref_lat);
    if (r_px < 2.0f) return;

    float rx = (float)(app->proj.screen_w / 2);
    float ry = (float)(app->proj.screen_h / 2);
    geo_to_screen(&app->proj, ref_lat, ref_lon, &rx, &ry);

    const Uint8 *c = app->config.col_max_range_fill;
    SDL_SetRenderDrawColor(app->renderer, c[0], c[1], c[2], c[3]);
    SDL_SetRenderDrawBlendMode(app->renderer, SDL_BLENDMODE_BLEND);

    if (app->max_range_km >= max_viewport_km(app, ref_lat, ref_lon)) {
        /* Circle surrounds the entire viewport: fill the screen. */
        SDL_FRect full = { 0, 0, (float)app->proj.screen_w, (float)app->proj.screen_h };
        SDL_RenderFillRect(app->renderer, &full);
    } else {
        draw_filled_circle(app->renderer, rx, ry, r_px);
    }
}

static void draw_max_range_circle(AppState *app)
{
    if (!app->config.max_range_circle || app->max_range_km <= 0.0) return;

    double ref_lat, ref_lon;
    max_range_ref(app, &ref_lat, &ref_lon);

    float r_px = km_to_px_at(&app->proj, app->max_range_km, ref_lat);
    if (r_px < 2.0f) return;

    float rx = (float)(app->proj.screen_w / 2);
    float ry = (float)(app->proj.screen_h / 2);
    geo_to_screen(&app->proj, ref_lat, ref_lon, &rx, &ry);

    const Uint8 *c = app->config.col_max_range;
    SDL_SetRenderDrawColor(app->renderer, c[0], c[1], c[2], c[3]);
    SDL_SetRenderDrawBlendMode(app->renderer, SDL_BLENDMODE_BLEND);

    /* Only draw if the circle doesn't completely surround the viewport —
       when it does, SDL's line clipper rejects every polygon segment. */
    if (app->max_range_km < max_viewport_km(app, ref_lat, ref_lon))
        draw_circle_approx(app->renderer, rx, ry, r_px, 128);
}

/* Bearing sector (0..COVERAGE_BINS-1) of a point as seen from the reference. */
static int coverage_bin(double ref_lat, double ref_lon, double lat, double lon)
{
    double north = lat - ref_lat;
    double east  = (lon - ref_lon) * cos((ref_lat + lat) * 0.5 * M_PI / 180.0);
    double brg   = atan2(east, north);
    if (brg < 0.0) brg += 2.0 * M_PI;
    int bin = (int)(brg * COVERAGE_BINS / (2.0 * M_PI));
    return bin >= COVERAGE_BINS ? COVERAGE_BINS - 1 : bin;
}

/* Polar bar chart of the farthest aircraft seen in each bearing sector. */
#define COVERAGE_ARC_STEPS 3

static void draw_coverage_polygon(AppState *app)
{
    if (!app->show_coverage) return;

    double ref_lat, ref_lon;
    max_range_ref(app, &ref_lat, &ref_lon);

    float cx, cy;
    if (!geo_to_screen(&app->proj, ref_lat, ref_lon, &cx, &cy)) return;

    const float px_per_km = km_to_px_at(&app->proj, 1.0, ref_lat);
    const float step = (float)(2.0 * M_PI / (COVERAGE_BINS * COVERAGE_ARC_STEPS));

    const Uint8 *f = app->config.col_coverage_fill;
    SDL_FColor fill = { f[0] / 255.0f, f[1] / 255.0f, f[2] / 255.0f, f[3] / 255.0f };
    SDL_Vertex verts[COVERAGE_BINS * COVERAGE_ARC_STEPS * 3];
    int nv = 0;
    SDL_SetRenderDrawBlendMode(app->renderer, SDL_BLENDMODE_BLEND);

    for (int i = 0; i < COVERAGE_BINS; i++) {
        float r = (float)app->bearing_range_km[i] * px_per_km;
        if (!(r > 0.0f)) continue;
        SDL_FPoint prev = { 0, 0 };
        for (int s = 0; s <= COVERAGE_ARC_STEPS; s++) {
            float a = (float)(i * COVERAGE_ARC_STEPS + s) * step;
            SDL_FPoint p = { cx + r * sinf(a), cy - r * cosf(a) };
            if (s > 0) {
                verts[nv++] = (SDL_Vertex){ { cx, cy }, fill, { 0, 0 } };
                verts[nv++] = (SDL_Vertex){ prev,       fill, { 0, 0 } };
                verts[nv++] = (SDL_Vertex){ p,          fill, { 0, 0 } };
            }
            prev = p;
        }
    }
    if (nv > 0) SDL_RenderGeometry(app->renderer, NULL, verts, nv, NULL, 0);
}

void render_reset_coverage(AppState *app)
{
    app->max_range_km = 0.0;
    memset(app->bearing_range_km, 0, sizeof(app->bearing_range_km));
}

/* Radar-style history: one small square per trail_interval_seconds, brightest
   and largest for the newest, fading with age.  Points are bucketed on absolute
   time so the dots stay put instead of sliding as the clock advances. */
static void draw_trail_radar(AppState *app, const Aircraft *ac, const TrailBuffer *tb,
                             bool ac_inactive, Uint64 now_ms)
{
    const float trail_s = app->config.trail_seconds;
    const Uint64 interval_ms = (Uint64)(fmaxf(app->config.trail_interval_seconds, 0.5f) * 1000.0f);

    float cur_x, cur_y;
    bool have_cur = geo_to_screen(&app->proj, ac->lat, ac->lon, &cur_x, &cur_y);
    const float min_gap = app->config.aircraft_dot_radius + 3.0f;

    Uint64 last_bucket = (Uint64)-1;
    for (int j = 0; j < tb->count; j++) {
        int idx = (tb->head - tb->count + j + MAX_TRAIL_POINTS) % MAX_TRAIL_POINTS;
        const TrailPoint *tp = &tb->pts[idx];

        float age_s = (float)(now_ms - tp->ts_ms) / 1000.0f;
        if (age_s > trail_s) continue;

        Uint64 bucket = tp->ts_ms / interval_ms;
        if (bucket == last_bucket) continue;
        last_bucket = bucket;

        float sx, sy;
        if (!geo_to_screen(&app->proj, tp->lat, tp->lon, &sx, &sy)) continue;
        if (have_cur && fabsf(sx - cur_x) < min_gap && fabsf(sy - cur_y) < min_gap) continue;

        float t = 1.0f - age_s / trail_s;
        Uint8 r, g, b;
        if (ac_inactive) {
            r = app->config.col_inactive[0];
            g = app->config.col_inactive[1];
            b = app->config.col_inactive[2];
        } else {
            track_color(&app->config, tp->alt_baro, &r, &g, &b);
        }
        SDL_SetRenderDrawColor(app->renderer, r, g, b, (Uint8)(60.0f + 195.0f * t));

        float size = 2.0f + 2.0f * t;
        SDL_FRect dot = { floorf(sx - size * 0.5f), floorf(sy - size * 0.5f), size, size };
        SDL_RenderFillRect(app->renderer, &dot);
    }
}

static void draw_trails(AppState *app)
{
    const float trail_s = app->config.trail_seconds;
    if (trail_s <= 0.0f || !app->aircraft_list.trails) return;

    Uint64 now_ms = SDL_GetTicks();
    SDL_SetRenderDrawBlendMode(app->renderer, SDL_BLENDMODE_BLEND);

    SDL_LockMutex(app->aircraft_list.mutex);

    for (int ai = 0; ai < AIRCRAFT_MAX; ai++) {
        const Aircraft *ac = &app->aircraft_list.entries[ai];
        if (!ac->active || !ac->has_position) continue;

        const TrailBuffer *tb = &app->aircraft_list.trails[ai];
        if (tb->count < 2) continue;

        bool ac_inactive = ((float)(now_ms - ac->last_updated_ms) / 1000.0f)
                           >= app->config.inactive_seconds;

        if (app->config.trail_radar) {
            draw_trail_radar(app, ac, tb, ac_inactive, now_ms);
            continue;
        }

        float prev_sx = 0.0f, prev_sy = 0.0f;
        bool  have_prev = false;

        for (int j = 0; j < tb->count; j++) {
            int idx = (tb->head - tb->count + j + MAX_TRAIL_POINTS) % MAX_TRAIL_POINTS;
            const TrailPoint *tp = &tb->pts[idx];

            float age_s = (float)(now_ms - tp->ts_ms) / 1000.0f;
            if (age_s > trail_s) { have_prev = false; continue; }

            float sx, sy;
            if (!geo_to_screen(&app->proj, tp->lat, tp->lon, &sx, &sy)) {
                have_prev = false;
                continue;
            }

            if (have_prev) {
                /* Fade: newest segment = 60% opacity, oldest = 0% */
                float t     = 1.0f - (age_s / trail_s);
                Uint8 alpha = (Uint8)(t * 155.0f);

                Uint8 r, g, b;
                if (ac_inactive) {
                    r = app->config.col_inactive[0];
                    g = app->config.col_inactive[1];
                    b = app->config.col_inactive[2];
                } else {
                    track_color(&app->config, tp->alt_baro, &r, &g, &b);
                }
                SDL_SetRenderDrawColor(app->renderer, r, g, b, alpha);

                float dx  = sx - prev_sx, dy = sy - prev_sy;
                float len = sqrtf(dx * dx + dy * dy);
                if (app->config.trail_solid) {
                    SDL_RenderLine(app->renderer, prev_sx, prev_sy, sx, sy);
                } else if (len >= 1.0f) {
                    /* Dotted segment: one point every 5 px (20% duty) */
                    float inv = 1.0f / len;
                    float nx  = dx * inv, ny = dy * inv;
                    SDL_FPoint pts[96];
                    int n = 0;
                    for (float d = 0.0f; d <= len && n < 96; d += 5.0f)
                        pts[n++] = (SDL_FPoint){ prev_sx + nx * d, prev_sy + ny * d };
                    if (n > 0)
                        SDL_RenderPoints(app->renderer, pts, n);
                }
            }

            prev_sx = sx; prev_sy = sy;
            have_prev = true;
        }
    }

    SDL_UnlockMutex(app->aircraft_list.mutex);
}

static void draw_map_layer(SDL_Renderer *renderer,
                            TTF_TextEngine *engine,
                            const MapGeometry *geo,
                            const MapLayerConfig *lc,
                            const Uint8 color[4],
                            TTF_Font *name_font)
{
    SDL_SetRenderDrawColor(renderer, color[0], color[1], color[2], color[3]);
    SDL_SetRenderDrawBlendMode(renderer,
                               color[3] < 255 ? SDL_BLENDMODE_BLEND
                                              : SDL_BLENDMODE_NONE);

    /* Reusable point buffer — grows to the largest polyline seen, never shrinks.
       Avoids per-polyline malloc in the hot render path. */
    static SDL_FPoint *pt_buf     = NULL;
    static int         pt_buf_cap = 0;

    for (int i = 0; i < geo->nlines; i++) {
        const Polyline *pl = &geo->lines[i];
        if (pl->npoints < 2) continue;

        if (pl->npoints > pt_buf_cap) {
            SDL_FPoint *tmp = realloc(pt_buf,
                                      (size_t)pl->npoints * sizeof(SDL_FPoint));
            if (!tmp) continue;
            pt_buf     = tmp;
            pt_buf_cap = pl->npoints;
        }

        int seg_start = 0;
        for (int j = 0; j <= pl->npoints; j++) {
            bool end      = (j == pl->npoints);
            bool sentinel = (!end && (pl->xs[j] < -9000.0f || pl->ys[j] < -9000.0f));

            if (!end && !sentinel) {
                pt_buf[j - seg_start].x = pl->xs[j];
                pt_buf[j - seg_start].y = pl->ys[j];
            }
            if ((end || sentinel) && j - seg_start >= 2)
                SDL_RenderLines(renderer, pt_buf, j - seg_start);
            if (sentinel)
                seg_start = j + 1;
        }

        /* Draw line name at first on-screen point */
        if (name_font && geo->line_names && geo->line_names[i]) {
            for (int j = 0; j < pl->npoints; j++) {
                if (pl->xs[j] >= -9000.0f) {
                    float th = (float)TTF_GetFontHeight(name_font);
                    TTF_Text *t = TTF_CreateText(engine, name_font,
                                                 geo->line_names[i], 0);
                    if (t) {
                        TTF_SetTextColor(t, color[0], color[1], color[2], color[3]);
                        TTF_DrawRendererText(t, pl->xs[j] + 3.0f,
                                                pl->ys[j] - th * 0.5f);
                        TTF_DestroyText(t);
                    }
                    break;
                }
            }
        }
    }

    float radius = lc->point_radius > 0.0f ? lc->point_radius : 3.0f;
    float name_half_h = name_font ? (float)TTF_GetFontHeight(name_font) * 0.5f : 0.0f;

    for (int i = 0; i < geo->npts; i++) {
        if (geo->pt_xs[i] < -9000.0f) continue;
        if (lc->point_ring)
            draw_circle_approx(renderer, geo->pt_xs[i], geo->pt_ys[i], radius, 16);
        else
            draw_filled_circle(renderer, geo->pt_xs[i], geo->pt_ys[i], radius);
        if (name_font && geo->pt_names && geo->pt_names[i]) {
            TTF_Text *t = TTF_CreateText(engine, name_font, geo->pt_names[i], 0);
            if (t) {
                TTF_SetTextColor(t, color[0], color[1], color[2], color[3]);
                TTF_DrawRendererText(t, geo->pt_xs[i] + radius + 2.0f,
                                        geo->pt_ys[i] - name_half_h);
                TTF_DestroyText(t);
            }
        }
    }
}

static void draw_map(AppState *app)
{
    if (app->map_layer_count == 0) return;
    const Config *cfg = &app->config;

    for (int li = 0; li < app->map_layer_count; li++) {
        const MapGeometry    *geo = app->map_layers[li];
        const MapLayerConfig *lc  = &cfg->map_layers[li];
        const Uint8 *col       = lc->has_color ? lc->color : cfg->col_map;
        TTF_Font    *name_font = app->map_layer_fonts[li];

        /* Suppress names when too many would be visible at once */
        if (name_font && lc->max_names > 0) {
            float sw = (float)app->proj.screen_w;
            float sh = (float)app->proj.screen_h;
            int count = 0;
            for (int i = 0; i < geo->npts && count <= lc->max_names; i++) {
                if (geo->pt_names && geo->pt_names[i] &&
                    geo->pt_xs[i] >= 0.0f && geo->pt_xs[i] <= sw &&
                    geo->pt_ys[i] >= 0.0f && geo->pt_ys[i] <= sh)
                    count++;
            }
            for (int i = 0; i < geo->nlines && count <= lc->max_names; i++) {
                if (!geo->line_names || !geo->line_names[i]) continue;
                const Polyline *pl = &geo->lines[i];
                for (int j = 0; j < pl->npoints; j++) {
                    if (pl->xs[j] >= 0.0f && pl->xs[j] <= sw &&
                        pl->ys[j] >= 0.0f && pl->ys[j] <= sh) {
                        count++;
                        break;
                    }
                }
            }
            if (count > lc->max_names)
                name_font = NULL;
        }

        draw_map_layer(app->renderer, app->text_engine, geo, lc, col, name_font);
    }
}

void render_zoom_button_rects(int screen_w, int screen_h,
                               SDL_FRect *btn_in, SDL_FRect *btn_out)
{
    float x = (float)screen_w - BTN_MARGIN - BTN_SZ;
    float y = (float)screen_h - BTN_MARGIN - BTN_SZ * 2.0f - BTN_GAP;
    *btn_in  = (SDL_FRect){ x, y,                      BTN_SZ, BTN_SZ };
    *btn_out = (SDL_FRect){ x, y + BTN_SZ + BTN_GAP,   BTN_SZ, BTN_SZ };
}

void render_home_button_rect(int screen_w, int screen_h, SDL_FRect *out)
{
    out->x = (float)screen_w - BTN_MARGIN - BTN_SZ;
    out->y = (float)screen_h - BTN_MARGIN - BTN_SZ * 3.0f - BTN_GAP * 2.0f;
    out->w = BTN_SZ;
    out->h = BTN_SZ;
}

void render_gps_lock_button_rect(int screen_w, int screen_h, SDL_FRect *out)
{
    out->x = (float)screen_w - BTN_MARGIN - BTN_SZ;
    out->y = (float)screen_h - BTN_MARGIN - BTN_SZ * 4.0f - BTN_GAP * 3.0f;
    out->w = BTN_SZ;
    out->h = BTN_SZ;
}

void render_list_toggle_rect(int screen_w, SDL_FRect *out)
{
    out->x = (float)screen_w - BTN_MARGIN - BTN_SZ;
    out->y = BTN_MARGIN;
    out->w = BTN_SZ;
    out->h = BTN_SZ;
}

void render_clock_toggle_rect(AppState *app, SDL_FRect *out)
{
    const float x = 6.0f, y = 4.0f;
    if (app->clock_mode == CLOCK_MODE_FACE) {
        *out = (SDL_FRect){ x, y, 192.0f, 194.0f };
        return;
    }

    int text_w = 0, text_h = 0;
    TTF_GetStringSize(app->clock_font, "00:00:00", 0, &text_w, &text_h);
    *out = (SDL_FRect){ x, y, (float)text_w + 24.0f,
                        (float)text_h + 40.0f };
}

void render_clock_occupied_rect(AppState *app, SDL_FRect *out)
{
    if (app->clock_mode == CLOCK_MODE_FACE) {
        /* Clock face bounds with a small breathing margin for nearby labels. */
        *out = (SDL_FRect){ 24.0f, 26.0f, 156.0f, 156.0f };
        return;
    }

    time_t now = time(NULL);
    struct tm *tm_info = localtime(&now);
    char text[16] = "00:00";
    if (tm_info) {
        if (app->clock_mode == CLOCK_MODE_SECONDS)
            strftime(text, sizeof(text), "%H:%M:%S", tm_info);
        else
            strftime(text, sizeof(text), "%H:%M", tm_info);
    }

    int text_w = 0, text_h = 0;
    TTF_GetStringSize(app->clock_font, text, 0, &text_w, &text_h);
    *out = (SDL_FRect){ 6.0f, 4.0f, (float)text_w + 12.0f,
                        (float)text_h + 12.0f };
}

void render_night_button_rect(int screen_w, int screen_h, bool exit_shown, SDL_FRect *out)
{
    (void)screen_w;
    out->x = BTN_MARGIN + (exit_shown ? BTN_SZ + BTN_GAP : 0.0f);
    out->y = (float)screen_h - BTN_MARGIN - BTN_SZ;
    out->w = BTN_SZ;
    out->h = BTN_SZ;
}

/* Slot 0 = night, 1 = coverage toggle, 2 = coverage reset, left to right. */
void render_bottom_button_rect(int slot, int screen_h, bool exit_shown, SDL_FRect *out)
{
    out->x = BTN_MARGIN + ((exit_shown ? 1.0f : 0.0f) + (float)slot) * (BTN_SZ + BTN_GAP);
    out->y = (float)screen_h - BTN_MARGIN - BTN_SZ;
    out->w = BTN_SZ;
    out->h = BTN_SZ;
}

void render_exit_button_rect(int screen_w, int screen_h, SDL_FRect *out)
{
    (void)screen_w;
    out->x = BTN_MARGIN;
    out->y = (float)screen_h - BTN_MARGIN - BTN_SZ;
    out->w = BTN_SZ;
    out->h = BTN_SZ;
}

static void draw_button(AppState *app, const SDL_FRect *r, const char *label)
{
    SDL_SetRenderDrawColor(app->renderer, 20, 40, 20, 200);
    SDL_RenderFillRect(app->renderer, r);
    SDL_SetRenderDrawColor(app->renderer, 0, 180, 80, 220);
    SDL_RenderRect(app->renderer, r);
    int tw = 0, th = 0;
    TTF_GetStringSize(app->font, label, 0, &tw, &th);
    float lx = r->x + (r->w - (float)tw) * 0.5f;
    float ly = r->y + (r->h - (float)th) * 0.5f;
    draw_text(app, label, lx, ly, 0, 220, 100, 255);
}

static void draw_nav_buttons(AppState *app)
{
    SDL_SetRenderDrawBlendMode(app->renderer, SDL_BLENDMODE_BLEND);

    if (app->config.show_exit_button) {
        SDL_FRect ex;
        render_exit_button_rect(app->proj.screen_w, app->proj.screen_h, &ex);
        SDL_SetRenderDrawColor(app->renderer, 60, 10, 10, 200);
        SDL_RenderFillRect(app->renderer, &ex);
        SDL_SetRenderDrawColor(app->renderer, 200, 40, 40, 220);
        SDL_RenderRect(app->renderer, &ex);
        int etw = 0, eth = 0;
        TTF_GetStringSize(app->font, "EXIT", 0, &etw, &eth);
        float lx = ex.x + (ex.w - (float)etw) * 0.5f;
        float ly = ex.y + (ex.h - (float)eth) * 0.5f;
        draw_text(app, "EXIT", lx, ly, 220, 60, 60, 255);
    }

    if (!app->config.show_buttons) return;

    int sw = app->proj.screen_w, sh = app->proj.screen_h;

    SDL_FRect btn_in, btn_out;
    render_zoom_button_rects(sw, sh, &btn_in, &btn_out);
    draw_button(app, &btn_in,  "+");
    draw_button(app, &btn_out, "\xe2\x80\x93");  /* en-dash − */

    SDL_FRect night;
    render_night_button_rect(sw, sh, app->config.show_exit_button, &night);
    draw_button(app, &night, app->night_mode ? "DAY" : "NGT");

    if (app->config.coverage_buttons) {
        SDL_FRect cov, rst;
        render_bottom_button_rect(1, sh, app->config.show_exit_button, &cov);
        render_bottom_button_rect(2, sh, app->config.show_exit_button, &rst);
        draw_button(app, &cov, "COV");
        if (app->show_coverage) {
            SDL_FRect inner = { cov.x + 3, cov.y + 3, cov.w - 6, cov.h - 6 };
            SDL_SetRenderDrawColor(app->renderer, 80, 200, 255, 220);
            SDL_RenderRect(app->renderer, &inner);
        }
        draw_button(app, &rst, "RST");
    }

    SDL_FRect home;
    render_home_button_rect(sw, sh, &home);
    draw_button(app, &home, "CTR");

    if (app->config.gps_enabled) {
        SDL_FRect gps_r;
        render_gps_lock_button_rect(sw, sh, &gps_r);

        GPSFixStatus fix;
        SDL_LockMutex(app->gps.gps_mutex);
        fix = app->gps.fix_status;
        SDL_UnlockMutex(app->gps.gps_mutex);

        if (app->gps.lock_enabled && fix == GPS_STATUS_FIX)
            SDL_SetRenderDrawColor(app->renderer, 0, 60, 0, 200);
        else if (app->gps.lock_enabled)
            SDL_SetRenderDrawColor(app->renderer, 60, 50, 0, 200);
        else
            SDL_SetRenderDrawColor(app->renderer, 20, 20, 40, 200);
        SDL_RenderFillRect(app->renderer, &gps_r);
        SDL_SetRenderDrawColor(app->renderer, 180, 180, 0, 220);
        SDL_RenderRect(app->renderer, &gps_r);

        float lx = gps_r.x + gps_r.w * 0.5f - 12.0f;
        float ly = gps_r.y + gps_r.h * 0.5f - 10.0f;
        draw_text(app, "GPS", lx, ly, 220, 220, 0, 255);
    }
}

static void draw_list_toggle(AppState *app)
{
    if (!app->config.show_aircraft_list_button) return;

    SDL_SetRenderDrawBlendMode(app->renderer, SDL_BLENDMODE_BLEND);
    SDL_FRect r;
    render_list_toggle_rect(app->proj.screen_w, &r);

    SDL_SetRenderDrawColor(app->renderer, 20, 40, 20, 200);
    SDL_RenderFillRect(app->renderer, &r);
    SDL_SetRenderDrawColor(app->renderer, 0, 180, 80, 220);
    SDL_RenderRect(app->renderer, &r);

    const char *lbl = app->ac_list_open ? "X" : "AC";
    int tw = 0, th = 0;
    TTF_GetStringSize(app->font, lbl, 0, &tw, &th);
    float lx = r.x + (r.w - (float)tw) * 0.5f;
    float ly = r.y + (r.h - (float)th) * 0.5f;
    draw_text(app, lbl, lx, ly, 0, 220, 100, 255);
}

static int cmp_ac_time(const void *a, const void *b)
{
    Uint64 ta = ((const Aircraft *)a)->last_updated_ms;
    Uint64 tb = ((const Aircraft *)b)->last_updated_ms;
    return (ta > tb) ? -1 : (ta < tb) ? 1 : 0;
}

static void draw_aircraft_list(AppState *app, Aircraft *snap, int count)
{
    if (!app->ac_list_open) {
        draw_list_toggle(app);
        return;
    }

    /* Sort most-recently-updated first */
    qsort(snap, count, sizeof(Aircraft), cmp_ac_time);

    const float PTOP   = BTN_MARGIN + BTN_SZ + BTN_GAP;
    float max_ph = (float)app->proj.screen_h;
    float line_h = app->config.font_size_pt * 1.75f;
    bool  metric = app->config.units_metric;
    const float PAD = 6.0f;
    const bool show_rssi = app->config.show_rssi_column;

    /* Derive column widths from actual font metrics so they scale with font size
       and DPI.  char_w is an average for DejaVuSans; numeric columns are sized to
       their widest realistic value ("10000m" / "1000kt") measured directly. */
    TTF_Font *lf = app->list_font;
    int fh = TTF_GetFontHeight(lf);
    float char_w  = (float)fh * 0.58f;
    float col_gap = (float)fh * 0.35f;

    /* Callsign: up to 8 chars (ICAO hex is 6, IATA callsign up to 8) */
    float col_call = char_w * 8.0f;

    /* Altitude / speed / RSSI: measure representative wide strings */
    int alt_tw = 0, spd_tw = 0, rssi_tw = 0;
    TTF_GetStringSize(lf, metric ? "10000m"  : "39000", 0, &alt_tw,  NULL);
    TTF_GetStringSize(lf, metric ? "1000km/h" : "999kt", 0, &spd_tw,  NULL);
    if (show_rssi) TTF_GetStringSize(lf, "-50dB", 0, &rssi_tw, NULL);
    float col_alt  = (float)alt_tw;
    float col_spd  = (float)spd_tw;
    float col_rssi = (float)rssi_tw;

    float PW = PAD + col_call + col_gap + col_alt + col_gap + col_spd + PAD;
    if (show_rssi) PW += col_gap + col_rssi;
    float px = (float)app->proj.screen_w - PW;

    /* Column X positions */
    float x_call = px + PAD;
    float x_alt  = x_call + col_call + col_gap;
    float x_spd  = x_alt  + col_alt  + col_gap;
    float x_rssi = x_spd  + col_spd  + col_gap;

    float panel_h = PAD + line_h * (float)(count + 1) + PAD;
    if (panel_h > max_ph - PTOP) panel_h = max_ph - PTOP;

    SDL_SetRenderDrawBlendMode(app->renderer, SDL_BLENDMODE_BLEND);

    SDL_SetRenderDrawColor(app->renderer, 5, 10, 18, 215);
    SDL_FRect panel = { px, PTOP, PW, panel_h };
    SDL_RenderFillRect(app->renderer, &panel);
    SDL_SetRenderDrawColor(app->renderer, 0, 100, 60, 180);
    SDL_RenderRect(app->renderer, &panel);

    float ty = PTOP + PAD;

    /* Header — numeric headers right-aligned to match data columns */
    draw_text_f(app, lf, "Call", x_call, ty, 60, 160, 80, 255);
    int hw = 0;
    TTF_GetStringSize(lf, "Alt", 0, &hw, NULL);
    draw_text_f(app, lf, "Alt", x_alt + col_alt - (float)hw, ty, 60, 160, 80, 255);
    TTF_GetStringSize(lf, "Spd", 0, &hw, NULL);
    draw_text_f(app, lf, "Spd", x_spd + col_spd - (float)hw, ty, 60, 160, 80, 255);
    if (show_rssi) {
        TTF_GetStringSize(lf, "RSSI", 0, &hw, NULL);
        draw_text_f(app, lf, "RSSI", x_rssi + col_rssi - (float)hw, ty, 60, 160, 80, 255);
    }
    ty += line_h;
    SDL_SetRenderDrawColor(app->renderer, 0, 100, 60, 120);
    SDL_RenderLine(app->renderer, px + 2, ty - 2.0f, px + PW - 2, ty - 2.0f);

    for (int i = 0; i < count && ty + line_h <= PTOP + panel_h - 4.0f; i++) {
        const Aircraft *ac = &snap[i];
        const char *id = ac->flight[0] ? ac->flight : ac->hex;

        char alt_s[12] = "---";
        if (!f_isnan(ac->alt_baro) && ac->alt_baro > -2000.0f) {
            if (metric) snprintf(alt_s, sizeof(alt_s), "%dm",   (int)(ac->alt_baro * 0.3048f));
            else        snprintf(alt_s, sizeof(alt_s), "%d",    (int)ac->alt_baro);
        }
        char spd_s[12] = "---";
        if (ac->gs >= 0.0f) {
            if (metric) snprintf(spd_s, sizeof(spd_s), "%dkm/h", (int)(ac->gs * 1.852f));
            else        snprintf(spd_s, sizeof(spd_s), "%dkt",   (int)ac->gs);
        }
        char rssi_s[10] = "---";
        if (!f_isnan(ac->rssi))
            snprintf(rssi_s, sizeof(rssi_s), "%ddB", (int)ac->rssi);

        Uint8 a = (Uint8)SDL_max(80, (int)(ac->fade_alpha * 220.0f));

        /* Callsign: left-aligned */
        draw_text_f(app, lf, id, x_call, ty, 180, 220, 180, a);

        /* Altitude, speed, RSSI: right-aligned within their columns */
        int tw = 0;
        TTF_GetStringSize(lf, alt_s, 0, &tw, NULL);
        draw_text_f(app, lf, alt_s, x_alt + col_alt - (float)tw, ty, 180, 220, 180, a);

        TTF_GetStringSize(lf, spd_s, 0, &tw, NULL);
        draw_text_f(app, lf, spd_s, x_spd + col_spd - (float)tw, ty, 180, 220, 180, a);

        if (show_rssi) {
            TTF_GetStringSize(lf, rssi_s, 0, &tw, NULL);
            draw_text_f(app, lf, rssi_s, x_rssi + col_rssi - (float)tw, ty, 180, 220, 180, a);
        }

        ty += line_h;
    }

    /* Toggle button drawn last so it sits on top of the panel */
    draw_list_toggle(app);
}

/* Small yellow crosshair at the max-range reference point (INI centre or GPS fix). */
static void draw_center_marker(AppState *app)
{
    double ref_lat = app->config.center_lat;
    double ref_lon = app->config.center_lon;
    if (app->config.gps_enabled) {
        SDL_LockMutex(app->gps.gps_mutex);
        if (app->gps.fix_status == GPS_STATUS_FIX) {
            ref_lat = app->gps.lat;
            ref_lon = app->gps.lon;
        }
        SDL_UnlockMutex(app->gps.gps_mutex);
    }

    float sx, sy;
    if (!geo_to_screen(&app->proj, ref_lat, ref_lon, &sx, &sy)) return;
    float sw = (float)app->proj.screen_w;
    float sh = (float)app->proj.screen_h;
    if (sx < 0 || sx > sw || sy < 0 || sy > sh) return;

    SDL_SetRenderDrawColor(app->renderer, 255, 220, 0, 200);
    SDL_SetRenderDrawBlendMode(app->renderer, SDL_BLENDMODE_BLEND);
    const float arm = 8.0f;
    SDL_RenderLine(app->renderer, sx - arm, sy, sx + arm, sy);
    SDL_RenderLine(app->renderer, sx, sy - arm, sx, sy + arm);
}

static void draw_clock_face(AppState *app, const struct tm *tm_info)
{
    const float cx = 102.0f, cy = 104.0f, radius = 72.0f;
    SDL_Renderer *renderer = app->renderer;
    const Uint8 *c = app->config.col_label;
    SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);

    SDL_SetRenderDrawColor(renderer, c[0], c[1], c[2], 170);
    draw_circle_approx(renderer, cx, cy, radius, 96);
    draw_circle_approx(renderer, cx, cy, radius * 0.72f, 60);

    /* Minute marks around the dial; every fifth mark is an hour index. */
    for (int i = 0; i < 60; i++) {
        double angle = i * (2.0 * M_PI / 60.0);
        float inner = (i % 5 == 0) ? radius - 12.0f : radius - 5.0f;
        float outer = radius - 1.0f;
        float sx = cx + sinf((float)angle) * inner;
        float sy = cy - cosf((float)angle) * inner;
        float ex = cx + sinf((float)angle) * outer;
        float ey = cy - cosf((float)angle) * outer;
        Uint8 alpha = (i % 5 == 0) ? 220 : 120;
        SDL_SetRenderDrawColor(renderer, c[0], c[1], c[2], alpha);
        SDL_RenderLine(renderer, sx, sy, ex, ey);
    }

    double seconds = tm_info->tm_sec;
    double minutes = tm_info->tm_min + seconds / 60.0;
    double hours = (tm_info->tm_hour % 12) + minutes / 60.0;
    double angles[] = { hours * M_PI / 6.0, minutes * M_PI / 30.0,
                        seconds * M_PI / 30.0 };
    float lengths[] = { radius * 0.43f, radius * 0.68f, radius * 0.78f };
    for (int i = 0; i < 3; i++) {
        float ex = cx + sinf((float)angles[i]) * lengths[i];
        float ey = cy - cosf((float)angles[i]) * lengths[i];
        Uint8 alpha = i == 2 ? 155 : 245;
        SDL_SetRenderDrawColor(renderer, c[0], c[1], c[2], alpha);
        SDL_RenderLine(renderer, cx, cy, ex, ey);
    }
    SDL_SetRenderDrawColor(renderer, c[0], c[1], c[2], 255);
    draw_filled_circle(renderer, cx, cy, 3.0f);
}

static void draw_stats_overlay(AppState *app, int active, int total_seen)
{
    time_t now = time(NULL);
    struct tm *tm_info = localtime(&now);
    if (!tm_info) return;

    char lines[4][64];
    Uint8 line_colours[4][3];
    int n = 0;

    if (app->config.stats_details) {
        snprintf(lines[n], sizeof(lines[n]), "Active: %d", active);
        line_colours[n][0] = 150; line_colours[n][1] = 170; line_colours[n][2] = 150;
        n++;
        snprintf(lines[n], sizeof(lines[n]), "Total seen: %d", total_seen);
        line_colours[n][0] = 130; line_colours[n][1] = 160; line_colours[n][2] = 130;
        n++;
        if (app->config.max_range_circle && app->max_range_km > 0.0) {
            if (app->config.units_metric)
                snprintf(lines[n], sizeof(lines[n]), "Max range: %.0f km", app->max_range_km);
            else
                snprintf(lines[n], sizeof(lines[n]), "Max range: %.0f nm", app->max_range_km / 1.852f);
            memcpy(line_colours[n], app->config.col_max_range, 3);
            n++;
        }
        if (app->config.gps_enabled) {
            GPSFixStatus fix;
            SDL_LockMutex(app->gps.gps_mutex);
            fix = app->gps.fix_status;
            SDL_UnlockMutex(app->gps.gps_mutex);
            switch (fix) {
            case GPS_STATUS_FIX:
                snprintf(lines[n], sizeof(lines[n]),
                         app->gps.lock_enabled ? "GPS: Fix (locked)" : "GPS: Fix");
                line_colours[n][0] = 0; line_colours[n][1] = 200; line_colours[n][2] = 80;
                break;
            case GPS_STATUS_NO_FIX:
                snprintf(lines[n], sizeof(lines[n]), "GPS: No fix");
                line_colours[n][0] = 200; line_colours[n][1] = 170; line_colours[n][2] = 0;
                break;
            default:
                snprintf(lines[n], sizeof(lines[n]), "GPS: No device");
                line_colours[n][0] = 130; line_colours[n][1] = 130; line_colours[n][2] = 130;
                break;
            }
            n++;
        }
    }

    SDL_FRect clock_r;
    render_clock_toggle_rect(app, &clock_r);
    const float x = 12.0f, y = 10.0f;
    const Uint8 *clock_col = app->config.col_label;
    char clock_text[16];
    clock_text[0] = '\0';
    if (app->clock_mode == CLOCK_MODE_SECONDS)
        strftime(clock_text, sizeof(clock_text), "%H:%M:%S", tm_info);
    else if (app->clock_mode == CLOCK_MODE_MINUTES)
        strftime(clock_text, sizeof(clock_text), "%H:%M", tm_info);

    const float line_h = app->config.font_size_pt * 1.6f;
    float detail_top = clock_r.y + clock_r.h + 8.0f;
    if (app->clock_mode == CLOCK_MODE_FACE) {
        draw_clock_face(app, tm_info);
    } else {
        draw_text_f(app, app->clock_font, clock_text,
                    x, y,
                    clock_col[0], clock_col[1], clock_col[2], 185);
    }

    for (int i = 0; i < n; i++) {
        draw_text(app, lines[i], x, detail_top + line_h * (float)i,
                  line_colours[i][0], line_colours[i][1], line_colours[i][2], 205);
    }
}

/* Colour key for the altitude gradient, bottom-left above the buttons. */
static void draw_altitude_legend(AppState *app)
{
    const float W = 160.0f, H = 8.0f;
    const float x = 12.0f;
    const float y = (float)app->proj.screen_h - 112.0f;
    bool metric = app->config.units_metric;

    SDL_SetRenderDrawBlendMode(app->renderer, SDL_BLENDMODE_BLEND);
    SDL_SetRenderDrawColor(app->renderer, 0, 0, 0, 140);
    SDL_FRect back = { x - 6.0f, y - 5.0f, W + 62.0f, H + 34.0f };
    SDL_RenderFillRect(app->renderer, &back);

    for (int px = 0; px < (int)W; px++) {
        float t = (float)px / (W - 1.0f);
        Uint8 r, g, b;
        altitude_color(t * 15000.0f / 0.3048f, &r, &g, &b);
        SDL_SetRenderDrawColor(app->renderer, r, g, b, 255);
        SDL_RenderLine(app->renderer, x + (float)px, y, x + (float)px, y + H);
    }

    static const char *const labels_m[]  = { "0", "5", "10", "15 km" };
    static const char *const labels_ft[] = { "0", "FL150", "FL300", "FL450" };
    static const float ticks_m[]  = { 0.0f, 1.0f / 3.0f, 2.0f / 3.0f, 1.0f };
    static const float ticks_ft[] = { 0.0f, 0.3048f, 0.6096f, 0.9144f };
    const char *const *labels = metric ? labels_m : labels_ft;
    const float *ticks        = metric ? ticks_m  : ticks_ft;

    for (int i = 0; i < 4; i++) {
        int tw = 0;
        TTF_GetStringSize(app->font, labels[i], 0, &tw, NULL);
        float lx = x + ticks[i] * (W - 1.0f) - (i == 3 ? 0.0f : (float)tw * 0.5f);
        if (lx < x - 2.0f) lx = x - 2.0f;
        draw_text(app, labels[i], lx, y + H + 2.0f, 200, 220, 200, 230);
    }
}

/* Pulsing red border and top banner while any aircraft is in emergency. */
static void draw_emergency_alert(AppState *app, const Aircraft *snap, int count)
{
    if (!app->config.emergency_alert) return;

    const Aircraft *first = NULL;
    int n = 0;
    for (int i = 0; i < count; i++) {
        if (!snap[i].active || snap[i].fade_alpha < 0.2f) continue;
        if (!aircraft_is_emergency(&snap[i])) continue;
        if (!first) first = &snap[i];
        n++;
    }
    if (!n) return;

    float pulse = 0.5f + 0.5f * sinf((float)SDL_GetTicks() * 0.008f);
    Uint8 a = (Uint8)(110.0f + 145.0f * pulse);
    float sw = (float)app->proj.screen_w, sh = (float)app->proj.screen_h;

    SDL_SetRenderDrawBlendMode(app->renderer, SDL_BLENDMODE_BLEND);
    SDL_SetRenderDrawColor(app->renderer, 255, 30, 30, a);
    for (int i = 0; i < 5; i++) {
        SDL_FRect r = { (float)i, (float)i, sw - 2.0f * (float)i, sh - 2.0f * (float)i };
        SDL_RenderRect(app->renderer, &r);
    }

    char text[96];
    snprintf(text, sizeof(text), "%s  %s", aircraft_emergency_text(first),
             first->flight[0] ? first->flight : first->hex);
    if (n > 1) {
        size_t len = strlen(text);
        snprintf(text + len, sizeof(text) - len, "  +%d", n - 1);
    }

    int tw = 0, th = 0;
    TTF_GetStringSize(app->font, text, 0, &tw, &th);
    SDL_FRect box = { (sw - (float)tw) * 0.5f - 12.0f, 8.0f, (float)tw + 24.0f, (float)th + 10.0f };
    SDL_SetRenderDrawColor(app->renderer, 170, 0, 0, 235);
    SDL_RenderFillRect(app->renderer, &box);
    SDL_SetRenderDrawColor(app->renderer, 255, 255, 255, 255);
    SDL_RenderRect(app->renderer, &box);
    draw_text(app, text, box.x + 12.0f, box.y + 5.0f, 255, 255, 255, 255);
}

/* METAR is kept clear of the optional aircraft-list toggle at the top right. */
static void draw_metar_overlay(AppState *app)
{
    if (!app->config.metar_airport[0] || !app->metar.mutex || app->ac_list_open)
        return;

    char raw[METAR_MAX_RAW];
    time_t fetched_at;
    bool in_progress, last_fetch_ok;
    SDL_LockMutex(app->metar.mutex);
    snprintf(raw, sizeof(raw), "%s", app->metar.raw);
    fetched_at = app->metar.fetched_at;
    in_progress = app->metar.request_in_progress;
    last_fetch_ok = app->metar.last_fetch_ok;
    SDL_UnlockMutex(app->metar.mutex);

    char airport[8];
    snprintf(airport, sizeof(airport), "%s", app->config.metar_airport);
    for (char *p = airport; *p; p++) *p = (char)toupper((unsigned char)*p);
    char header[48];
    if (fetched_at) {
        struct tm *utc = gmtime(&fetched_at);
        char clock[8] = "--:--Z";
        if (utc) strftime(clock, sizeof(clock), "%H:%MZ", utc);
        snprintf(header, sizeof(header), "METAR %s  %s%s", airport, clock,
                 last_fetch_ok ? "" : "  STALE");
    } else {
        snprintf(header, sizeof(header), "METAR %s  %s", airport,
                 in_progress ? "FETCHING" : "UNAVAILABLE");
    }

    const float right_reserve = app->config.show_aircraft_list_button
                              ? BTN_MARGIN + BTN_SZ + BTN_GAP : BTN_MARGIN;
    const float panel_w = fminf((float)app->proj.screen_w * 0.55f, 560.0f);
    const float panel_x = fmaxf(8.0f, (float)app->proj.screen_w - right_reserve - panel_w);
    const float panel_y = BTN_MARGIN;
    const float pad = 8.0f;
    const float text_w = fmaxf(40.0f, (float)app->proj.screen_w - right_reserve - panel_x - pad * 2.0f);
    const float line_h = (float)TTF_GetFontHeight(app->font) + 2.0f;
    char lines[4][METAR_MAX_RAW] = {{0}};
    int line_count = 0;

    if (raw[0]) {
        char words[METAR_MAX_RAW];
        snprintf(words, sizeof(words), "%s", raw);
        char *save = NULL;
        for (char *word = strtok_r(words, " \t", &save);
             word && line_count < (int)SDL_arraysize(lines);
             word = strtok_r(NULL, " \t", &save)) {
            char candidate[METAR_MAX_RAW];
            if (lines[line_count][0])
                snprintf(candidate, sizeof(candidate), "%s %s", lines[line_count], word);
            else
                snprintf(candidate, sizeof(candidate), "%s", word);
            int candidate_w = 0;
            TTF_GetStringSize(app->font, candidate, 0, &candidate_w, NULL);
            if (lines[line_count][0] && (float)candidate_w > text_w) {
                line_count++;
                if (line_count >= (int)SDL_arraysize(lines)) break;
                snprintf(lines[line_count], sizeof(lines[line_count]), "%s", word);
            } else {
                snprintf(lines[line_count], sizeof(lines[line_count]), "%s", candidate);
            }
        }
        if (line_count < (int)SDL_arraysize(lines) && lines[line_count][0]) line_count++;
    } else {
        snprintf(lines[0], sizeof(lines[0]), "%s",
                 in_progress ? "Waiting for the first report" : "No report available");
        line_count = 1;
    }

    const float panel_h = pad * 2.0f + line_h * (float)(line_count + 1);
    SDL_SetRenderDrawBlendMode(app->renderer, SDL_BLENDMODE_BLEND);
    SDL_SetRenderDrawColor(app->renderer, 3, 14, 10, 220);
    SDL_FRect panel = { panel_x, panel_y, text_w + pad * 2.0f, panel_h };
    SDL_RenderFillRect(app->renderer, &panel);
    SDL_SetRenderDrawColor(app->renderer, 0, 130, 70, 210);
    SDL_RenderRect(app->renderer, &panel);
    draw_text(app, header, panel_x + pad, panel_y + pad, 90, 210, 130, 255);
    for (int i = 0; i < line_count; i++)
        draw_text(app, lines[i], panel_x + pad,
                  panel_y + pad + line_h * (float)(i + 1),
                  190, 220, 190, 245);
}

static void draw_night_filter(AppState *app)
{
    if (!app->night_mode) return;
    const Uint8 *f = app->config.col_night_filter;
    SDL_SetRenderDrawBlendMode(app->renderer, SDL_BLENDMODE_MOD);
    SDL_SetRenderDrawColor(app->renderer, f[0], f[1], f[2], 255);
    SDL_RenderFillRect(app->renderer, NULL);
    SDL_SetRenderDrawBlendMode(app->renderer, SDL_BLENDMODE_BLEND);
}

void render_frame(AppState *app)
{
    /* Keep projection dimensions in sync with the actual renderer output.
       SDL_GetRenderOutputSize accounts for HiDPI and KMS mode-switches. */
    SDL_GetRenderOutputSize(app->renderer,
                            &app->proj.screen_w, &app->proj.screen_h);

    const Config *cfg = &app->config;
    
    /* snapshot aircraft list under minimal lock */
    Aircraft snapshot[AIRCRAFT_MAX];
    int snap_count = 0;
    SDL_LockMutex(app->aircraft_list.mutex);
    for (int i = 0; i < AIRCRAFT_MAX; i++) {
        if (app->aircraft_list.entries[i].active)
            snapshot[snap_count++] = app->aircraft_list.entries[i];
    }
    SDL_UnlockMutex(app->aircraft_list.mutex);
    
    /* Update running max-seen-distance (km) from every aircraft with a position. */
    {
        double ref_lat, ref_lon;
        max_range_ref(app, &ref_lat, &ref_lon);
        for (int i = 0; i < snap_count; i++) {
            const Aircraft *ac = &snapshot[i];
            if (!ac->has_position || d_isnan(ac->lat) || d_isnan(ac->lon)) continue;
            double d = dist_km(ref_lat, ref_lon, ac->lat, ac->lon);
            if (d_isnan(d) || d <= 0 || d >= 10000) continue;
            if (d > app->max_range_km) {
                printf("maxrange update: %f km by %i (%f,%f to %f,%f)\n", d, i, ref_lat, ref_lon, ac->lat, ac->lon);
                app->max_range_km = d;
            }
            int bin = coverage_bin(ref_lat, ref_lon, ac->lat, ac->lon);
            if (d > app->bearing_range_km[bin])
                app->bearing_range_km[bin] = d;
        }
    }
    
    /* 1. Clear */
    SDL_SetRenderDrawColor(app->renderer,
                           cfg->col_background[0], cfg->col_background[1],
                           cfg->col_background[2], cfg->col_background[3]);
    SDL_RenderClear(app->renderer);

    /* 1b. Max-range fill — behind everything */
    draw_max_range_fill(app);

    /* 2. Map geometry */
    draw_map(app);

    /* 3. Crosshair + range circles + reference marker */
    draw_crosshair(app);
    draw_range_circles(app);
    draw_max_range_circle(app);
    draw_coverage_polygon(app);
    draw_center_marker(app);

    /* 4. Trails (drawn under their own lock, before dots) */
    draw_trails(app);

    int with_pos = 0;
    float sw_f = (float)app->proj.screen_w;
    float sh_f = (float)app->proj.screen_h;
    
    /* 5. Aircraft dots + heading indicators */
    SDL_SetRenderDrawBlendMode(app->renderer, SDL_BLENDMODE_BLEND);
    for (int i = 0; i < snap_count; i++) {
        const Aircraft *ac = &snapshot[i];
        if (!ac->has_position) continue;

        float sx, sy;
        if (!geo_to_screen(&app->proj, ac->lat, ac->lon, &sx, &sy)) continue;
        if (sx < 0 || sx > sw_f || sy < 0 || sy > sh_f) continue;
        with_pos++;

        Uint8 alpha = (Uint8)(ac->fade_alpha * 255.0f);

        float ac_age_s = (float)(SDL_GetTicks() - ac->last_updated_ms) / 1000.0f;
        bool  inactive = (ac_age_s >= cfg->inactive_seconds);

        /* Dot colour: grey when inactive, altitude-gradient otherwise */
        Uint8 dr, dg, db;
        if (inactive) {
            dr = cfg->col_inactive[0];
            dg = cfg->col_inactive[1];
            db = cfg->col_inactive[2];
        } else {
            track_color(cfg, ac->alt_baro, &dr, &dg, &db);
        }
        SDL_SetRenderDrawColor(app->renderer, dr, dg, db, alpha);
        draw_symbol(app->renderer, cfg, sx, sy,
                    app->selected_hex[0] && strcmp(app->selected_hex, ac->hex) == 0);

        if (!f_isnan(ac->track) && ac->track >= 1.0f) {
            /* Line length proportional to ground speed;
               heading_line_length is the reference length at 500 kt.
               Uses > 0 rather than !isnan: ordered comparisons return false
               for NaN at the hardware level even under -ffast-math. */
            float line_len = (!f_isnan(ac->gs) && ac->gs > 1.0f)
                           ? cfg->heading_line_length * ac->gs / 500.0f
                           : 0.0f;

            if (line_len >= 2.0f) {
                double track_rad = ac->track * M_PI / 180.0;
                float  ex = sx + (float)(sin(track_rad) * line_len);
                float  ey = sy - (float)(cos(track_rad) * line_len);
                if (inactive) {
                    SDL_SetRenderDrawColor(app->renderer,
                                           cfg->col_inactive[0], cfg->col_inactive[1],
                                           cfg->col_inactive[2], alpha);
                } else {
                    SDL_SetRenderDrawColor(app->renderer,
                                           cfg->col_heading[0], cfg->col_heading[1],
                                           cfg->col_heading[2], alpha);
                }
                SDL_RenderLine(app->renderer, sx, sy, ex, ey);
            }
        }
    }

    /* 6. Own-position GPS marker */
    if (app->config.gps_enabled) {
        double gps_lat, gps_lon;
        GPSFixStatus gps_fix;
        SDL_LockMutex(app->gps.gps_mutex);
        gps_lat  = app->gps.lat;
        gps_lon  = app->gps.lon;
        gps_fix  = app->gps.fix_status;
        SDL_UnlockMutex(app->gps.gps_mutex);

        if (gps_fix == GPS_STATUS_FIX) {
            float sx, sy;
            if (geo_to_screen(&app->proj, gps_lat, gps_lon, &sx, &sy) &&
                sx >= 0 && sx <= sw_f && sy >= 0 && sy <= sh_f) {
                const Uint8 *c = cfg->col_gps_marker;
                const float  R = cfg->aircraft_dot_radius + 3.0f;
                SDL_SetRenderDrawColor(app->renderer, c[0], c[1], c[2], c[3]);
                SDL_SetRenderDrawBlendMode(app->renderer, SDL_BLENDMODE_BLEND);
                draw_filled_circle(app->renderer, sx, sy, R);
                /* Black cross overlay for visibility */
                SDL_SetRenderDrawColor(app->renderer, 0, 0, 0, 220);
                float arm = R + 4.0f;
                SDL_RenderLine(app->renderer, sx - arm, sy, sx + arm, sy);
                SDL_RenderLine(app->renderer, sx, sy - arm, sx, sy + arm);
            }
        }
    }

    /* 7. Labels — farthest first so the nearest aircraft is drawn on top.
       Only the nearest label_full_count aircraft get the full label. */
    double ref_lat = cfg->center_lat, ref_lon = cfg->center_lon;
    if (cfg->gps_enabled) {
        SDL_LockMutex(app->gps.gps_mutex);
        if (app->gps.fix_status == GPS_STATUS_FIX) {
            ref_lat = app->gps.lat;
            ref_lon = app->gps.lon;
        }
        SDL_UnlockMutex(app->gps.gps_mutex);
    }

    int    order[AIRCRAFT_MAX];
    double lab_dist[AIRCRAFT_MAX];
    float  lab_x[AIRCRAFT_MAX], lab_y[AIRCRAFT_MAX];
    int    lab_n = 0;

    for (int i = 0; i < snap_count; i++) {
        const Aircraft *ac = &snapshot[i];
        if (!ac->has_position) continue;

        float ac_age_s = (float)(SDL_GetTicks() - ac->last_updated_ms) / 1000.0f;
        if (ac_age_s >= cfg->inactive_seconds) continue;

        float sx, sy;
        if (!geo_to_screen(&app->proj, ac->lat, ac->lon, &sx, &sy)) continue;

        lab_dist[i] = dist_km(ref_lat, ref_lon, ac->lat, ac->lon);
        lab_x[i] = sx;
        lab_y[i] = sy;

        int k = lab_n++;
        while (k > 0 && lab_dist[order[k - 1]] < lab_dist[i]) {
            order[k] = order[k - 1];
            k--;
        }
        order[k] = i;
    }

    /* Priority for label space: emergencies, the selected aircraft, then
       nearest first.  Drawing runs in reverse so the important ones end up on top. */
    int prio[AIRCRAFT_MAX], prio_n = 0;
    int rank_of[AIRCRAFT_MAX];
    for (int k = 0; k < lab_n; k++)
        rank_of[order[lab_n - 1 - k]] = k;   /* 0 = nearest */

    for (int pass = 0; pass < 3; pass++) {
        for (int k = lab_n - 1; k >= 0; k--) {
            int i = order[k];
            const Aircraft *ac = &snapshot[i];
            bool emerg = aircraft_is_emergency(ac);
            bool sel   = app->selected_hex[0] && strcmp(app->selected_hex, ac->hex) == 0;
            int  p     = emerg ? 0 : (sel ? 1 : 2);
            if (p == pass) prio[prio_n++] = i;
        }
    }

    label_cache_begin_frame(&app->label_cache);

    LabelItem items[AIRCRAFT_MAX];
    int       item_ac[AIRCRAFT_MAX];
    bool      item_sel[AIRCRAFT_MAX];
    int       item_n = 0;

    for (int pi = 0; pi < prio_n; pi++) {
        int i = prio[pi];
        const Aircraft *ac = &snapshot[i];
        bool selected = app->selected_hex[0] && strcmp(app->selected_hex, ac->hex) == 0;
        bool compact = cfg->label_full_count > 0 &&
                       rank_of[i] >= cfg->label_full_count &&
                       !aircraft_is_emergency(ac) && !selected;

        float w, h;
        LabelEntry *entry = label_prepare(&app->label_cache, app->label_font,
                                          app->text_engine, ac, cfg,
                                          ref_lat, ref_lon, compact, selected, &w, &h);
        if (!entry) continue;

        LabelItem *it = &items[item_n];
        it->entry = entry;
        it->dot_x = lab_x[i];
        it->dot_y = lab_y[i];
        it->tip_x = it->dot_x;
        it->tip_y = it->dot_y;
        if (!f_isnan(ac->track) && !f_isnan(ac->gs) &&
            ac->track >= 1.0f && ac->track <= 360.0f && ac->gs > 1.0f && ac->gs < 2000.0f) {
            float line_len = cfg->heading_line_length * ac->gs / 500.0f;
            if (line_len >= 2.0f) {
                double track_rad = ac->track * M_PI / 180.0;
                it->tip_x += (float)(sin(track_rad) * line_len);
                it->tip_y -= (float)(cos(track_rad) * line_len);
            }
        }
        it->w = w;
        it->h = h;
        item_ac[item_n]  = i;
        item_sel[item_n] = selected;
        item_n++;
    }

    SDL_FRect clock_occupied;
    render_clock_occupied_rect(app, &clock_occupied);
    label_layout(items, item_n, app->proj.screen_w, app->proj.screen_h,
                 cfg->aircraft_dot_radius, cfg->label_declutter,
                 &clock_occupied);

    for (int k = item_n - 1; k >= 0; k--)
        label_draw(&items[k], app->renderer, &snapshot[item_ac[k]], cfg,
                   cfg->aircraft_dot_radius, item_sel[k]);

    label_cache_prune(&app->label_cache, snapshot, snap_count);

    /* 7. Stats overlay — active = only aircraft drawn on map */
    draw_stats_overlay(app, with_pos, app->aircraft_list.total_seen);
    if (cfg->show_altitude_legend && cfg->altitude_color) draw_altitude_legend(app);
    draw_emergency_alert(app, snapshot, snap_count);

    /* 8. Aircraft list panel — only aircraft visible within the viewport */
    int draw_count = 0;
    for (int i = 0; i < snap_count; i++) {
        if (!snapshot[i].has_position) continue;
        float sx, sy;
        if (!geo_to_screen(&app->proj, snapshot[i].lat, snapshot[i].lon, &sx, &sy)) continue;
        if (sx < 0 || sx > sw_f || sy < 0 || sy > sh_f) continue;
        snapshot[draw_count++] = snapshot[i];
    }
    draw_aircraft_list(app, snapshot, draw_count);

    /* Keep the METAR above the map and clear of the top-right toggle button. */
    draw_metar_overlay(app);

    /* 9. Buttons (drawn on top of list panel) */
    draw_nav_buttons(app);

    /* 10. Night filter dims everything drawn above */
    draw_night_filter(app);

    /* 11. Present */
    SDL_RenderPresent(app->renderer);
}
