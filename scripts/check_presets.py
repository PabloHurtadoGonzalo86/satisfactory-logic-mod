#!/usr/bin/env python3
"""Check the built-in /logic presets in the plugin source.

Every %k in a preset line must name a part made by an earlier line of the same preset (add, sensor or actuator),
and every $n must be one of the preset's arguments. Import counts %k over made parts only, so a %k counted by line
position breaks the preset (the bug fixed in the 0.6 review).
"""
import re
import sys
from pathlib import Path

SOURCE = Path("mod/SatisfactoryLogic/Source/SatisfactoryLogic/Private/SatisfactoryLogicSubsystem.cpp")
MAKES = ("add", "sensor", "actuator")


def presets(text):
    start = text.index("const TArray<FSlgPreset>& Presets()")
    body = text[start:text.index("return List;", start)]
    for match in re.finditer(r'\{\s*TEXT\("([^"]+)"\),\s*TEXT\("([^"]*)"\),\s*TEXT\("[^"]*"\),\s*\{(.*?)\}\s*\}', body, re.S):
        name, arguments, lines = match.group(1), match.group(2), match.group(3)
        yield name, arguments.split(), re.findall(r'TEXT\("([^"]*)"\)', lines)


def main(root="."):
    text = (Path(root) / SOURCE).read_text(encoding="utf-8")
    problems = []
    count = 0
    for name, arguments, lines in presets(text):
        count += 1
        made = 0
        for line in lines:
            for k in (int(k) for k in re.findall(r"%(\d+)", line)):
                if not 1 <= k <= made:
                    problems.append(f"{name}: '{line}' uses %{k}, but only {made} parts are made before it")
            for n in (int(n) for n in re.findall(r"\$(\d)", line)):
                if not 1 <= n <= len(arguments):
                    problems.append(f"{name}: '{line}' uses ${n}, but the preset takes {len(arguments)} arguments")
            if line.split()[0] in MAKES:
                made += 1
    if count == 0:
        problems.append("no presets found: the parser no longer matches the source")
    for problem in problems:
        print(problem)
    print(f"{count} presets checked: {len(problems)} problem(s)")
    return 1 if problems else 0


if __name__ == "__main__":
    sys.exit(main(*sys.argv[1:]))
