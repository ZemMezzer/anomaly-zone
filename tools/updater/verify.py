"""Verify the client artifact against its manifest and the current engine build."""
import hashlib
import json
from pathlib import Path
import sys
from zipfile import ZipFile


def check(folder, commit, engine):
    manifest = json.loads((folder / "client.json").read_bytes())
    if manifest["format"] != 2 or manifest["commit"] != commit:
        raise ValueError("Unexpected manifest revision")
    entries = {}
    names = set()
    for item in manifest["files"]:
        path = item["path"]
        if (path.casefold() in names or not path.startswith(("bin/", "gamedata/"))
                or "\\" in path or ":" in path or any(p in ("", ".", "..") for p in path.split("/"))):
            raise ValueError(f"Invalid or duplicate target {path}")
        names.add(path.casefold())
        entries[path] = item
    exe = "bin/AnomalyDX11AVX.exe"
    if entries[exe]["sha256"] != hashlib.sha256(engine.read_bytes()).hexdigest():
        raise ValueError("Packaged engine differs from build output")
    for path in ("bin/GameNetworkingSockets.dll", "gamedata/scripts/xrr_core.script",
                 "gamedata/scripts/zone_traits.script", "bin/licenses/License.txt"):
        if path not in entries:
            raise ValueError(f"Missing required file {path}")
    packs = manifest["packs"]
    if set(packs) != {p.name for p in folder.glob("*.zip")}:
        raise ValueError("Archive list mismatch")
    for name, size in packs.items():
        archive = folder / name
        if archive.stat().st_size != size or not 0 < size <= 67000000:
            raise ValueError(f"Invalid archive size for {name}")
        with ZipFile(archive) as package:
            for member in package.infolist():
                expected = entries.pop(member.filename)
                if (expected["pack"] != name or expected["size"] != member.file_size
                        or hashlib.sha256(package.read(member)).hexdigest() != expected["sha256"]):
                    raise ValueError(f"Invalid file {member.filename}")
    if entries:
        raise ValueError(f"Missing files: {list(entries)[:5]}")
    print(f"Verified {len(names)} files across {len(packs)} packages")


if __name__ == "__main__":
    check(Path(sys.argv[1]), sys.argv[2], Path(sys.argv[3]))
