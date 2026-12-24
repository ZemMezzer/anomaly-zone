"""Run from tools with Python 3.10+. Defaults to staging in the dedicated icon profile."""
from pathlib import Path
from collections import Counter
import argparse,subprocess,os,time,re,struct,json,hashlib
tools=Path(__file__).resolve().parent
ap=argparse.ArgumentParser()
ap.add_argument('game',type=Path)
ap.add_argument('--exe',default='NomadsDX11AVX.exe')
ap.add_argument('--all',action='store_true',help='Include already exported outfits and helmets')
ap.add_argument('--png',action='store_true',help='Also encode large PNG previews')
ap.add_argument('--install',action='store_true',help='Install validated atlases in the target game')
args=ap.parse_args()
game=args.game.resolve()
work=game/'IconStudioQA'
work.mkdir(exist_ok=True)
out=work/'icon_render'
out.mkdir(exist_ok=True)
if not (game/'iconstudio.ltx').is_file() or not re.search(rb'(?im)^\$app_data_root\$\s*=.*\|\s*IconStudioQA\\\s*$',(game/'iconstudio.ltx').read_bytes()):
    raise SystemExit('Need iconstudio.ltx pointing to IconStudioQA')
def run(flag):
    cmd=[str(game/'bin'/args.exe),'-fsltx','iconstudio.ltx','-render_icons','-nosplash','-silent_error_mode']
    if flag:cmd.append(flag)
    return subprocess.run(cmd,cwd=game,env=dict(os.environ,SteamAppId='41700'),timeout=1200).returncode
start=time.perf_counter()
if run('-icons_catalog'):raise SystemExit('Cannot read game settings')
catalog=(work/'icon_catalog.tsv').read_text(encoding='cp1251',errors='replace').splitlines()
items={}
for line in catalog:
    row=line.split('\t',15)
    row=row[:15]+row[15].rsplit('\t',3)
    assert len(row)==19,line
    items[row[0]]=row
views={}
for name in ['render','outfits','headgear','angles']:
    path=tools/f'icon_{name}.ltx'
    if not path.exists() and name=='angles':continue
    for line in path.read_text(encoding='utf-8-sig').splitlines():
        parts=line.split(';')[0].split()
        if parts:views[parts[0]]=' '.join(parts[1:])
mesh_views={}
for line in (tools/'icon_visuals.ltx').read_text(encoding='utf-8-sig').splitlines():
    fields=line.split(';')[0].split()
    if fields:mesh_views[fields[0]]=' '.join(fields[1:])
def skip(k,r):
    if k.startswith(('mp_','tch_','gl_fake','gl_test','anim_','ammo_knife','wpn_fake_')):return 'internal'
    if r[4] in ('','-') or min(int(r[5]),int(r[6]))<1:return 'no visual/grid'
    if not args.all and (k in protected):return 'previous'
    if r[2]=='w_base' and k!='wpn_upd':return 'world'
    if k.endswith(('_blow','_for_nps')) or k in ('ammo_binoc','addon','mutant_part_general_meat','custom_script_object','booster','booster_multi','booster_script','stick_bred','stick_kolbasa','stick_kolbasa_bred','hand_radio_r'):return 'internal'
    return ''
protected={l.split()[0] for name in ('outfits','headgear') for l in (tools/f'icon_{name}.ltx').read_text().splitlines() if l.strip() and not l.startswith(';')}
groups={};keys={};skipped={}
for k,r in sorted(items.items()):
    reason=skip(k,r)
    if reason: skipped[k]=reason;continue
    assert re.fullmatch('[a-zA-Z0-9_.-]+',k) and '..' not in k,k
    stem=r[4].lower().replace('\\','/').split('/')[-1].removesuffix('.ogf')
    pose=views.setdefault(k,mesh_views.get(stem,''))
    model=r[14] if pose.startswith(('portrait','framed')) else r[4]
    signature=(model.lower().removesuffix('.ogf'),r[1],*r[5:7],*r[10:14],r[18]!='-',pose)
    keys[k]=groups.setdefault(signature,k)
targets=set(groups.values())
# WP_BINOC forces a side view. Use the same mesh and grid via its animation
# section for the export only, keeping inventory keys and atlas ordering stable.
render_keys={}
for k in targets:
    if items[k][1]=='WP_BINOC' and items[k][4:7]==items['anim_binoc'][4:7]:
        render_keys[k]='anim_binoc'


manifest=work/'icon_render.ltx'
before=manifest.read_bytes() if manifest.is_file() else None
try:
    manifest.write_text(''.join((render_keys.get(k,k)+' '+views.get(k,'')).strip()+'\n' for k in sorted(targets)),encoding='ascii')
    rc=run('' if args.png else '-icons_dds')
