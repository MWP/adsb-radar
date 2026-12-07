// adsb-radar — optional offline ICAO24 -> registration/type lookup
// Copyright (C) 2026 Mark Williams
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <stdbool.h>
#include "aircraft.h"

/* Load a database built by tools/build_aircraft_db.py.  Returns false (and
   leaves lookups disabled) if the file is missing or malformed. */
bool aircraft_db_load(const char *path);
void aircraft_db_free(void);

/* Fill ac->type and ac->reg from the database when the feeder left them empty. */
void aircraft_db_fill(Aircraft *ac);
