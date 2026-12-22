"""Deterministic X-Ray archives, sorted after stock files in each resource directory."""
from collections import defaultdict
import hashlib
import struct
import zlib

HEADER = b"[header]\r\nauto_load = true\r\nentry_point = gamedata\r\nlevel_name = anomaly\r\nlevel_ver = 1.8\r\n"
LIMIT = 64_000_000


def chunk(kind, payload):
    return struct.pack("<II", kind, len(payload)) + payload


def db(items):
    prefix = chunk(666, HEADER)
    data = bytearray()
    index = bytearray()
    for name, blob in sorted(items):
        raw = name.replace("/", "\\").encode("ascii")
        if len(raw) > 235 or not raw or any(p in ("", ".", "..") for p in name.split("/")):
            raise ValueError(name)
        index.extend(struct.pack("<HIII", len(raw)+16, len(blob), len(blob), zlib.crc32(blob)))
        index.extend(raw)
        index.extend(struct.pack("<I", len(prefix)+8+len(data)))
        data.extend(blob)
    return prefix + chunk(0, data) + chunk(1, index)


def archives(content):
    groups = defaultdict(list)
    for path, _, blob in content:
        name = path[len("gamedata/"):].lower()
        kind = name.split("/")[0]
        if kind not in ("configs", "scripts", "shaders", "sounds", "meshes", "textures", "levels", "anims"):
            kind = "misc"
        if kind in ("meshes", "textures"):
            key = hashlib.sha256(name.encode("ascii")).hexdigest()
            kind += "_" + (key[:12] if len(blob) >= 10_000_000 else key[0])
        groups[kind].append((name, blob))
    for kind, items in sorted(groups.items()):
        category = kind.split("_")[0]
        folder = {"scripts": "configs", "anims": "meshes", "misc": "", "shaders": ""}.get(category, category)
        # X-Ray registers the last matching path. Sort after the original archives.
        path = "db/" + (folder + "/" if folder else "") + "zone_" + kind + ".db0"
        payload = db(items)
        if len(payload) > LIMIT:
            raise ValueError(f"Split the {kind} archive before publishing ({len(payload)} bytes)")
        yield path, path, payload
