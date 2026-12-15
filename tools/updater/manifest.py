"""Generate a pinned client manifest from committed game files, never the live install."""
import hashlib
import json
from pathlib import Path
import re
import subprocess
import sys

def git(*args):
    return subprocess.check_output(["git", *args])

def version(s):
    if not re.fullmatch(r"(0|[1-9]\d*)\.(0|[1-9]\d*)\.(0|[1-9]\d*)", s):
        raise ValueError("Expected major.minor.patch")
    return tuple(map(int, s.split(".")))

def main(number, output):
    v = version(number)
    if output.exists() and v <= version(json.loads(output.read_text())["version"]):
        raise ValueError("Increase the version for each published manifest")
    commit = git("rev-parse","HEAD").decode().strip()
    files = {}
    # The installed xrRazom runtime owns its companion files. Only ship the fork overlay.
    overlay=set(git("diff","--name-only","-z","46fcef982bf7c04e729762c5a61f356127cb530a",commit,
                    "--","xrRazom/gamedata").decode().split("\0"))
    for prefix in ("client/gamedata", "xrRazom/gamedata"):
        records = git("ls-tree","-rz",commit,prefix).split(b"\0")
        if len(records) < 2:
            raise ValueError("Missing source folder " + prefix)
        seen=set()
        for record in records[:-1]:
            metadata, source = record.decode().split("\t",1)
            if source.startswith("xrRazom/") and source not in overlay:
                continue
            if source=="client/gamedata/configs/localization.ltx":
                continue
            mode,kind,oid = metadata.split()
            if mode not in ("100644","100755") or kind!="blob":
                raise ValueError(source)
            path = source[len(prefix)+1:]
            if prefix=="xrRazom/gamedata" and path.startswith("scripts/"):
                path = "scripts/"+path.split("/")[-1]
            key = path.lower()
            if key in seen:
                raise ValueError("Duplicate staged path " + path)
            seen.add(key)
            files[key]=(path,source,oid)
    entries=[]
    with subprocess.Popen(["git","cat-file","--batch"],stdin=subprocess.PIPE,stdout=subprocess.PIPE) as gitcat:
        for path,source,oid in sorted(files.values()):
            gitcat.stdin.write((oid+"\n").encode())
            gitcat.stdin.flush()
            sha,kind,size=gitcat.stdout.readline().split()
            data=gitcat.stdout.read(int(size))
            if sha.decode()!=oid or len(data)!=int(size) or gitcat.stdout.read(1)!=b"\n":
                raise IOError(source)
            entries.append(dict(path=path,source=source,sha256=hashlib.sha256(data).hexdigest(),
                                size=len(data)))
        gitcat.stdin.close()
    if gitcat.returncode:
        raise RuntimeError("git cat-file failed")
    payload=dict(format=1,version=number,commit=commit,files=entries)
    output.parent.mkdir(parents=True,exist_ok=True)
    output.write_text(json.dumps(payload,indent=2)+"\n",encoding="utf-8")
    print(number,commit,len(entries),"files",sum(e["size"] for e in entries),"bytes")

if __name__=="__main__":
    main(sys.argv[1],Path(sys.argv[2] if len(sys.argv)>2 else "updates/stable.json"))
