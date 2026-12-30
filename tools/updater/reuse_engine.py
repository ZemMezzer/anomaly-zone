"""Reuse only the verified Windows runtime from the latest published client."""
import hashlib
import io
import json
import os
from pathlib import Path
import re
from urllib.request import urlopen
from zipfile import ZipFile

from manifest import git

INPUTS = ("src", "sdk", "lib", "3rd party",
          "xrRazom/bin", ".gitmodules", ".gitattributes", "tools/updater/SteamBuild.ps1",
          "tools/updater/PrepareSteam.ps1", "tools/updater/sdk_payload.py",
          ".github/workflows/client-ci.yml")
ENGINE = "bin/NomadsDX11AVX.exe"
EDITOR = "bin/Nomads.Editor.exe"
STEAM = "bin/steam_api64.dll"


def engine_key(ref="HEAD"):
    # Git trees include all nested blobs and pinned submodule commits.
    return hashlib.sha256(git("ls-tree", "-z", ref, "--", *INPUTS)).hexdigest()


def fetch(url, limit):
    with urlopen(url, timeout=40) as response:
        data = response.read(limit + 1)
    if len(data) > limit:
        raise ValueError("Oversized release asset")
    return data


def restore(repo, key, root):
    release = json.loads(fetch(f"https://api.github.com/repos/{repo}/releases/latest", 2_000_000))
    assets = {a["name"]: a for a in release["assets"]}

    def asset(name):
        item = assets[name]
        url = item["browser_download_url"]
        if not url.startswith(f"https://github.com/{repo}/releases/download/"):
            raise ValueError("Unexpected release URL")
        data = fetch(url, 80_000_000)
        if item["digest"] != "sha256:" + hashlib.sha256(data).hexdigest():
            raise ValueError("Release asset checksum mismatch")
        return data

    manifest = json.loads(asset("client.json"))
    if manifest.get("engineKey") != key or manifest["format"] != 2:
        return False
    if release["tag_name"] != "client-" + manifest["version"]:
        raise ValueError("Unexpected release tag")
    items = {i["path"]: i for i in manifest["files"]}
    if manifest.get("editor"):
        items[EDITOR] = manifest["editor"]
    binaries = {}
    for pack in {items[name]["pack"] for name in (ENGINE, EDITOR, STEAM)}:
        if not re.fullmatch(r"runtime-\d+\.zip", pack):
            raise ValueError("Unexpected runtime pack")
        with ZipFile(io.BytesIO(asset(pack))) as archive:
            for name in (ENGINE, EDITOR, STEAM):
                item = items[name]
                if item["pack"] != pack:
                    continue
                if not 0 < archive.getinfo(name).file_size == item["size"] <= 64_000_000:
                    raise ValueError("Invalid runtime size")
                data = archive.read(name)
                if hashlib.sha256(data).hexdigest() != item["sha256"]:
                    raise ValueError("Runtime checksum mismatch")
                binaries[name] = data

    for name, dest in ((ENGINE, "_build/_game/bin_dbg/NomadsDX11AVX.exe"),
                       (EDITOR, "_build/_game/bin_dbg/Nomads.Editor.exe"),
                       (STEAM, "xrRazom/bin/steam_api64.dll")):
        path = root / dest
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_bytes(binaries[name])
    print("Reusing verified engine from", release["tag_name"])
    return True


if __name__ == "__main__":
    key = engine_key()
    print("Engine inputs:", key)
    try:
        hit = restore(os.environ["GITHUB_REPOSITORY"], key, Path.cwd())
    except Exception as exc:
        print("Engine reuse unavailable:", type(exc).__name__, str(exc))
        hit = False
    if not hit:
        print("Compiling engine from source")
    with open(os.environ["GITHUB_OUTPUT"], "a", encoding="utf-8") as out:
        print("hit=" + str(hit).lower(), file=out)
