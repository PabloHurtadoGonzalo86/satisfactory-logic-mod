#!/usr/bin/env python3
"""Copy the engine-independent core into the Unreal plugin, or check that the copy is current.

Unreal Build Tool only compiles sources inside the plugin's module folder, and the plugin folder is what gets
staged into the SML project (CI and the owner's PC alike), so the plugin carries a byte-for-byte copy of
core/include and core/src under Source/SatisfactoryLogic/Private/SlgCore/. core/ stays the single source of
truth: edit it there, then run this script.

  python3 -I scripts/sync_core_into_mod.py           # rewrite the copy
  python3 -I scripts/sync_core_into_mod.py --check   # exit 1 if the copy differs (CI)
"""
from __future__ import annotations

import argparse
import filecmp
import shutil
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
DEST = ROOT / "mod" / "SatisfactoryLogic" / "Source" / "SatisfactoryLogic" / "Private" / "SlgCore"
PAIRS = ((ROOT / "core" / "include", DEST / "include"), (ROOT / "core" / "src", DEST / "src"))
SUFFIXES = {".hpp", ".cpp"}


def listing(base: Path) -> set[Path]:
    return {p.relative_to(base) for p in base.rglob("*") if p.is_file() and p.suffix in SUFFIXES}


def differences() -> list[str]:
    out = []
    for src, dst in PAIRS:
        have = listing(dst) if dst.exists() else set()
        want = listing(src)
        out += ["missing " + str(dst / p) for p in sorted(want - have)]
        out += ["extra " + str(dst / p) for p in sorted(have - want)]
        out += ["differs " + str(dst / p) for p in sorted(want & have)
                if not filecmp.cmp(src / p, dst / p, shallow=False)]
    return out


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--check", action="store_true")
    args = parser.parse_args()
    if args.check:
        diff = differences()
        for line in diff:
            print(line)
        if diff:
            print("core copy in the plugin is stale: run python3 -I scripts/sync_core_into_mod.py")
            return 1
        print("core copy in the plugin is current")
        return 0
    for src, dst in PAIRS:
        if dst.exists():
            shutil.rmtree(dst)
        for rel in sorted(listing(src)):
            (dst / rel).parent.mkdir(parents=True, exist_ok=True)
            shutil.copyfile(src / rel, dst / rel)
    print("copied core into " + str(DEST.relative_to(ROOT)))
    return 0


if __name__ == "__main__":
    sys.exit(main())
