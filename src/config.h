// adsb-radar — Config struct definition and config_load/config_defaults declarations
// Copyright (C) 2026 Mark Williams
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <stdbool.h>
#include <SDL3/SDL.h>

typedef enum {
    MAP_NONE = 0,
    MAP_GEOJSON,
    MAP_SHAPEFILE,
} MapSourceType;

#define MAX_MAP_LAYERS 16

#define LABEL_MAX_LINES  6
#define LABEL_MAX_FIELDS 8

typedef enum {
    LF_CALLSIGN, LF_HEX, LF_TYPE, LF_REG, LF_DESC, LF_CATEGORY, LF_SQUAWK,
    LF_ALT, LF_ALT_GEOM, LF_VS, LF_GS, LF_IAS, LF_TAS, LF_MACH,
    LF_TRACK, LF_MAG, LF_SEL_ALT, LF_RSSI, LF_SEEN, LF_DIST, LF_BEARING, LF_YEAR,
    LF_LEVEL, LF_CLEARED, LF_WAKE, LF_TYPEWAKE,
    LF_COUNT
} LabelField;

typedef struct {
    MapSourceType type;
    char          path[512];
    bool          has_color;
    Uint8         color[4];          /* overrides col_map when has_color is true */
    bool          show_names;        /* draw feature name strings */
    float         point_radius;      /* circle radius in px; 0 = default (3) */
    bool          point_ring;        /* hollow ring instead of a filled dot */
    float         name_font_size_pt; /* 0 = inherit main font size */
    int           max_names;         /* suppress all names if visible count exceeds this; 0 = unlimited */
} MapLayerConfig;

typedef struct {
    /* Network */
    char  dump1090_host[256];
    int   dump1090_port;
    int   poll_interval_ms;
    char  aircraft_json_path[512]; /* non-empty: read local file instead of HTTP */
    char  metar_airport[8];        /* four-character ICAO station; empty disables METAR */
    int   metar_refresh_interval_ms;

    /* Display */
    int   screen_width;
    int   screen_height;
    bool  fullscreen;
    int   kmsdrm_device_index;
    char  video_driver[32];   /* empty = SDL auto-detect; "kmsdrm", "x11", etc. */
    bool  show_buttons;       /* show on-screen zoom/centre buttons */
    bool  show_exit_button;   /* show on-screen exit button (bottom-left) */
    bool  show_aircraft_list_button; /* show on-screen aircraft-list toggle (top-right) */
    bool  coverage_buttons;   /* show COV / RST buttons */
    bool  stats_details;      /* extra stats lines: active/total/max range/GPS status */
    bool  show_rssi_column;   /* show RSSI column in the aircraft list panel */

    /* Map layers */
    MapLayerConfig map_layers[MAX_MAP_LAYERS];
    int            map_layer_count;

    /* View */
    double center_lat;
    double center_lon;
    float  zoom_level;       /* pixels per degree longitude */

    /* Aircraft */
    float  max_age_seconds;
    float  fade_start_seconds;
    float  inactive_seconds;      /* seconds without update before dot goes grey */
    float  trail_seconds;         /* 0 = disabled */
    float  aircraft_dot_radius;
    float  heading_line_length;
    bool   trail_solid;           /* false = dotted trail, true = solid fading line */
    bool   dot_square;            /* aircraft symbol: square (true) or circle */
    bool   altitude_color;        /* colour symbol and trail by altitude; false = label colour */
    bool   trail_radar;           /* discrete history dots, one per trail_interval_seconds */
    float  trail_interval_seconds;
    char   aircraft_db_path[512]; /* empty = no offline type/registration lookup */
    bool   emergency_alert;       /* banner + pulsing border for 7500/7600/7700 */
    bool   show_altitude_legend;
    int    label_full_count;      /* nearest N aircraft get the full label; 0 = all */
    bool   label_declutter;       /* leader lines + automatic label placement */
    bool   label_halo;            /* dark outline around label text (when the box is see-through) */
    bool   night_mode;            /* initial state of the night filter */

    /* Labels */
    char  font_path[512];
    float font_size_pt;
    char  list_font_path[512]; /* empty = use font_path */
    float list_font_size_pt;   /* 0 = use font_size_pt */
    char  label_font_path[512]; /* empty = use font_path */
    float label_font_size_pt;   /* 0 = use font_size_pt */
    int   label_line_count;
    int   label_field_count[LABEL_MAX_LINES];
    LabelField label_fields[LABEL_MAX_LINES][LABEL_MAX_FIELDS];
    int   detail_line_count;   /* label of the selected aircraft */
    int   detail_field_count[LABEL_MAX_LINES];
    LabelField detail_fields[LABEL_MAX_LINES][LABEL_MAX_FIELDS];

    /* Units */
    bool  units_metric;      /* false = imperial (nm/kt/ft), true = metric (km/kmh/m) */

    /* Max range circle */
    bool  max_range_circle;      /* show circle at furthest aircraft seen */
    bool  max_range_fill;        /* fill the max range circle */
    bool  coverage_polygon;      /* initial state of the per-bearing coverage polygon */

    /* GPS */
    bool  gps_enabled;
    char  gps_port[64];
    int   gps_baud;
    bool  gps_lock_on_start;

    /* Colours (RGBA) */
    Uint8 col_background[4];
    Uint8 col_map[4];
    Uint8 col_range_circle[4];
    Uint8 col_aircraft[4];
    Uint8 col_heading[4];
    Uint8 col_label[4];
    Uint8 col_label_emergency[4];
    Uint8 col_night_filter[4];    /* multiplied over the whole screen in night mode */
    Uint8 col_label_bg[4];        /* label box fill; alpha 0 disables the box */
    Uint8 col_gps_marker[4];
    Uint8 col_max_range[4];
    Uint8 col_max_range_fill[4];
    Uint8 col_coverage_fill[4];
    Uint8 col_inactive[4];        /* dot/trail/heading colour for stale aircraft */
} Config;

/* Name used in the ini for a label field. */
const char *label_field_name(LabelField f);

/* Populate cfg with built-in defaults, then overlay from file.
   Returns true on success; file not found is not an error (uses defaults). */
bool config_load(Config *cfg, const char *path);

/* Fill cfg with compiled-in defaults. */
void config_defaults(Config *cfg);
