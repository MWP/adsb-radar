// adsb-radar — INI config file parser; populates Config struct from adsb-radar.ini
// Copyright (C) 2026 Mark Williams
// SPDX-License-Identifier: GPL-3.0-or-later
#define _POSIX_C_SOURCE 200809L
#include "config.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>

static MapSourceType detect_type(const char *path)
{
    const char *dot = strrchr(path, '.');
    if (!dot) return MAP_NONE;
    if (strcmp(dot, ".geojson") == 0 || strcmp(dot, ".json") == 0)
        return MAP_GEOJSON;
    if (strcmp(dot, ".shp") == 0)
        return MAP_SHAPEFILE;
    return MAP_NONE;
}

void config_defaults(Config *cfg)
{
    memset(cfg, 0, sizeof(*cfg));

    strncpy(cfg->dump1090_host, "127.0.0.1", sizeof(cfg->dump1090_host) - 1);
    cfg->dump1090_port    = 8080;
    cfg->poll_interval_ms = 1000;
    cfg->metar_refresh_interval_ms = 10 * 60 * 1000;

    cfg->screen_width  = 0;
    cfg->screen_height = 0;
    cfg->fullscreen    = true;
    cfg->kmsdrm_device_index = 0;
    cfg->show_buttons        = true;
    cfg->show_exit_button    = false;
    cfg->show_aircraft_list_button = false;
    cfg->coverage_buttons    = false;
    cfg->stats_details       = false;
    cfg->show_rssi_column    = true;

    cfg->map_layer_count = 0;

    cfg->center_lat = 0.0;
    cfg->center_lon = 0.0;
    cfg->zoom_level = 800.0f;

    cfg->max_age_seconds     = 30.0f;
    cfg->fade_start_seconds  = 20.0f;
    cfg->inactive_seconds    = 10.0f;
    cfg->trail_seconds       = 0.0f;
    cfg->aircraft_dot_radius = 5.0f;
    cfg->heading_line_length = 20.0f;
    cfg->trail_solid         = false;
    cfg->trail_radar         = false;
    cfg->dot_square          = false;
    cfg->altitude_color      = true;
    cfg->trail_interval_seconds = 5.0f;
    strncpy(cfg->aircraft_db_path, "assets/aircraft.db",
            sizeof(cfg->aircraft_db_path) - 1);
    cfg->emergency_alert       = true;
    cfg->show_altitude_legend  = true;
    cfg->label_full_count      = 0;
    cfg->label_declutter       = true;
    cfg->label_halo            = true;
    cfg->night_mode            = false;
    cfg->col_night_filter[0] = 255; cfg->col_night_filter[1] = 70;
    cfg->col_night_filter[2] = 50;  cfg->col_night_filter[3] = 255;

    strncpy(cfg->font_path, "assets/fonts/DejaVuSansMono.ttf",
            sizeof(cfg->font_path) - 1);
    cfg->font_size_pt      = 12.0f;
    cfg->list_font_path[0] = '\0';
    cfg->list_font_size_pt = 0.0f;

    cfg->col_background[0] = 10;  cfg->col_background[1] = 10;
    cfg->col_background[2] = 20;  cfg->col_background[3] = 255;
    cfg->col_map[0] = 60;  cfg->col_map[1] = 80;
    cfg->col_map[2] = 60;  cfg->col_map[3] = 255;
    cfg->col_range_circle[0] = 40;  cfg->col_range_circle[1] = 80;
    cfg->col_range_circle[2] = 40;  cfg->col_range_circle[3] = 180;
    cfg->col_aircraft[0] = 0;   cfg->col_aircraft[1] = 220;
    cfg->col_aircraft[2] = 0;   cfg->col_aircraft[3] = 255;
    cfg->col_heading[0] = 0;   cfg->col_heading[1] = 200;
    cfg->col_heading[2] = 200; cfg->col_heading[3] = 255;
    cfg->col_label[0] = 80;  cfg->col_label[1] = 255;
    cfg->col_label[2] = 120; cfg->col_label[3] = 230;
    cfg->col_label_emergency[0] = 255; cfg->col_label_emergency[1] = 60;
    cfg->col_label_emergency[2] = 60;  cfg->col_label_emergency[3] = 255;

    cfg->col_label_bg[0] = 0; cfg->col_label_bg[1] = 12;
    cfg->col_label_bg[2] = 6; cfg->col_label_bg[3] = 255;

    cfg->label_font_path[0]   = '\0';
    cfg->label_font_size_pt   = 0.0f;
    cfg->label_line_count     = 3;
    cfg->label_field_count[0] = 2;
    cfg->label_fields[0][0]   = LF_CALLSIGN;
    cfg->label_fields[0][1]   = LF_TYPEWAKE;
    cfg->label_field_count[1] = 2;
    cfg->label_fields[1][0]   = LF_LEVEL;
    cfg->label_fields[1][1]   = LF_CLEARED;
    cfg->label_field_count[2] = 2;
    cfg->label_fields[2][0]   = LF_GS;
    cfg->label_fields[2][1]   = LF_SQUAWK;

    static const LabelField detail[][4] = {
        { LF_CALLSIGN, LF_TYPEWAKE, LF_REG },
        { LF_DESC },
        { LF_LEVEL, LF_CLEARED, LF_VS },
        { LF_GS, LF_TRACK, LF_SQUAWK },
        { LF_DIST, LF_BEARING, LF_RSSI },
    };
    static const int detail_n[] = { 3, 1, 3, 3, 3 };
    cfg->detail_line_count = 5;
    for (int l = 0; l < 5; l++) {
        cfg->detail_field_count[l] = detail_n[l];
        for (int i = 0; i < detail_n[l]; i++)
            cfg->detail_fields[l][i] = detail[l][i];
    }

    cfg->max_range_circle       = false;
    cfg->max_range_fill         = false;
    cfg->col_max_range[0]       = 255; cfg->col_max_range[1]      = 100;
    cfg->col_max_range[2]       = 0;   cfg->col_max_range[3]      = 180;
    cfg->col_max_range_fill[0]  = 255; cfg->col_max_range_fill[1] = 100;
    cfg->col_max_range_fill[2]  = 0;   cfg->col_max_range_fill[3] = 30;
    cfg->coverage_polygon       = true;
    cfg->col_coverage_fill[0]   = 80;  cfg->col_coverage_fill[1]  = 200;
    cfg->col_coverage_fill[2]   = 255; cfg->col_coverage_fill[3]  = 12;
    cfg->col_inactive[0] = 130; cfg->col_inactive[1] = 130;
    cfg->col_inactive[2] = 130; cfg->col_inactive[3] = 255;

    cfg->gps_enabled       = false;
    strncpy(cfg->gps_port, "/dev/ttyACM0", sizeof(cfg->gps_port) - 1);
    cfg->gps_baud          = 9600;
    cfg->gps_lock_on_start = false;
    cfg->col_gps_marker[0] = 255; cfg->col_gps_marker[1] = 220;
    cfg->col_gps_marker[2] = 0;   cfg->col_gps_marker[3] = 255;
}

