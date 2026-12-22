"""Build the DX11 AVX channel from this fork's Git tree and staged runtime."""
import hashlib
import json
from pathlib import Path
import sys
import zipfile
from zone_db import archives
from manifest import git, version
from reuse_engine import engine_key

def databases(content, base_updates):
    yield from archives(content)
    if base_updates is None:
        return
    if not (base_updates / "db").is_dir():
        raise ValueError("Expected a reviewed directory containing db/")
    allowed = {r["path"]:r for r in json.loads(Path(__file__).with_name("base.json").read_bytes())}
    for file in sorted((base_updates / "db").rglob("*")):
        if not file.is_file():
            continue
        name = file.relative_to(base_updates).as_posix()
        if name not in allowed or file.stat().st_size > 600_000_000:
            raise ValueError(name)
        data = file.read_bytes()
        if hashlib.sha256(data).hexdigest() != allowed[name]["sha256"]:
            yield name, name, data


def main(number, engine, gns, output, steam=False, base_updates=None):
    if output.exists() and version(number)<=version(json.loads(output.read_bytes())["version"]):
        raise ValueError("Increase the client version")
    version(number)
    commit=git("rev-parse","HEAD").decode().strip()
    dest=Path("_build")/("ip-"+number)
    dest.mkdir(parents=True,exist_ok=False)
    files={}
    for prefix in ("gamedata","client/gamedata","xrRazom/gamedata"):
        seen=set()
        for line in git("ls-tree","-rz",commit,prefix).split(b"\0")[:-1]:
            meta,p=line.decode().split("\t",1)
            if not meta.startswith("100"):
                raise ValueError(p)
            path="gamedata/"+p[len(prefix)+1:]
            if prefix=="xrRazom/gamedata" and path.startswith("gamedata/scripts/"):
                path="gamedata/scripts/"+path.split("/")[-1]
            key=path.lower()
            if key in ("gamedata/configs/localization.ltx","gamedata/configs/axr_options.ltx"):
                continue
            if key in seen:
                raise ValueError(path)
            seen.add(key)
            files[key]=(path,p)
    entries=[]
    def packs(group, pairs):
        archive=None
        total=count=0
        try:
            for path,source,data in pairs:
                if archive is None or group=="content" or total+len(data)>64000000:
                    if archive:
                        archive.close()
                    total=0
                    count+=1
                    if count>99:
                        raise ValueError("Too many packages")
                    name=f"{group}-{count:02}.zip"
                    archive=zipfile.ZipFile(dest/name,"x",zipfile.ZIP_DEFLATED,compresslevel=2)
                info=zipfile.ZipInfo(path)
                info.create_system=0
                archive.writestr(info,data,compress_type=zipfile.ZIP_DEFLATED,compresslevel=2)
                total+=len(data)
                entries.append(dict(path=path,source=source,pack=name,size=len(data),
                                    sha256=hashlib.sha256(data).hexdigest()))
        finally:
            if archive:
                archive.close()
    runtime={"AnomalyDX11AVX.exe":engine.read_bytes(),"GameNetworkingSockets.dll":gns.read_bytes()}
    if steam:
        if b"steam_api64.dll" not in runtime["AnomalyDX11AVX.exe"].lower():
            raise ValueError("Expected a Steam-enabled engine")
        runtime["steam_api64.dll"]=Path("xrRazom/bin/steam_api64.dll").read_bytes()
    if b"SetTraitHungerRate" not in runtime["AnomalyDX11AVX.exe"]:
        raise ValueError("Expected the fork's trait binding")
    for p in ["License.txt","NOTICE.txt"]+git("ls-tree","-r","--name-only",commit,"3rd party/licenses").decode().splitlines():
        runtime["licenses/"+Path(p).name]=git("show",commit+":"+p)
    packs("runtime",(("bin/"+k,"bin/"+k,v) for k,v in runtime.items()))
    import subprocess
    with subprocess.Popen(["git","cat-file","--batch"],stdin=subprocess.PIPE,stdout=subprocess.PIPE) as proc:
        def content():
            for path,src in sorted(files.values()):
                proc.stdin.write((commit+":"+src+"\n").encode())
                proc.stdin.flush()
                _,kind,size=proc.stdout.readline().split()
                data=proc.stdout.read(int(size))
                if kind!=b"blob" or len(data)!=int(size) or proc.stdout.read(1)!=b"\n":
                    raise ValueError(src)
                yield path,src,data
        packs("content",databases(content(),base_updates))
        proc.stdin.close()
    if proc.returncode:
        raise RuntimeError("git cat-file failed")
    sizes={p.name:p.stat().st_size for p in sorted(dest.glob("*.zip"))}
    payload=dict(format=2,version=number,commit=commit,packs=sizes,files=entries)
    payload["dbLayout"]=2
    if steam:
        payload['steamAppId'] = 41700
        payload['engineKey'] = engine_key(commit)
    output.write_text(json.dumps(payload,indent=2)+"\n",encoding="utf-8")
    print(commit,len(entries),"files",sum(sizes.values()),"compressed bytes",dest)

if __name__=="__main__":
    import argparse
    parser=argparse.ArgumentParser()
    parser.add_argument("number")
    parser.add_argument("engine",type=Path)
    parser.add_argument("gns",type=Path)
    parser.add_argument("output",type=Path,nargs="?",default=Path("updates/client.json"))
    parser.add_argument("--base-updates",type=Path)
    parser.add_argument("--steam",action="store_true")
    main(**vars(parser.parse_args()))
