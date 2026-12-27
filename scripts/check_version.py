#!/usr/bin/env python3
"""Check that the version the plugin writes in the log at startup and in /logic help is the one in its .uplugin.

1.2.0 was first built with "version=1.1.0" left in the startup line.
"""
import json
import re
import sys
from pathlib import Path

PLUGIN = Path("mod/SatisfactoryLogic/SatisfactoryLogic.uplugin")
SOURCE = Path("mod/SatisfactoryLogic/Source/SatisfactoryLogic/Private/SatisfactoryLogic.cpp")
HELP = Path("mod/SatisfactoryLogic/Source/SatisfactoryLogic/Private/SatisfactoryLogicInternal.cpp")


def main(root="."):
    plugin = json.loads((Path(root) / PLUGIN).read_text(encoding="utf-8-sig"))
    logged = re.findall(r"event=StartupModule version=(\S+)", (Path(root) / SOURCE).read_text(encoding="utf-8"))
    helped = re.findall(r'TEXT\("Satisfactory Logic (\d+\.\d+\.\d+) - ', (Path(root) / HELP).read_text(encoding="utf-8"))
    found = {"VersionName": plugin["VersionName"], "SemVersion": plugin["SemVersion"],
             "startup log": logged[0] if len(logged) == 1 else None,
             "/logic help": helped[0] if len(helped) == 1 else None}
    same = len(set(found.values())) == 1
    print(", ".join(f"{name} {value}" for name, value in found.items()) + (": same" if same else ": NOT the same"))
    return 0 if same else 1


if __name__ == "__main__":
    sys.exit(main(*sys.argv[1:]))
