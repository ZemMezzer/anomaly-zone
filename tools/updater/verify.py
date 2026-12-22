"""Verify the client artifact against its manifest and the current engine build."""
import hashlib
import json
from pathlib import Path
import sys
import re
import struct
import zlib
from zipfile import ZipFile


def check_db(data, names):
    view = memoryview(data)
    pos = 0
    chunks = {}
    for kind in (666, 0, 1):
        tag, size = struct.unpack_from("<II", view, pos)
        if tag != kind or pos+8+size > len(view):
            raise ValueError("Invalid X-Ray chunk")
        pos += 8
        chunks[tag] = view[pos:pos+size]
        if tag == 0:
            start = pos
        pos += size
    if pos != len(data) or b"entry_point = gamedata" not in bytes(chunks[666]):
        raise ValueError("Invalid database header")
    table = chunks[1]
    pos = 0
    while pos < len(table):
        length, size, packed, crc = struct.unpack_from("<HIII", table, pos)
        end = pos + 2 + length
        if length <= 16 or end > len(table):
            raise ValueError("Invalid database directory")
        path = bytes(table[pos+14:end-4]).decode("ascii").lower().replace("\\", "/")
        ptr, = struct.unpack_from("<I", table, end-4)
        if (path in names or any(part in ("", ".", "..") for part in path.split("/"))
                or ptr < start or ptr + size > start + len(chunks[0]) or packed != size
                or zlib.crc32(view[ptr:ptr+size]) != crc):
            raise ValueError("Invalid or duplicate game resource " + path)
        names.add(path)
        pos = end


def check(folder, commit, engine, steam=False):
    manifest = json.loads((folder / "client.json").read_bytes())
    if manifest.get("dbLayout") != 2 or manifest["format"] != 2 or manifest["commit"] != commit:
        raise ValueError("Unexpected manifest revision")
    base = {r["path"] for r in json.loads(Path(__file__).with_name("base.json").read_bytes()) if r["path"].startswith("db/")}
    entries = {}
    names = set()
    for item in manifest["files"]:
        path = item["path"]
        if (path.casefold() in names or (path not in base and not path.startswith("bin/") and not re.fullmatch(
                r"db/(?:configs/zone_(?:configs|scripts)|meshes/zone_(?:anims|meshes_[0-9a-f]+)|"
                r"textures/zone_textures_[0-9a-f]+|sounds/zone_sounds|levels/zone_levels|zone_(?:misc|shaders))\.db0", path))
                or "\\" in path or ":" in path or any(p in ("", ".", "..") for p in path.split("/"))):
            raise ValueError(f"Invalid or duplicate target {path}")
        names.add(path.casefold())
        entries[path] = item
    exe = "bin/AnomalyDX11AVX.exe"
    if entries[exe]["sha256"] != hashlib.sha256(engine.read_bytes()).hexdigest():
        raise ValueError("Packaged engine differs from build output")
    for path in ("bin/GameNetworkingSockets.dll", "db/configs/zone_scripts.db0",
                 "db/configs/zone_configs.db0", "bin/licenses/License.txt"):
        if path not in entries:
            raise ValueError(f"Missing required file {path}")
    if steam:
        if manifest.get("steamAppId") != 41700:
            raise ValueError("Missing Call of Pripyat launch context")
        if entries["bin/steam_api64.dll"]["sha256"] != "e6d9bafb9a41e42fba7b21553db49f8719027af3f0deb23ff86cfc44d60e776d":
            raise ValueError("Unexpected Steam runtime")
        if "bin/steam_appid.txt" in entries:
            raise ValueError("Do not ship a development Steam App ID override")
    for path in entries:
        if path.lower().endswith((".lib", ".pdb", ".zip")) or (path.lower().endswith(".h") and not path.startswith("gamedata/shaders/")):
            raise ValueError(f"Unexpected build input {path}")
    packs = manifest["packs"]
    if set(packs) != {p.name for p in folder.glob("*.zip")}:
        raise ValueError("Archive list mismatch")
    resources = set()
    for name, size in packs.items():
        archive = folder / name
        limit = 605000000 if any(f["pack"] == name and f["path"] in base for f in manifest["files"]) else 67000000
        if archive.stat().st_size != size or not 0 < size <= limit:
            raise ValueError(f"Invalid archive size for {name}")
        with ZipFile(archive) as package:
            if name.startswith("content-") and len(package.infolist()) != 1:
                raise ValueError("Expected one database per download")
            for member in package.infolist():
                expected = entries.pop(member.filename)
                data = package.read(member)
                if member.filename.startswith("db/") and member.filename not in base:
                    check_db(data, resources)
                if (expected["pack"] != name or expected["size"] != member.file_size
                        or hashlib.sha256(data).hexdigest() != expected["sha256"]):
                    raise ValueError(f"Invalid file {member.filename}")
    required = {"scripts/xrr_core.script", "scripts/zone_traits.script",
                "configs/creatures/monsters.ltx",
                "configs/misc/squad_descr/squad_descr_default_mutants.ltx",
                "configs/prefetch/prefetch_single_big.ltx",
                "configs/prefetch/prefetch_single_uncut.ltx"}
    if required - resources:
        raise ValueError(f"Missing required game files: {sorted(required - resources)}")
    mount = Path(__file__).resolve().parents[2] / "src/xrCore/CopResources.inc"
    shared = {json.loads(line.rstrip(",")).split("\t")[0].lower().replace("\\", "/")
              for line in mount.read_text(encoding="ascii").splitlines()}
    if resources & shared:
        raise ValueError(f"Conflicting Steam resources: {sorted(resources & shared)}")
    if entries:
        raise ValueError(f"Missing files: {list(entries)[:5]}")
    print(f"Verified {len(names)} files across {len(packs)} packages")


if __name__ == "__main__":
    check(Path(sys.argv[1]), sys.argv[2], Path(sys.argv[3]), "--steam" in sys.argv[4:])
