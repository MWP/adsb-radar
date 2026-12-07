#!/usr/bin/env python3
"""Build assets/aircraft.db from the tar1090-db aircraft.csv.gz.

Usage: tools/build_aircraft_db.py [aircraft.csv.gz] [output]
Without arguments the CSV is downloaded from the tar1090-db project.

File layout (little endian):
  8 bytes   magic "ADSBDB2\0"
  4 bytes   record count
  4 bytes   string pool size
  N * 28    records sorted by hex:
              u32 icao24, char[4] type, char[12] registration,
              u32 description offset into the pool, u16 year, u16 padding
  pool      NUL-terminated strings; offset 0 is the empty string
"""
import csv
import gzip
import io
import struct
import sys
import urllib.request

URL = "https://github.com/wiedehopf/tar1090-db/raw/csv/aircraft.csv.gz"
MAGIC = b"ADSBDB2\0"
RECORD = "<I4s12sIHH"


def ascii_field(value, limit):
    return value.strip().encode("ascii", "ignore")[:limit]


def main():
    src = sys.argv[1] if len(sys.argv) > 1 else None
    out = sys.argv[2] if len(sys.argv) > 2 else "assets/aircraft.db"

    raw = open(src, "rb").read() if src else urllib.request.urlopen(URL, timeout=120).read()
    text = io.StringIO(gzip.decompress(raw).decode("utf-8", errors="replace"))

    pool = bytearray(b"\0")
    pool_index = {b"": 0}
    records = {}
    for row in csv.reader(text, delimiter=";"):
        if len(row) < 3:
            continue
        try:
            icao = int(row[0], 16)
        except ValueError:
            continue
        reg = ascii_field(row[1], 11)
        typ = ascii_field(row[2], 4)
        desc = ascii_field(row[4], 32) if len(row) > 4 else b""
        year = 0
        if len(row) > 5 and row[5].strip().isdigit():
            year = int(row[5])
            if not 1900 <= year <= 2100:
                year = 0
        if not (reg or typ or desc):
            continue
        if desc not in pool_index:
            pool_index[desc] = len(pool)
            pool += desc + b"\0"
        records[icao] = (typ, reg, pool_index[desc], year)

    with open(out, "wb") as f:
        f.write(MAGIC)
        f.write(struct.pack("<II", len(records), len(pool)))
        for icao in sorted(records):
            typ, reg, off, year = records[icao]
            f.write(struct.pack(RECORD, icao, typ, reg, off, year, 0))
        f.write(pool)
    print(f"wrote {len(records)} aircraft, {len(pool)} bytes of descriptions, to {out}")


if __name__ == "__main__":
    main()
