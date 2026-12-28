#!/usr/bin/env python3
"""Finds screens that leave the right side of the window empty.

  check-fill.py DATA_DIR [WIDTH...]

Draws every screen, and the plan with each decision open, at each width (1280 and 1700 when none is given) and lists the
stretches, taller than a few lines, where nothing reaches the last third. Needs
Pillow and NumPy, and a release build of the app.
"""

import csv
import subprocess
import sys
import tempfile
from pathlib import Path

import numpy
from PIL import Image

ROOT = Path(__file__).resolve().parent.parent
HEADER = 100
REACHES = 0.67
TALLEST_ALLOWED = 120
SAME_BLOCK = 40
FAINT = 28
BORDER_HEIGHT = 80
BORDER_WIDTH = 4


def without_borders(drawn):
    """Drops thin upright lines, so the edge of a panel doesn't count as content."""
    kept = drawn.copy()
    for column in numpy.flatnonzero(drawn.sum(axis=0) >= BORDER_HEIGHT):
        edges = numpy.flatnonzero(numpy.diff(numpy.concatenate(([0], drawn[:, column].astype(int), [0]))))
        for top, bottom in zip(edges[::2], edges[1::2]):
            middle = (top + bottom) // 2
            nearby = drawn[middle, max(column - BORDER_WIDTH, 0):column + BORDER_WIDTH + 1]
            if bottom - top >= BORDER_HEIGHT and nearby.sum() <= BORDER_WIDTH:
                kept[top:bottom, column] = False
    return kept


def decisions(data):
    with open(Path(data) / "life.csv", newline="") as file:
        return sorted({row[1] for row in csv.reader(file) if row and row[0] == "decision" and len(row) > 1})


def render(data, width, extra=()):
    folder = tempfile.mkdtemp(prefix=f"fill-{width}-")
    app = ROOT / ".build/release/PortfolioApp"
    subprocess.run([app, "--render-screens", folder, "--data", data, "--width", width, "--height", "2600", *extra], check=True, stdout=subprocess.DEVNULL)
    return Path(folder)


def empty_stretches(path):
    pixels = numpy.asarray(Image.open(path).convert("L")).astype(int)[HEADER:]
    drawn = without_borders(abs(pixels - 255) > FAINT)
    rows = numpy.flatnonzero(drawn.any(axis=1))
    width = pixels.shape[1]
    stretches, start, last, reach = [], None, None, 0
    for row in rows:
        right = numpy.flatnonzero(drawn[row])[-1] / width
        is_short = right < REACHES
        if start is not None and (not is_short or row - last > SAME_BLOCK):
            stretches.append((start, last, reach))
            start = None
        if is_short:
            start, reach = (row, right) if start is None else (start, max(reach, right))
            last = row
    if start is not None:
        stretches.append((start, last, reach))
    return [(top + HEADER, bottom + HEADER, reach) for top, bottom, reach in stretches if bottom - top > TALLEST_ALLOWED]


def main():
    data, widths = sys.argv[1], sys.argv[2:] or ["1280", "1700"]
    found = 0
    for width in widths:
        folder = render(data, width)
        pictures = [(path.stem, path) for path in sorted(folder.glob("*.png"))]
        for name in ["@expected", *decisions(data)]:
            pictures.append((name, render(data, width, ("--open", name)) / "life.png"))
        print(f"{width} wide, in {folder}")
        for name, path in pictures:
            for top, bottom, reach in empty_stretches(path):
                found += 1
                print(f"  {name:22} {top:5} to {bottom:5}   stops at {reach:.0%}   {path}")
    return 1 if found else 0


if __name__ == "__main__":
    sys.exit(main())
