#!/usr/bin/env python3
"""Write a moving, synthetic aircraft.json for trying adsb-radar without a radio.

Aircraft fly straight lines at their stated speed and heading (optionally sped
up) around a centre point. A fixed fleet wraps just outside the default view
and re-enters under a new hex, so the on-screen count stays steady and trails
never jump across the map. The file is
rewritten atomically so the radar never reads a half-written file.
"""
import argparse
import json
import math
import os
import time

FLEET = [
    # hex, flight, type, reg, desc, alt_ft, gs_kt, track, baro_rate, squawk, dx_nm, dy_nm
    ("484a12", "KLM1234", "B738", "PH-BXA", "BOEING 737-800", 36000, 450, 70, 0, "1000", -30, -12),
    ("4840d6", "KLM642", "A333", "PH-AKA", "AIRBUS A330-300", 38000, 480, 250, 0, "2231", 32, 14),
    ("485a3f", "TRA5521", "B739", "PH-HZA", "BOEING 737-900", 11000, 330, 180, -1800, "4421", 8, 22),
    ("4ca7b2", "RYR8XY", "B738", "EI-DWA", "BOEING 737-800", 24000, 420, 320, 2200, "3312", -15, -20),
    ("406b21", "BAW431", "A320", "G-EUYA", "AIRBUS A320", 33000, 440, 100, 0, "6112", -38, 8),
    ("3c6444", "DLH9BK", "A321", "D-AIDA", "AIRBUS A321", 28000, 430, 285, 0, "5530", 25, -6),
    ("4b1805", "SWR18A", "BCS3", "HB-JCA", "AIRBUS A220-300", 20000, 390, 215, -1500, "2764", 18, 20),
    ("a1b2c3", "N172SP", "C172", "N172SP", "CESSNA 172", 3200, 105, 140, 0, "1200", -6, 4),
    ("45ac31", "SAS4017", "A20N", "OY-KAA", "AIRBUS A320neo", 9500, 290, 355, 1600, "4503", 4, -16),
]
EMERGENCY = ("503c11", "AEE881", "A320", "SX-DVA", "AIRBUS A320", 5200, 230, 90, -900, "7700", 12, 8)


def build(now, t0, speedup, lat0, lon0, span_x, span_y, emergency):
    elapsed = (now - t0) * speedup
    aircraft = []
    fleet = FLEET + ([EMERGENCY] if emergency else [])
    for hexid, flight, typ, reg, desc, alt, gs, track, rate, squawk, dx, dy in fleet:
        dist_nm = gs * elapsed / 3600.0
        rad = math.radians(track)
        x = dx + dist_nm * math.sin(rad)
        y = dy + dist_nm * math.cos(rad)
        lap = int((x + span_x) // (2 * span_x)) * 7 + int((y + span_y) // (2 * span_y)) * 13
        x = (x + span_x) % (2 * span_x) - span_x
        y = (y + span_y) % (2 * span_y) - span_y
        hexid = "%06x" % ((int(hexid, 16) + lap * 0x101) & 0xFFFFFF)
        lat = lat0 + y / 60.0
        lon = lon0 + x / (60.0 * math.cos(math.radians(lat0)))
        ac = {
            "hex": hexid, "flight": flight.ljust(8), "t": typ, "r": reg,
            "desc": desc, "alt_baro": alt, "gs": gs, "track": track,
            "baro_rate": rate, "squawk": squawk, "lat": round(lat, 5),
            "lon": round(lon, 5), "seen": 0.3, "seen_pos": 0.3, "rssi": -18.5,
        }
        if squawk == "7700":
            ac["emergency"] = "general"
        aircraft.append(ac)
    return {"now": now, "messages": 0, "aircraft": aircraft}


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("--out", default="/tmp/aircraft.json")
    ap.add_argument("--lat", type=float, default=52.3086)
    ap.add_argument("--lon", type=float, default=4.7639)
    ap.add_argument("--span-x-nm", type=float, default=43.0,
                    help="half-width of the flying area, just beyond the default view")
    ap.add_argument("--span-y-nm", type=float, default=27.0,
                    help="half-height of the flying area")
    ap.add_argument("--speedup", type=float, default=1.0,
                    help="time multiplier; 1 is real speed, raise it to build trails faster (default 1)")
    ap.add_argument("--emergency", action="store_true",
                    help="add one aircraft squawking 7700 (its label blinks)")
    ap.add_argument("--interval", type=float, default=0.5)
    ap.add_argument("--once", action="store_true", help="write one snapshot and exit")
    args = ap.parse_args()

    t0 = time.time()
    # Start partway through so aircraft are already spread across the map.
    t0 -= 120 / max(args.speedup, 1)
    while True:
        data = build(time.time(), t0, args.speedup, args.lat, args.lon,
                     args.span_x_nm, args.span_y_nm, args.emergency)
        tmp = args.out + ".tmp"
        with open(tmp, "w") as f:
            json.dump(data, f)
        os.replace(tmp, args.out)
        if args.once:
            return
        time.sleep(args.interval)


if __name__ == "__main__":
    main()
