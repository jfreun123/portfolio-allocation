#!/usr/bin/env python3
"""How the C++ is organized, after John Lakos.

A component is one header and its source file. A package is a folder of them. A
component's level is 1 when it uses no other, and otherwise one more than the
highest it uses, so everything can be understood and tested from level 1 up.

  components.py check   fails when components or packages depend on each other in a
                        circle, a source does not include its own header first, or a
                        header does not say what it is for
  components.py write   draws all of it into docs/architecture.md
"""

import os
import re
import sys
from collections import defaultdict
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
SOURCE = ROOT / "src"
PUBLIC = SOURCE / "capi" / "include"
MAP = ROOT / "docs" / "architecture.md"
PROGRAMS = {"cli/main", "bench/main"}


def component_of(path):
    return str(path.relative_to(SOURCE).with_suffix("")).replace("capi/include/", "capi/")


def package_of(component):
    return os.path.dirname(component)


def included(path):
    for name in re.findall(r'^#include "([^"]+)"', path.read_text(), re.M):
        for folder in (SOURCE, PUBLIC):
            if (folder / name).exists():
                yield component_of(folder / name)


def read_uses():
    uses = defaultdict(set)
    for path in sorted(SOURCE.rglob("*")):
        if path.suffix in (".hpp", ".cpp", ".h"):
            component = component_of(path)
            uses[component] |= set(included(path)) - {component}
    return uses


def by_package(uses):
    packages = defaultdict(set)
    for component, used in uses.items():
        package = package_of(component)
        packages[package] |= {package_of(other) for other in used} - {package}
    return packages


def levels_and_circle(uses):
    levels, waiting = {}, dict(uses)
    while waiting:
        ready = [name for name, used in waiting.items() if all(other in levels for other in used)]
        if not ready:
            return levels, sorted(waiting)
        for name in ready:
            levels[name] = 1 + max((levels[other] for other in waiting[name]), default=0)
        for name in ready:
            del waiting[name]
    return levels, []


def purpose(component):
    for path in (SOURCE / f"{component}.hpp", PUBLIC / f"{os.path.basename(component)}.h", SOURCE / f"{component}.cpp"):
        found = re.match(r"/\*\n((?: \*.*\n)+?)(?: \*\n| \*/)", path.read_text()) if path.exists() else None
        if found:
            text = " ".join(line.strip(" *") for line in found.group(1).splitlines())
            return re.split(r"(?<=[.:])\s", text)[0].rstrip(":")
    return ""


def problems(uses):
    found = []
    for kind, graph in (("components", uses), ("packages", by_package(uses))):
        circle = levels_and_circle(graph)[1]
        if circle:
            found.append(f"these {kind} are in a circle, or use one: {', '.join(circle)}")
    for path in sorted(SOURCE.rglob("*.cpp")):
        component = component_of(path)
        first = re.search(r'^#include [<"]([^>"]+)[>"]', path.read_text(), re.M)
        own = f"{component}.hpp" if component != "capi/portfolio_c" else "portfolio_c.h"
        if component not in PROGRAMS and (not first or first.group(1) != own):
            found.append(f"{path.relative_to(ROOT)} does not include its own header first")
    for component in uses:
        if component not in PROGRAMS and not purpose(component):
            found.append(f"{component} does not say what it is for")
    return found


def diagram(packages):
    lines = ["```mermaid", "graph TD"]
    for package in sorted(packages):
        lines.append(f'    {package.replace("/", "_")}["{package}"]')
    for package, used in sorted(packages.items()):
        for other in sorted(used):
            is_implied = any(other in reach(packages, between) for between in used - {other})
            if not is_implied:
                lines.append(f'    {package.replace("/", "_")} --> {other.replace("/", "_")}')
    return lines + ["```"]


def reach(packages, start):
    seen, waiting = set(), [start]
    while waiting:
        for other in packages[waiting.pop()] - seen:
            seen.add(other)
            waiting.append(other)
    return seen


def write_map(uses):
    levels, packages = levels_and_circle(uses)[0], by_package(uses)
    package_levels = levels_and_circle(packages)[0]
    lines = [
        "# How the code is organized",
        "",
        "Written by `scripts/components.py write`. Do not edit it by hand.",
        "",
        "A component is a header and its source file, and a package is a folder of them. A component's level is 1 when it",
        "uses no other, and otherwise one more than the highest it uses. Nothing depends on anything in a circle, which the",
        "tests check, so any component can be read and tested with only the levels below it.",
        "",
        "Arrows point at what a package uses. One that follows from the others is left out.",
        "",
        *diagram(packages),
    ]
    for package in sorted(packages, key=lambda name: (package_levels[name], name)):
        lines += ["", f"## {package}", "", "| Level | Component | What it is for |", "| ---: | --- | --- |"]
        members = sorted((name for name in uses if package_of(name) == package), key=lambda name: (levels[name], name))
        for name in members:
            lines.append(f"| {levels[name]} | `{os.path.basename(name)}` | {purpose(name)} |")
    MAP.write_text("\n".join(lines) + "\n")


def main():
    uses = read_uses()
    found = problems(uses)
    for problem in found:
        print(problem, file=sys.stderr)
    if found:
        return 1
    if sys.argv[1:] == ["write"]:
        write_map(uses)
    levels = levels_and_circle(uses)[0]
    print(f"{len(uses)} components in {len(by_package(uses))} packages, {max(levels.values())} levels, no circles")
    return 0


if __name__ == "__main__":
    sys.exit(main())