static void trim(char *s)
{
    int len = (int)strlen(s);
    while (len > 0 && isspace((unsigned char)s[len - 1]))
        s[--len] = '\0';
    char *p = s;
    while (*p && isspace((unsigned char)*p)) p++;
    if (p != s) memmove(s, p, strlen(p) + 1);
}

static const char *const LABEL_FIELD_NAMES[LF_COUNT] = {
    "callsign", "hex", "type", "reg", "desc", "category", "squawk",
    "alt", "alt_geom", "vs", "gs", "ias", "tas", "mach",
    "track", "mag", "sel_alt", "rssi", "seen", "dist", "bearing", "year",
    "level", "cleared", "wake", "typewake",
};

const char *label_field_name(LabelField f)
{
    return (f >= 0 && f < LF_COUNT) ? LABEL_FIELD_NAMES[f] : "";
}

/* "callsign type | alt vs gs | track" -> lines of fields. */
static void parse_label_lines(const char *val, int *line_count,
                              int field_count[LABEL_MAX_LINES],
                              LabelField fields[LABEL_MAX_LINES][LABEL_MAX_FIELDS])
{
    char buf[512];
    strncpy(buf, val, sizeof(buf) - 1);
    buf[sizeof(buf) - 1] = '\0';

    *line_count = 0;
    char *save_line = NULL;
    for (char *line = strtok_r(buf, "|", &save_line);
         line && *line_count < LABEL_MAX_LINES;
         line = strtok_r(NULL, "|", &save_line)) {
        int li = *line_count;
        int n = 0;
        char *save_tok = NULL;
        for (char *tok = strtok_r(line, ", \t", &save_tok);
             tok && n < LABEL_MAX_FIELDS;
             tok = strtok_r(NULL, ", \t", &save_tok)) {
            bool known = false;
            for (int f = 0; f < LF_COUNT; f++) {
                if (strcmp(tok, LABEL_FIELD_NAMES[f]) == 0) {
                    fields[li][n++] = (LabelField)f;
                    known = true;
                    break;
                }
            }
            if (!known)
                SDL_LogWarn(SDL_LOG_CATEGORY_APPLICATION,
                            "Unknown label field '%s' ignored", tok);
        }
        if (n > 0) {
            field_count[li] = n;
            (*line_count)++;
        }
    }
}

