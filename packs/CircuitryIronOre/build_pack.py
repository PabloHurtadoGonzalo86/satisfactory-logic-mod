#!/usr/bin/env python3
"""Build the ContentLib-only mod that makes every Circuitry (FicsitWiremod) recipe and its unlock
milestone cost only Iron Ore. No Unreal Engine needed (ContentLib docs, Tutorials/PublishMod).

Usage: python3 -I packs/CircuitryIronOre/build_pack.py [--out build] [--check]
  writes <out>/CircuitryIronOre.zip with Windows/, WindowsServer/, LinuxServer/ at the zip root.
  --check also re-reads the zip and validates every file.

Inputs (this folder): circuitry-recipes.txt, one recipe class path per line, listed from the
Circuitry 14.1.65 LinuxServer package. Patch files use CRLF: ContentLib reads the target line up to
CRLF (docs Tutorials/Troubleshooting, "Always Use CRLF Line Endings"; LF gave 0/218 on 2026-12-07).
"""
import argparse
import json
import re
import sys
import zipfile
from pathlib import Path

HERE = Path(__file__).resolve().parent
REFERENCE = "CircuitryIronOre"  # provisional: the ficsit.app mod reference is permanent, owner decides
VERSION = "1.0.0"
IRON_ORE = "/Game/FactoryGame/Resource/RawResources/OreIron/Desc_OreIron.Desc_OreIron_C"
RECIPE_SCHEMA = "https://raw.githubusercontent.com/budak7273/ContentLib_Documentation/main/JsonSchemas/CL_Recipe.json"
SCHEMATIC_SCHEMA = "https://raw.githubusercontent.com/budak7273/ContentLib_Documentation/main/JsonSchemas/CL_Schematic.json"
MILESTONE = "/FicsitWiremod/Schematics/Schem_Wiremod.Schem_Wiremod_C"
MILESTONE_ORE = 50
TARGETS = ("Windows", "WindowsServer", "LinuxServer")
PATH = re.compile(r"/FicsitWiremod/[\w/]+/(Recipe_\w+)\.(Recipe_\w+)_C")


def crlf(text):
    return text.replace("\r\n", "\n").replace("\n", "\r\n").encode("ascii")


def patch(target, body):
    # Patch syntax: first line is the class path with an extra leading slash (docs Features/Patching).
    return crlf("/" + target + "\n" + json.dumps(body, indent=2) + "\n")


def files():
    out = {}
    names = set()
    for line in (HERE / "circuitry-recipes.txt").read_text(encoding="ascii").splitlines():
        if not line.strip():
            continue
        match = PATH.fullmatch(line.strip())
        if not match or match.group(1) != match.group(2):
            raise SystemExit("bad recipe path: " + line)
        if match.group(1) in names:
            raise SystemExit("duplicate recipe: " + match.group(1))
        names.add(match.group(1))
        out["ContentLib/RecipePatches/%s.json" % match.group(1)] = patch(line.strip(), {
            "$schema": RECIPE_SCHEMA,
            "Ingredients": [{"Item": IRON_ORE, "Amount": 1}],
            "ClearIngredients": True,
        })
    out["ContentLib/SchematicPatches/Schematic_Schem_Wiremod.json"] = patch(MILESTONE, {
        "$schema": SCHEMATIC_SCHEMA,
        "Cost": [{"Item": IRON_ORE, "Amount": MILESTONE_ORE}],
        "ClearCost": True,
    })
    out["Config/PluginSettings.ini"] = crlf(
        "[StageSettings]\n+AdditionalNonUSFDirectories=Resources\n+AdditionalNonUSFDirectories=ContentLib\n")
    out[REFERENCE + ".uplugin"] = crlf(json.dumps({
        "FileVersion": 3,
        "Version": 1,
        "VersionName": VERSION,
        "SemVersion": VERSION,
        "FriendlyName": "Circuitry: Iron Ore Recipes",
        "Description": "Every Circuitry building costs 1 Iron Ore and its HUB milestone costs 50 Iron Ore. "
                       "ContentLib patches only; ships none of Circuitry's files.",
        "Category": "Modding",
        "CreatedBy": "PabloHurtadoGonzalo86",
        "CreatedByURL": "https://github.com/PabloHurtadoGonzalo86/satisfactory-logic-mod",
        "MarketplaceURL": "",
        "CanContainContent": True,
        "IsBetaVersion": False,
        "IsExperimentalVersion": False,
        "Installed": False,
        "Plugins": [
            {"Name": "SML", "Enabled": True, "SemVersion": "^3.12.1"},
            {"Name": "ContentLib", "Enabled": True, "SemVersion": "^1.10.0"},
            {"Name": "FicsitWiremod", "Enabled": True, "SemVersion": "^14.1.65"},
        ],
        "GameVersion": ">=520140",
    }, indent="\t") + "\n")
    return out, len(names)


def check(zip_path, expected):
    with zipfile.ZipFile(zip_path) as archive:
        names = archive.namelist()
        roots = {name.split("/", 1)[0] for name in names}
        assert roots == set(TARGETS), roots
        for target in TARGETS:
            for rel, data in expected.items():
                got = archive.read(target + "/" + rel)
                assert got == data, rel
                assert b"\n" not in got.replace(b"\r\n", b""), "LF-only line in " + rel
                if rel.endswith(".json"):
                    json.loads(got.decode("ascii").split("\r\n", 1)[1])
            uplugin = json.loads(archive.read(target + "/" + REFERENCE + ".uplugin"))
            assert uplugin["SemVersion"] == VERSION and uplugin["Version"] == 1
        assert len(names) == len(TARGETS) * len(expected), len(names)


def main():
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--out", default=str(HERE.parent.parent / "build"))
    parser.add_argument("--check", action="store_true")
    args = parser.parse_args()
    content, recipes = files()
    out = Path(args.out)
    out.mkdir(parents=True, exist_ok=True)
    zip_path = out / (REFERENCE + ".zip")
    with zipfile.ZipFile(zip_path, "w", zipfile.ZIP_DEFLATED) as archive:
        for target in TARGETS:
            for rel in sorted(content):
                info = zipfile.ZipInfo(target + "/" + rel, date_time=(2026, 12, 7, 0, 0, 0))
                info.compress_type = zipfile.ZIP_DEFLATED
                info.external_attr = 0o644 << 16
                archive.writestr(info, content[rel])
    if args.check:
        check(zip_path, content)
    print("%s: %d recipe patches + 1 schematic patch, targets %s%s"
          % (zip_path, recipes, ",".join(TARGETS), ", checked" if args.check else ""))
    return 0


if __name__ == "__main__":
    sys.exit(main())
