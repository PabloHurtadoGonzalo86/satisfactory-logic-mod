#!/usr/bin/env python3
"""Make sure every target folder in an Alpakit multi-target zip carries the plugin's ContentLib/ JSON files.

Usage: python3 -I scripts/add_contentlib_to_zip.py <plugin dir> <zip>
Alpakit writes one zip per target (<Plugin>-Windows.zip, <Plugin>-LinuxServer.zip) with <Plugin>.uplugin at the
root; older layouts put each target in a top-level folder. Every root that holds <Plugin>.uplugin (the zip root or
a top-level folder) gets <root>/ContentLib/... replaced by
<plugin dir>/ContentLib (whatever the packager staged there, e.g. via Config/FilterPlugin.ini, is dropped), so an
existing zip can be refreshed with new JSON without rebuilding. Bytes are copied as-is: ContentLib needs CRLF in
patch files. Exits 1 if no such root is found.

The packaged <Plugin>.uplugin also gets a ContentLib dependency (DEPENDENCY below) so SMM installs it. It is
added here and not in the source .uplugin because the CI's Unreal project has no ContentLib plugin to resolve.
"""
import json
import os
import sys
import tempfile
import zipfile
from pathlib import Path

DEPENDENCY = {"Name": "ContentLib", "Enabled": True, "SemVersion": "^1.10.0"}


def with_dependency(raw):
    descriptor = json.loads(raw.decode("utf-8-sig"))
    plugins = descriptor.setdefault("Plugins", [])
    if not any(p.get("Name") == DEPENDENCY["Name"] for p in plugins):
        plugins.append(dict(DEPENDENCY))
    return (json.dumps(descriptor, indent="\t") + "\n").encode("utf-8")


def main(plugin_dir, zip_path):
    plugin_dir, zip_path = Path(plugin_dir), Path(zip_path)
    uplugin = plugin_dir.name + ".uplugin"
    sources = sorted(p for p in (plugin_dir / "ContentLib").rglob("*") if p.is_file())
    if not sources:
        raise SystemExit("no ContentLib files under " + str(plugin_dir))
    fd, tmp = tempfile.mkstemp(suffix=".zip", dir=zip_path.parent)
    os.close(fd)
    added = 0
    with zipfile.ZipFile(zip_path) as zin:
        names = zin.namelist()
        # "" is the zip root (per-target zip); "Folder/" is a target folder (multi-target zip).
        roots = sorted({n[: -len(uplugin)] for n in names
                        if n == uplugin or (n.count("/") == 1 and n.endswith("/" + uplugin))})
        if not roots:
            os.unlink(tmp)
            raise SystemExit("no " + uplugin + " at the root or in a top-level folder of " + str(zip_path))
        with zipfile.ZipFile(tmp, "w", zipfile.ZIP_DEFLATED) as zout:
            stale = tuple(root + "ContentLib/" for root in roots)
            plugin_files = {root + uplugin for root in roots}
            for info in zin.infolist():
                if info.filename.startswith(stale):
                    continue
                data = zin.read(info.filename)
                if info.filename in plugin_files:
                    data = with_dependency(data)
                zout.writestr(info, data)
            for root in roots:
                for src in sources:
                    zout.writestr(root + src.relative_to(plugin_dir).as_posix(), src.read_bytes())
                    added += 1
    os.replace(tmp, zip_path)
    print("roots: %s; ContentLib files written: %d" % (", ".join(r or "<zip root>" for r in roots), added))


if __name__ == "__main__":
    if len(sys.argv) != 3:
        raise SystemExit(__doc__)
    main(sys.argv[1], sys.argv[2])