static bool parse_color(const char *val, Uint8 out[4])
{
    unsigned r = 0, g = 0, b = 0, a = 255;
    int n = sscanf(val, "%u,%u,%u,%u", &r, &g, &b, &a);
    if (n < 3) return false;
    out[0] = (Uint8)r; out[1] = (Uint8)g;
    out[2] = (Uint8)b; out[3] = (Uint8)a;
    return true;
}

/* Backward-compat state for the old source/file keys, shared across files. */
typedef struct {
    char          file[512];
    MapSourceType type;
    bool          have_layer_keys;
} LegacyMap;

static void parse_ini(Config *cfg, FILE *f, LegacyMap *legacy)
{
    char line[1024];
    char section[64] = "";

    while (fgets(line, sizeof(line), f)) {
        char *comment = strchr(line, '#');
        if (comment) *comment = '\0';
        trim(line);
        if (!line[0]) continue;

        if (line[0] == '[') {
            char *end = strchr(line, ']');
            if (end) {
                *end = '\0';
                strncpy(section, line + 1, sizeof(section) - 1);
                trim(section);
            }
            continue;
        }

        char key[256] = "", val[512] = "";
        char *eq = strchr(line, '=');
        if (!eq) continue;
        *eq = '\0';
        snprintf(key, sizeof(key), "%s", line);
        snprintf(val, sizeof(val), "%s", eq + 1);
        trim(key); trim(val);
        if (!key[0]) continue;

#define MATCH(s, k) (strcmp(section, s) == 0 && strcmp(key, k) == 0)
#define SECT(s)      (strcmp(section, s) == 0)

        if      (MATCH("network", "host"))
            strncpy(cfg->dump1090_host, val, sizeof(cfg->dump1090_host) - 1);
        else if (MATCH("network", "port"))
            cfg->dump1090_port = atoi(val);
        else if (MATCH("network", "poll_interval_ms"))
            cfg->poll_interval_ms = atoi(val);
        else if (MATCH("network", "local_json"))
            strncpy(cfg->aircraft_json_path, val, sizeof(cfg->aircraft_json_path) - 1);
        else if (MATCH("metar", "airport"))
            strncpy(cfg->metar_airport, val, sizeof(cfg->metar_airport) - 1);
        else if (MATCH("metar", "refresh_interval_minutes")) {
            int minutes = atoi(val);
            if (minutes > 0 && minutes <= 1440)
                cfg->metar_refresh_interval_ms = minutes * 60 * 1000;
        }

        else if (MATCH("display", "width"))
            cfg->screen_width = atoi(val);
        else if (MATCH("display", "height"))
            cfg->screen_height = atoi(val);
        else if (MATCH("display", "fullscreen"))
            cfg->fullscreen = (strcmp(val, "true") == 0 || strcmp(val, "1") == 0);
        else if (MATCH("display", "kmsdrm_device"))
            cfg->kmsdrm_device_index = atoi(val);
        else if (MATCH("display", "video_driver"))
            strncpy(cfg->video_driver, val, sizeof(cfg->video_driver) - 1);
        else if (MATCH("display", "show_buttons"))
            cfg->show_buttons = (strcmp(val, "true") == 0 || strcmp(val, "1") == 0);
        else if (MATCH("display", "aircraft_list_button"))
            cfg->show_aircraft_list_button = (strcmp(val, "true") == 0 || strcmp(val, "1") == 0);
        else if (MATCH("display", "coverage_buttons"))
            cfg->coverage_buttons = (strcmp(val, "true") == 0 || strcmp(val, "1") == 0);
        else if (MATCH("display", "stats_details"))
            cfg->stats_details = (strcmp(val, "true") == 0 || strcmp(val, "1") == 0);
        else if (MATCH("display", "exit_button"))
            cfg->show_exit_button = (strcmp(val, "true") == 0 || strcmp(val, "1") == 0);
        else if (MATCH("display", "show_rssi_column"))
            cfg->show_rssi_column = (strcmp(val, "true") == 0 || strcmp(val, "1") == 0);

        /* ── Map layers (new format) ──────────────────────────────── */
        else if (SECT("map")) {
            int idx = -1;
            char suffix[64];

            if (sscanf(key, "layer_%d_%63s", &idx, suffix) == 2 &&
                idx >= 0 && idx < MAX_MAP_LAYERS) {
                if (idx >= cfg->map_layer_count)
                    cfg->map_layer_count = idx + 1;
                if (strcmp(suffix, "color") == 0) {
                    parse_color(val, cfg->map_layers[idx].color);
                    cfg->map_layers[idx].has_color = true;
                } else if (strcmp(suffix, "show_name") == 0) {
                    cfg->map_layers[idx].show_names =
                        (strcmp(val, "true") == 0 || strcmp(val, "1") == 0);
                } else if (strcmp(suffix, "point_radius") == 0) {
                    cfg->map_layers[idx].point_radius = (float)atof(val);
                } else if (strcmp(suffix, "point_style") == 0) {
                    cfg->map_layers[idx].point_ring = (strcmp(val, "ring") == 0);
                } else if (strcmp(suffix, "name_size_pt") == 0) {
                    cfg->map_layers[idx].name_font_size_pt = (float)atof(val);
                } else if (strcmp(suffix, "max_names") == 0) {
                    cfg->map_layers[idx].max_names = atoi(val);
                }

            } else if (sscanf(key, "layer_%d", &idx) == 1 &&
                       idx >= 0 && idx < MAX_MAP_LAYERS) {
                strncpy(cfg->map_layers[idx].path, val,
                        sizeof(cfg->map_layers[idx].path) - 1);
                cfg->map_layers[idx].type = detect_type(val);
                legacy->have_layer_keys = true;
                if (idx >= cfg->map_layer_count)
                    cfg->map_layer_count = idx + 1;

            /* Backward-compat: old source / file keys */
            } else if (strcmp(key, "source") == 0) {
                if      (strcmp(val, "geojson")   == 0) legacy->type = MAP_GEOJSON;
                else if (strcmp(val, "shapefile") == 0) legacy->type = MAP_SHAPEFILE;
            } else if (strcmp(key, "file") == 0) {
                strncpy(legacy->file, val, sizeof(legacy->file) - 1);
            }
        }

        else if (MATCH("view", "center_lat"))
            cfg->center_lat = atof(val);
        else if (MATCH("view", "center_lon"))
            cfg->center_lon = atof(val);
        else if (MATCH("view", "zoom_level"))
            cfg->zoom_level = (float)atof(val);

        else if (MATCH("aircraft", "max_age_seconds"))
            cfg->max_age_seconds = (float)atof(val);
        else if (MATCH("aircraft", "fade_start_seconds"))
            cfg->fade_start_seconds = (float)atof(val);
        else if (MATCH("aircraft", "inactive_seconds"))
            cfg->inactive_seconds = (float)atof(val);
        else if (MATCH("aircraft", "trail_seconds"))
            cfg->trail_seconds = (float)atof(val);
        else if (MATCH("aircraft", "dot_radius"))
            cfg->aircraft_dot_radius = (float)atof(val);
        else if (MATCH("aircraft", "heading_line_length"))
            cfg->heading_line_length = (float)atof(val);

        else if (MATCH("aircraft", "trail_style"))
        {
            cfg->trail_solid = (strcmp(val, "line") == 0);
            cfg->trail_radar = (strcmp(val, "radar") == 0);
        }
        else if (MATCH("aircraft", "dot_style"))
            cfg->dot_square = (strcmp(val, "square") == 0);
        else if (MATCH("aircraft", "altitude_color"))
            cfg->altitude_color = (strcmp(val, "true") == 0 || strcmp(val, "1") == 0);
        else if (MATCH("aircraft", "trail_interval_seconds"))
            cfg->trail_interval_seconds = (float)atof(val);
        else if (MATCH("aircraft", "database"))
            strncpy(cfg->aircraft_db_path, val, sizeof(cfg->aircraft_db_path) - 1);
        else if (MATCH("aircraft", "emergency_alert"))
            cfg->emergency_alert = (strcmp(val, "true") == 0 || strcmp(val, "1") == 0);
        else if (MATCH("aircraft", "altitude_legend"))
            cfg->show_altitude_legend = (strcmp(val, "true") == 0 || strcmp(val, "1") == 0);
        else if (MATCH("labels", "full_label_count"))
            cfg->label_full_count = atoi(val);
        else if (MATCH("labels", "halo"))
            cfg->label_halo = (strcmp(val, "true") == 0 || strcmp(val, "1") == 0);
        else if (MATCH("labels", "declutter"))
            cfg->label_declutter = (strcmp(val, "true") == 0 || strcmp(val, "1") == 0);
        else if (MATCH("display", "night_mode"))
            cfg->night_mode = (strcmp(val, "true") == 0 || strcmp(val, "1") == 0);

        else if (MATCH("font", "path"))
            strncpy(cfg->font_path, val, sizeof(cfg->font_path) - 1);
        else if (MATCH("font", "size_pt"))
            cfg->font_size_pt = (float)atof(val);
        else if (MATCH("font", "list_path"))
            strncpy(cfg->list_font_path, val, sizeof(cfg->list_font_path) - 1);
        else if (MATCH("font", "list_size_pt"))
            cfg->list_font_size_pt = (float)atof(val);

        else if (MATCH("font", "label_path"))
            strncpy(cfg->label_font_path, val, sizeof(cfg->label_font_path) - 1);
        else if (MATCH("font", "label_size_pt"))
            cfg->label_font_size_pt = (float)atof(val);

        else if (MATCH("labels", "lines"))
            parse_label_lines(val, &cfg->label_line_count, cfg->label_field_count,
                              cfg->label_fields);
        else if (MATCH("labels", "detail_lines"))
            parse_label_lines(val, &cfg->detail_line_count, cfg->detail_field_count,
                              cfg->detail_fields);

        else if (MATCH("units", "system"))
            cfg->units_metric = (strcmp(val, "metric") == 0);

        else if (MATCH("display", "max_range_circle"))
            cfg->max_range_circle = (strcmp(val, "true") == 0 || strcmp(val, "1") == 0);
        else if (MATCH("display", "max_range_fill"))
            cfg->max_range_fill = (strcmp(val, "true") == 0 || strcmp(val, "1") == 0);
        else if (MATCH("display", "coverage_polygon"))
            cfg->coverage_polygon = (strcmp(val, "true") == 0 || strcmp(val, "1") == 0);

        else if (MATCH("gps", "enabled"))
            cfg->gps_enabled = (strcmp(val, "true") == 0 || strcmp(val, "1") == 0);
        else if (MATCH("gps", "port"))
            strncpy(cfg->gps_port, val, sizeof(cfg->gps_port) - 1);
        else if (MATCH("gps", "baud"))
            cfg->gps_baud = atoi(val);
        else if (MATCH("gps", "lock_on_start"))
            cfg->gps_lock_on_start = (strcmp(val, "true") == 0 || strcmp(val, "1") == 0);

        else if (MATCH("colours", "background"))   parse_color(val, cfg->col_background);
        else if (MATCH("colours", "map"))          parse_color(val, cfg->col_map);
        else if (MATCH("colours", "range_circle")) parse_color(val, cfg->col_range_circle);
        else if (MATCH("colours", "aircraft"))     parse_color(val, cfg->col_aircraft);
        else if (MATCH("colours", "heading"))      parse_color(val, cfg->col_heading);
        else if (MATCH("colours", "label"))        parse_color(val, cfg->col_label);
        else if (MATCH("colours", "label_emergency")) parse_color(val, cfg->col_label_emergency);
        else if (MATCH("colours", "night_filter")) parse_color(val, cfg->col_night_filter);
        else if (MATCH("colours", "label_bg"))     parse_color(val, cfg->col_label_bg);
        else if (MATCH("colours", "gps_marker"))   parse_color(val, cfg->col_gps_marker);
        else if (MATCH("colours", "max_range"))      parse_color(val, cfg->col_max_range);
        else if (MATCH("colours", "max_range_fill")) parse_color(val, cfg->col_max_range_fill);
        else if (MATCH("colours", "coverage_fill"))  parse_color(val, cfg->col_coverage_fill);
        else if (MATCH("colours", "inactive"))       parse_color(val, cfg->col_inactive);

#undef MATCH
#undef SECT
    }

}