finally:
    if before is None:manifest.unlink(missing_ok=True)
    else:manifest.write_bytes(before)
log=max((work/'logs').glob('*.log'),key=lambda p:p.stat().st_mtime).read_text(encoding='cp1251',errors='replace')
saved=set(re.findall(r'\[icons\] ([\w.-]+) \d+x\d+ \(',log))
for k,source in render_keys.items():
    if source in saved:
        for ext in (['dds','png'] if args.png else ['dds']):
            (out/(k+'.'+ext)).write_bytes((out/(source+'.'+ext)).read_bytes())
        saved.add(k)
saved.intersection_update(targets)
missing=targets-saved
print('Sections',len(items),'selected',len(keys),'unique',len(groups),'rendered',len(saved),'skipped',Counter(skipped.values()),'seconds',round(time.perf_counter()-start,2),flush=True)
(work/'coverage.json').write_text(json.dumps(dict(keys=keys,skipped=skipped,missing=sorted(missing)),indent=1))
if rc or missing:raise SystemExit(f'Export status {rc}, missing {sorted(missing)}')

stage=work/'staging'/'gamedata'
files=[]
def stage_file(rel,data):
    f=stage/rel
    f.parent.mkdir(exist_ok=True,parents=True)
    f.write_bytes(data)
    files.append(rel)
def sprite(k):
    data=(out/(k+'.dds')).read_bytes()
    h,w=struct.unpack_from('<II',data,12)
    a,b=[int(n)*50 for n in items[k][5:7]]
    if data[:4]!=b'DDS ' or len(data)!=128+w*h*4 or a>w or b>h:raise ValueError(k)
    if sum(x>32 for x in data[131::4])<10:raise ValueError('Empty '+k)
    return data,w,a,b
def blit(buf,stride,x,y,s):
    data,w,a,b=s
    if x+a>stride or (y+b)*stride*4>len(buf):raise ValueError('Atlas overflow')
    for i in range(b):
        off=4*((y+i)*stride+x)
        buf[off:off+a*4]=data[128+i*w*4:128+(i*w+a)*4]
def keep(k):return k.startswith('zk_')
atlas=4096
pixels=bytearray(atlas*atlas*4)
xy={}
x=y=row=0
for k in sorted(groups.values(),key=lambda k:(-int(items[k][6]),-int(items[k][5]),k)):
    s=sprite(k)
    if k in protected:continue
    data,w,a,b=s
    if x+a>atlas:x=0;y+=row;row=0
    blit(pixels,atlas,x,y,s)
    xy[k]=(x//50,y//50)
    x+=a;row=max(row,b)
header=bytearray(data[:128])
struct.pack_into('<III',header,12,atlas,atlas,atlas*4)
stage_file('textures/ui/nomads_items.dds',header+pixels)
lines=[]
for k,target in keys.items():
    if k in protected or keep(k):continue
    x,y=xy[target]
    lines.append(f'![{k}]\nicons_texture = ui\\nomads_items\ninv_grid_x = {x}\ninv_grid_y = {y}\n\n')
stage_file('configs/mod_system_zz_nomads_items.ltx',''.join(lines).encode('ascii'))
kitchen=[k for k in keys if keep(k)]
if kitchen:
    rel='textures/ui/zk_food.dds'
    old=(game/'gamedata'/rel).read_bytes()
    h,w=struct.unpack_from('<II',old,12)
    buf=bytearray(old[128:])
    for k in kitchen:
        if not items[k][4].startswith('dynamics\\nomads\\zk_'):continue
        x,y=[int(t)*50 for t in items[k][7:9]]
        blit(buf,w,x,y,sprite(keys[k]))
    stage_file(rel,old[:128]+buf)
if args.all:
    for name in ('nomads_suits','nomads_headgear'):
        rel='textures/ui/'+name+'.dds'
        old=(game/'gamedata'/rel).read_bytes()
        h,w=struct.unpack_from('<II',old,12)
        buf=bytearray(old[128:])
        for k in protected:
            if items[k][9]!='ui\\'+name:continue
            x,y=[int(t)*50 for t in items[k][7:9]]
            blit(buf,w,x,y,sprite(keys[k]))
        stage_file(rel,old[:128]+buf)
if args.install:
    for rel in files:
        path=game/'gamedata'/rel
        temp=path.with_suffix(path.suffix+'.tmp')
        temp.write_bytes((stage/rel).read_bytes())
        temp.replace(path)
print('Installed' if args.install else 'Staged',len(lines),'inventory overrides, total seconds',round(time.perf_counter()-start,2))
