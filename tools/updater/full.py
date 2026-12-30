"""Build the DX11 AVX channel from this fork's Git tree and staged runtime."""
import hashlib
from itertools import chain
from web_runtime import runtime_files
import json
from pathlib import Path
import zipfile
from manifest import git, version
from reuse_engine import engine_key

def main(number, engine, gns, output, steam=False):
    if output.exists() and version(number)<=version(json.loads(output.read_bytes())["version"]):
        raise ValueError("Increase the client version")
    version(number)
    if not steam:
        raise ValueError("Steam runtime required")
    commit=git("rev-parse","HEAD").decode().strip()
    dest=Path("_build")/("ip-"+number)
    dest.mkdir(parents=True,exist_ok=False)
    entries=[]
    def packs(group, pairs, count=0):
        archive=None
        total=0
        try:
            for path,source,data in pairs:
                if archive is None or total+len(data)>64000000:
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
    runtime={"NomadsDX11AVX.exe":engine.read_bytes(),"GameNetworkingSockets.dll":gns.read_bytes()}
    runtime["Nomads.Editor.exe"]=engine.with_name("Nomads.Editor.exe").read_bytes()
    if steam:
        if b"steam_api64.dll" not in runtime["NomadsDX11AVX.exe"].lower():
            raise ValueError("Expected a Steam-enabled engine")
        runtime["steam_api64.dll"]=Path("xrRazom/bin/steam_api64.dll").read_bytes()
    if b"SetTraitHungerRate" not in runtime["NomadsDX11AVX.exe"]:
        raise ValueError("Expected the fork's trait binding")
    for p in ["License.txt","NOTICE.txt"]+git("ls-tree","-r","--name-only",commit,"3rd party/licenses").decode().splitlines():
        runtime["licenses/"+Path(p).name]=git("show",commit+":"+p)
    packs("runtime", chain((("bin/"+k,"bin/"+k,v) for k,v in runtime.items()), runtime_files()))
    sizes={p.name:p.stat().st_size for p in sorted(dest.glob("*.zip"))}
    # Older updaters reject unknown executables in files. Keep the game installable.
    editor = next(e for e in entries if e["path"] == "bin/Nomads.Editor.exe")
    payload=dict(format=2,version=number,commit=commit,packs=sizes,editor=editor,
                 files=[e for e in entries if e is not editor])
    payload["dbLayout"]=2
    payload["resourceFeed"]=1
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
    parser.add_argument("--steam",action="store_true")
    main(**vars(parser.parse_args()))