/* Loads the main ini, then applies any "<name>.local.ini" next to it and
   ~/.config/adsb-radar/adsb-radar.local.ini on top. Keys missing from an
   override file keep the value from the file below it. */
bool config_load(Config *cfg, const char *path)
{
    config_defaults(cfg);

    const char *home = getenv("HOME");
    char user_dir[1024] = "";
    if (home)
        snprintf(user_dir, sizeof(user_dir), "%s/.config/adsb-radar", home);

    char main_path[1024] = "";
    FILE *f = NULL;
    if (path && (f = fopen(path, "r")))
        snprintf(main_path, sizeof(main_path), "%s", path);
    if (!f && (f = fopen("adsb-radar.ini", "r")))
        snprintf(main_path, sizeof(main_path), "%s", "adsb-radar.ini");
    if (!f && user_dir[0]) {
        snprintf(main_path, sizeof(main_path), "%s/adsb-radar.ini", user_dir);
        f = fopen(main_path, "r");
    }

    LegacyMap legacy = { .type = MAP_NONE };
    if (f) {
        parse_ini(cfg, f, &legacy);
        fclose(f);
    }

    char override_paths[2][1024] = { "", "" };
    size_t len = strlen(main_path);
    if (len > 4 && strcmp(main_path + len - 4, ".ini") == 0)
        snprintf(override_paths[0], sizeof(override_paths[0]), "%.*s.local.ini",
                 (int)(len - 4), main_path);
    if (user_dir[0])
        snprintf(override_paths[1], sizeof(override_paths[1]),
                 "%s/adsb-radar.local.ini", user_dir);

    for (int i = 0; i < 2; i++) {
        if (!override_paths[i][0] || (i == 1 && strcmp(override_paths[0], override_paths[1]) == 0))
            continue;
        FILE *o = fopen(override_paths[i], "r");
        if (!o) continue;
        parse_ini(cfg, o, &legacy);
        fclose(o);
    }

    /* Backward compat: if old source/file keys were used and no layer_N
       keys were present, promote them to layer_0. */
    if (!legacy.have_layer_keys && legacy.file[0] && legacy.type != MAP_NONE) {
        cfg->map_layers[0].type = legacy.type;
        strncpy(cfg->map_layers[0].path, legacy.file,
                sizeof(cfg->map_layers[0].path) - 1);
        cfg->map_layer_count = 1;
    }

    return true;
}
