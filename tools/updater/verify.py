"""Verify the client artifact against its manifest and the current engine build."""
import hashlib
from web_runtime import WEB, CEF
import json
from pathlib import Path
import sys
import re
from zipfile import ZipFile


def check(folder, commit, engine, steam=False):
    manifest = json.loads((folder / "client.json").read_bytes())
    if manifest.get("dbLayout") != 2 or manifest["format"] != 2 or manifest["commit"] != commit:
        raise ValueError("Unexpected manifest revision")
    if manifest.get("resourceFeed") != 1 or not steam:
        raise ValueError("Expected a runtime-only Steam release")
    entries = {}
    names = set()
    if manifest["editor"]["path"] != "bin/Nomads.Editor.exe":
        raise ValueError("Expected a separate editor entry")
    for item in [*manifest["files"], manifest["editor"]]:
        path = item["path"]
        if path.casefold() in names or path not in WEB and not re.fullmatch(
                r"bin/(?:NomadsDX11AVX\.exe|Nomads\.Editor\.exe|GameNetworkingSockets\.dll|steam_api64\.dll|licenses/[A-Za-z0-9_. #+-]+\.txt)", path):
            raise ValueError(f"Invalid or duplicate target {path}")
        names.add(path.casefold())
        entries[path] = item
    if "webui\\NomadsWeb.exe".encode("utf-16-le") not in engine.read_bytes():
        raise ValueError("Engine lacks the dedicated WebUI helper path")
    protocol = "--amber-host-v2".encode("utf-16-le")
    if protocol not in engine.read_bytes() or protocol not in WEB["bin/webui/NomadsWeb.exe"].read_bytes():
        raise ValueError("AmberUI requires matching v2 engine and helper binaries")
    if b"steam_api64.dll" in WEB["bin/webui/NomadsWeb.exe"].read_bytes().lower():
        raise ValueError("WebUI must not depend on Steam")
    for path, src in WEB.items():
        if path not in entries or entries[path]["sha256"] != hashlib.sha256(src.read_bytes()).hexdigest():
            raise ValueError(f"Missing or incorrect WebUI file: {path}")
    exe = "bin/NomadsDX11AVX.exe"
    editor = engine.with_name("Nomads.Editor.exe").read_bytes()
    if not editor.startswith(b"MZ") or entries.get("bin/Nomads.Editor.exe",{}).get("sha256") != hashlib.sha256(editor).hexdigest():
        raise ValueError("Missing or incorrect Nomads.Editor.exe")
    if entries[exe]["sha256"] != hashlib.sha256(engine.read_bytes()).hexdigest():
        raise ValueError("Packaged engine differs from build output")
    for path in ("bin/GameNetworkingSockets.dll","bin/licenses/License.txt"):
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
    entries_cef_pack = entries[CEF]["pack"]
    packs = manifest["packs"]
    if set(packs) != {p.name for p in folder.glob("*.zip")}:
        raise ValueError("Archive list mismatch")
    for name, size in packs.items():
        archive = folder / name
        if not re.fullmatch(r"runtime-[0-9]{2}\.zip", name):
            raise ValueError(name)
        limit = 330_000_000 if name == entries_cef_pack else 67_000_000
        if archive.stat().st_size != size or not 0 < size <= limit:
            raise ValueError(f"Invalid archive size for {name}")
        with ZipFile(archive) as package:
            for member in package.infolist():
                expected = entries.pop(member.filename)
                data = package.read(member)
                if (expected["pack"] != name or expected["size"] != member.file_size
                        or hashlib.sha256(data).hexdigest() != expected["sha256"]):
                    raise ValueError(f"Invalid file {member.filename}")
    if entries:
        raise ValueError(f"Missing files: {list(entries)[:5]}")
    print(f"Verified {len(names)} files across {len(packs)} packages")


if __name__ == "__main__":
    check(Path(sys.argv[1]), sys.argv[2], Path(sys.argv[3]), "--steam" in sys.argv[4:])
