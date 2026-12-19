#!/usr/bin/env python3
"""Report hard-coded sizes and colors in QML that bypass the Theme scale.

Reports only; exits 0. Run from the repository root:
    python tools/ui-scale-check.py [--detail]
Allowed literals follow desktop/ui/Theme.qml: text 12 13 14 15 18 22, corners 6 10 16.
"""
import re, sys, pathlib
ROOTS = ["desktop", "addons/library/ui"]
SKIP = {"Theme.qml"}
TEXT = {12, 13, 14, 15, 18, 22}
CORNER = {6, 10, 16}
rules = [
    ("font size", re.compile(r"pixelSize *: *(\d+)\b(?!\.)"), TEXT),
    ("radius", re.compile(r"\bradius *: *(\d+)\b(?![.\d])"), CORNER),
    ("color", re.compile(r'"#[0-9a-fA-F]{6,8}"'), None),
]
detail = "--detail" in sys.argv
totals = {}
for root in ROOTS:
    for path in sorted(pathlib.Path(root).rglob("*.qml")):
        if path.name in SKIP:
            continue
        for number, line in enumerate(path.read_text(encoding="utf-8").splitlines(), 1):
            for name, pattern, allowed in rules:
                for match in pattern.finditer(line):
                    if allowed is not None and int(match.group(1)) in allowed:
                        name_key = name + " (on scale, use the token)"
                    else:
                        name_key = name + (" off scale" if allowed is not None else " literal")
                    totals.setdefault(name_key, {}).setdefault(str(path), 0)
                    totals[name_key][str(path)] += 1
                    if detail:
                        print(f"{path}:{number}: {name_key}: {match.group(0)}")
for key in sorted(totals):
    files = totals[key]
    print(f"{key}: {sum(files.values())}")
    for path, count in sorted(files.items(), key=lambda x: -x[1])[:8]:
        print(f"    {count:4}  {path}")
