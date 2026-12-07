#!/usr/bin/env python3
"""Build assets/aircraft.db from the tar1090-db aircraft.csv.gz.

Usage: tools/build_aircraft_db.py [aircraft.csv.gz] [output]
Without arguments the CSV is downloaded from the tar1090-db project.

File layout (little endian):
  8 bytes   magic "ADSBDB1\0"
  4 bytes   record count
  N * 20    records sorted by hex: u32 icao24, char[4] type, char[12] registration
"""
import csv
import gzip
import io
import struct
import sys
import urllib.request

URL = "https://github.com/wiedehopf/tar1090-db/raw/csv/aircraft.csv.gz"
MAGIC = b"ADSBDB1\0"


def main():
    src = sys.argv[1] if len(sys.argv) > 1 else None
    out = sys.argv[2] if len(sys.argv) > 2 else "assets/aircraft.db"

    if src:
        raw = open(src, "rb").read()
    else:
        raw = urllib.request.urlopen(URL, timeout=120).read()
    text = io.StringIO(gzip.decompress(raw).decode("utf-8", errors="replace"))

    records = {}
    for row in csv.reader(text, delimiter=";"):
        if len(row) < 3:
            continue
        try:
            icao = int(row[0], 16)
        except ValueError:
            continue
        reg = row[1].strip().encode("ascii", "ignore")[:11]
        typ = row[2].strip().encode("ascii", "ignore")[:4]
        if reg or typ:
            records[icao] = (typ, reg)

    with open(out, "wb") as f:
        f.write(MAGIC)
        f.write(struct.pack("<I", len(records)))
        for icao in sorted(records):
            typ, reg = records[icao]
            f.write(struct.pack("<I4s12s", icao, typ, reg))
    print(f"wrote {len(records)} aircraft to {out}")


if __name__ == "__main__":
    main()
