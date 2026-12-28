#!/usr/bin/env python3
"""Finds controls that move when you click or type.

  check-stable.py DATA_DIR

Works on a copy of the folder. Ticks everything under "What could change it", one at
a time and then together, switches every decision off and on, and types into the
plan. After each change it draws the screen again and lists every row that is no
longer where it was. Needs a release build of the app.
"""

import csv
import json
import shutil
import subprocess
import sys
import tempfile
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
APP = ROOT / ".build/release/PortfolioApp"
WIDTHS = ["1280", "1700"]
AT_ONCE = 4
TYPED = [("expense:Rent / owning", "200000"), ("expense:Rent / owning", "0"), ("growth", "2"), ("growth", "12"), ("creep", "0")]


class Plan:
    def __init__(self, source, width):
        self.source, self.width = Path(source), width
        with open(self.source / "life.csv", newline="") as file:
            self.rows = list(csv.reader(file))

    def places(self, screen, changes=(), extra=()):
        work = Path(tempfile.mkdtemp(prefix="stable-"))
        shutil.copytree(self.source, work / "data", ignore=shutil.ignore_patterns("backups"))
        changed = {tuple(change[:3]) for change in changes}
        kept = [row for row in self.rows if tuple(row[:3]) not in changed]
        with open(work / "data/life.csv", "w", newline="") as file:
            csv.writer(file, lineterminator="\n").writerows(kept + [list(change) for change in changes if change[3] != ""])
        command = [APP, "--render-screens", work, "--data", work / "data", "--only", screen, "--anchors", "--height", "4000", "--width", self.width]
        subprocess.run([*command, "-showsAllWrong", "YES", "-showsAllRight", "YES", *extra], check=True, stdout=subprocess.DEVNULL)
        return json.loads((work / f"{screen}.json").read_text())


def moved(before, after):
    return [f"{name} {before[name]} to {after.get(name, 'gone')}" for name in before if after.get(name) != before[name]]


def compare(plan, screen, start, cases, only=lambda name: True):
    """Draws every case and says what moved. cases are (title, changes, extra)."""
    before = {name: at for name, at in start.items() if only(name)}
    with ThreadPoolExecutor(AT_ONCE) as pool:
        after = list(pool.map(lambda case: plan.places(screen, case[1], case[2]), cases))
    found = 0
    for (title, _, _), places in zip(cases, after):
        lines = moved(before, places)
        if lines:
            found += 1
            print(f"  {title}: {len(lines)} moved, such as {', '.join(lines[:3])}", flush=True)
    return found


def check_ticks(plan):
    items = [name for name in plan.places("could-change") if name.startswith(("wrong_", "right_", "plan_b_"))]
    clear = {item: ("base", "", item, "") for item in items}
    start = plan.places("could-change", clear.values())
    cases = [(f"ticking {item}", [*{**clear, item: ("base", "", item, "1")}.values()], ()) for item in items]
    cases.append(("ticking everything", [("base", "", item, "1") for item in items], ()))
    return compare(plan, "could-change", start, cases)


def check_plan(plan):
    start = plan.places("life")
    names = [name[len("decision:"):] for name in start if name.startswith("decision:") and name != "decision:"]
    switched = [(f"switching {name}", [("decision", name, "on", "0" if ["decision", name, "on", "1"] in plan.rows else "1")], ()) for name in names]
    typed = [(f"typing {item} {value}", [("base", "", item, value)], ()) for item, value in TYPED]
    opened = [(f"opening {name}", (), ("--open", name)) for name in names]
    return compare(plan, "life", start, switched + typed) + compare(plan, "life", start, opened, lambda name: name.startswith("decision:") or name == "panel")


def check_actions(plan):
    typed = [("act_spend_less", "50"), ("act_spend_less", "9000"), ("act_raise", "900000")]
    return compare(plan, "actions", plan.places("actions"), [(f"typing {item} {value}", [("base", "", item, value)], ()) for item, value in typed])


def main():
    found = 0
    for width in WIDTHS:
        print(f"{width} wide", flush=True)
        plan = Plan(sys.argv[1], width)
        found += check_ticks(plan) + check_plan(plan) + check_actions(plan)
    print(f"{found} changes moved something" if found else "nothing moved")
    return 1 if found else 0


if __name__ == "__main__":
    sys.exit(main())
