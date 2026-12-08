#!/usr/bin/env python3
"""Write a moving, synthetic aircraft.json for trying adsb-radar without a radio.

Aircraft fly straight lines at their stated speed and heading (optionally sped
up) around a centre point, wrapping when they leave the area. The file is
rewritten atomically so the radar never reads a half-written file.
"""
import argparse
import json
import math
import os
import time

FLEET = [
    # hex, flight, type, reg, desc, alt_ft, gs_kt, track, baro_rate, squawk, dx_nm, dy_nm
    ("484a12", "KLM1234", "B738", "PH-BXA", "BOEING 737-800", 36000, 450, 70, 0, "1000", -60, -20),
    ("4840d6", "KLM642", "A333", "PH-AKA", "AIRBUS A330-300", 38000, 480, 250, 0, "2231", 70, 25),
    ("485a3f", "TRA5521", "B739", "PH-HZA", "BOEING 737-900", 11000, 330, 180, -1800, "4421", 15, 40),
    ("4ca7b2", "RYR8XY", "B738", "EI-DWA", "BOEING 737-800", 24000, 420, 320, 2200, "3312", -30, -45),
    ("406b21", "BAW431", "A320", "G-EUYA", "AIRBUS A320", 33000, 440, 100, 0, "6112", -80, 15),
    ("3c6444", "DLH9BK", "A321", "D-AIDA", "AIRBUS A321", 28000, 430, 285, 0, "5530", 50, -10),
    ("4b1805", "SWR18A", "BCS3", "HB-JCA", "AIRBUS A220-300", 20000, 390, 215, -1500, "2764", 40, 55),
    ("3944a1", "AFR1840", "A319", "F-GRHA", "AIRBUS A319", 15000, 310, 35, 1800, "7012", -20, -60),
    ("471f2c", "WZZ4412", "A21N", "HA-LJA", "AIRBUS A321neo", 35000, 450, 285, 0, "3071", 65, 45),
    ("a1b2c3", "N172SP", "C172", "N172SP", "CESSNA 172", 3200, 105, 140, 0, "1200", -8, 6),
    ("45ac31", "SAS4017", "A20N", "OY-KAA", "AIRBUS A320neo", 9500, 290, 355, 1600, "4503", 5, -30),
    ("4d2412", "MPH7011", "B744", "PH-CKA", "BOEING 747-400F", 37000, 490, 270, 0, "1000", 85, -35),
    ("503c11", "AEE881", "A320", "SX-DVA", "AIRBUS A320", 5200, 230, 90, -900, "7700", 12, 8),
]


def build(now, t0, speedup, lat0, lon0, span_nm):
    elapsed = (now - t0) * speedup
    aircraft = []
    for hexid, flight, typ, reg, desc, alt, gs, track, rate, squawk, dx, dy in FLEET:
        dist_nm = gs * elapsed / 3600.0
        rad = math.radians(track)
        x = dx + dist_nm * math.sin(rad)
        y = dy + dist_nm * math.cos(rad)
        half = span_nm
        x = (x + half) % (2 * half) - half
        y = (y + half) % (2 * half) - half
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
    aircraft.append({"hex": "ffffff", "seen": 5.0, "rssi": -30.0})
    return {"now": now, "messages": 0, "aircraft": aircraft}


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("--out", default="/tmp/aircraft.json")
    ap.add_argument("--lat", type=float, default=52.3086)
    ap.add_argument("--lon", type=float, default=4.7639)
    ap.add_argument("--span-nm", type=float, default=100.0)
    ap.add_argument("--speedup", type=float, default=10.0,
                    help="time multiplier so trails build up quickly (default 10)")
    ap.add_argument("--interval", type=float, default=0.5)
    ap.add_argument("--once", action="store_true", help="write one snapshot and exit")
    args = ap.parse_args()

    t0 = time.time()
    # Start partway through so aircraft are already spread across the map.
    t0 -= 120 / max(args.speedup, 1)
    while True:
        data = build(time.time(), t0, args.speedup, args.lat, args.lon, args.span_nm)
        tmp = args.out + ".tmp"
        with open(tmp, "w") as f:
            json.dump(data, f)
        os.replace(tmp, args.out)
        if args.once:
            return
        time.sleep(args.interval)


if __name__ == "__main__":
    main()
