#!/usr/bin/env python3
"""Render the README's screenshots from the game itself.

Runs `pleb-plant-grower --shot` into a scratch directory, then converts the
chosen frames from PPM to PNG under docs/screenshots/. Standard library only,
like every other tool here. The frames are the game's own renderer at 2x
through the real art. Nothing is mocked up, so a screenshot cannot drift
from the game it shows.

    tools/screenshots.py [--binary ./pleb-plant-grower] [--out docs/screenshots]
"""
from __future__ import annotations

import argparse
import pathlib
import struct
import subprocess
import sys
import tempfile
import zlib

# shot name -> published file name
CHOSEN = {
    "shell-title": "title.png",
    "ui-plant": "plant.png",
    "ui-actions": "actions.png",
    "ui-chooser": "chooser.png",
    "shell-commissions": "greenhouse-list.png",
    "shell-greenhouse": "greenhouse.png",
    "shell-results": "results.png",
    "state-night": "night.png",
}


def read_ppm(path: pathlib.Path) -> tuple[int, int, bytes]:
    data = path.read_bytes()
    fields = []
    index = 0
    while len(fields) < 4:
        while data[index:index + 1].isspace():
            index += 1
        if data[index:index + 1] == b"#":
            while data[index:index + 1] not in (b"\n", b""):
                index += 1
            continue
        start = index
        while not data[index:index + 1].isspace():
            index += 1
        fields.append(data[start:index])
    index += 1
    if fields[0] != b"P6" or fields[3] != b"255":
        raise ValueError(f"{path.name}: not an 8-bit P6 PPM")
    width, height = int(fields[1]), int(fields[2])
    pixels = data[index:index + width * height * 3]
    if len(pixels) != width * height * 3:
        raise ValueError(f"{path.name}: truncated")
    return width, height, pixels


def write_png(path: pathlib.Path, width: int, height: int,
              rgb: bytes) -> None:
    def chunk(kind: bytes, body: bytes) -> bytes:
        return (struct.pack(">I", len(body)) + kind + body +
                struct.pack(">I", zlib.crc32(kind + body) & 0xFFFFFFFF))

    stride = width * 3
    raw = b"".join(b"\x00" + rgb[row * stride:(row + 1) * stride]
                   for row in range(height))
    png = (b"\x89PNG\r\n\x1a\n" +
           chunk(b"IHDR", struct.pack(">IIBBBBB", width, height, 8, 2, 0, 0,
                                      0)) +
           chunk(b"IDAT", zlib.compress(raw, 9)) +
           chunk(b"IEND", b""))
    path.write_bytes(png)


def main(argv: list[str]) -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--binary", default="./pleb-plant-grower")
    parser.add_argument("--out", type=pathlib.Path,
                        default=pathlib.Path("docs/screenshots"))
    args = parser.parse_args(argv[1:])

    args.out.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory() as scratch:
        result = subprocess.run([args.binary, "--shot", scratch],
                                capture_output=True, text=True, check=False)
        if result.returncode != 0:
            print(result.stderr, file=sys.stderr)
            print("screenshots: --shot failed", file=sys.stderr)
            return 1
        for shot, name in CHOSEN.items():
            source = pathlib.Path(scratch) / f"{shot}.ppm"
            if not source.is_file():
                print(f"screenshots: --shot did not produce {shot}",
                      file=sys.stderr)
                return 1
            width, height, rgb = read_ppm(source)
            write_png(args.out / name, width, height, rgb)
            print(f"screenshots: {args.out / name} {width}x{height}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main(sys.argv))
