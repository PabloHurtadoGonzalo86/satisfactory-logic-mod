#!/usr/bin/env python3
"""Check every ContentLib JSON of every plugin in mod/ against the game's real object paths.

Usage: python3 -I scripts/check_contentlib_paths.py [repo root]
- RecipePatches/*.json: line 1 is "/" + the object path of the recipe to patch; it must exist in the game.
- Every "Item" (ingredient, product, schematic cost) and every schematic "Recipes" entry must exist, either as a
  full object path or as a short class name (Desc_OreIron, Desc_OreIron_C, Recipe_PowerSwitch_C).
- Every file uses CRLF (ContentLib does not parse LF patch files).
The list of real paths is tools/game_index/object-paths-CL<changelist>.txt (the newest one), taken from the
game's .utoc with tools/game_index/utoc_paths.py. Exits 1 on any problem.
"""
import json
import sys
from pathlib import Path


def load_index(root):
    lists = sorted((root / "tools/game_index").glob("object-paths-CL*.txt"),
                   key=lambda p: int(p.stem.rsplit("CL", 1)[1]))
    if not lists:
        raise SystemExit("no tools/game_index/object-paths-CL*.txt")
    paths = {line.strip() for line in lists[-1].read_text().splitlines()
             if line.strip() and not line.startswith("#")}
    classes = {p.rsplit(".", 1)[1] for p in paths}
    return lists[-1].name, paths, classes


# 0.9: classes the mod itself defines in C++ have no asset, so they are not in the game's object list.
NATIVE_PREFIX = "/Script/SatisfactoryLogic."


def known(ref, paths, classes):
    if ref.startswith(NATIVE_PREFIX):
        return len(ref) > len(NATIVE_PREFIX)
    if ref.startswith("/"):
        return ref in paths
    return ref in classes or ref + "_C" in classes


def main(root):
    index_name, paths, classes = load_index(root)
    problems = []
    files = sorted((root / "mod").glob("*/ContentLib/**/*.json"))
    for f in files:
        rel = f.relative_to(root)
        raw = f.read_bytes()
        if b"\n" in raw.replace(b"\r\n", b""):
            problems.append("%s: has LF line endings, ContentLib needs CRLF" % rel)
        text = raw.decode("utf-8-sig")
        body = text
        if f.parent.name.endswith("Patches"):
            first, _, body = text.partition("\n")
            target = first.strip()
            if not target.startswith("//") or not known(target[1:], paths, classes):
                problems.append("%s: patch target %r is not in %s" % (rel, target, index_name))
        try:
            data = json.loads(body)
        except ValueError as error:
            problems.append("%s: invalid JSON (%s)" % (rel, error))
            continue
        refs = [x.get("Item") for key in ("Ingredients", "Products", "Cost") for x in data.get(key, [])]
        refs += list(data.get("Recipes", []))
        for ref in refs:
            if not isinstance(ref, str) or not known(ref, paths, classes):
                problems.append("%s: %r is not in %s" % (rel, ref, index_name))
    for p in problems:
        print("::error::" + p)
    print("%d ContentLib files checked against %s: %d problem(s)" % (len(files), index_name, len(problems)))
    return 1 if problems else 0


if __name__ == "__main__":
    sys.exit(main(Path(sys.argv[1] if len(sys.argv) > 1 else ".").resolve()))
