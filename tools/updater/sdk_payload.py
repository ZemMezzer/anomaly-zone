"""Prepare only the Windows build inputs for encrypted Actions secrets."""
import base64
import hashlib
import io
import lzma
import os
from pathlib import Path
import re
import sys
import zipfile

HEADERS = re.compile(r"sdk/public/steam/[a-zA-Z0-9_]+\.h")
RUNTIME = re.compile(r"sdk/redistributable_bin/win64/steam_api64\.(lib|dll)")
PREFIX = "AZ_SDK165_"
WIDTH = 28000

def inputs(source):
    data = io.BytesIO()
    with zipfile.ZipFile(source) as sdk, zipfile.ZipFile(data, "w") as payload:
        for name in sorted(sdk.namelist()):
            if HEADERS.fullmatch(name) or RUNTIME.fullmatch(name):
                payload.writestr(zipfile.ZipInfo(name), sdk.read(name))
    return lzma.compress(data.getvalue())

def split(raw):
    b64 = base64.b64encode(raw).decode("ascii")
    return {f"{PREFIX}{i//WIDTH+1:02d}": b64[i:i+WIDTH] for i in range(0,len(b64),WIDTH)}

def restore(raw, expected, root):
    if hashlib.sha256(raw).hexdigest() != expected:
        raise ValueError("Steamworks build inputs are missing or invalid")
    with zipfile.ZipFile(io.BytesIO(lzma.decompress(raw))) as sdk:
        for item in sdk.namelist():
            name = Path(item).name
            if HEADERS.fullmatch(item):
                out = root / "3rd party/gns/include/steam" / name
            elif RUNTIME.fullmatch(item):
                out = root / ("xrRazom/bin" if name.endswith(".dll") else "3rd party/steamworks/lib/x64") / name
            else:
                raise ValueError("Unexpected file in SDK build inputs")
            out.parent.mkdir(parents=True,exist_ok=True)
            out.write_bytes(sdk.read(item))

if __name__=="__main__":
    chunks = [os.environ.pop(k) for k in sorted(os.environ) if k.startswith(PREFIX)]
    restore(base64.b64decode("".join(chunks),validate=True),sys.argv[1],Path.cwd())
