"""Generate the default freeplay population from unpacked base configs and current overlays."""
from pathlib import Path
import re, struct, sys, json
base, overlay, spawn = map(Path, sys.argv[1:4])
roots = [base] + [overlay / p for p in ('gamedata','client/gamedata','xrRazom/gamedata')]
def files(pattern):
    resolved = {}
    for root in roots:
        for f in (root/'configs').glob(pattern):
            resolved[f.name.lower()] = f
    return [resolved[k] for k in sorted(resolved)]

def read(f):
    return f.read_bytes().removeprefix(b'\xef\xbb\xbf').decode('cp1251','replace')

def parse(paths):
    data, parents = {}, {}
    for f in paths:
        row = None
        for line in read(f).lower().splitlines():
            s = line.split(';')[0].strip()
            if not s or s.startswith('#'): continue
            m = re.match(r'(!*)\[([^\]]+)\]\s*:?(.*)',s)
            if m:
                op,key,par = m.groups()
                if op == '!!':
                    data.pop(key,None)
                    row = None
                    continue
                if not op:
                    data[key] = {}
                    parents[key] = par.strip()
                row = data.setdefault(key,{})
            elif row is not None:
                k,_,v = s.partition('=')
                if k.startswith('!'):row.pop(k[1:].strip(),None)
                else:row[k.strip()]=v.strip()
    def merged(k,seen):
        result={}
        for p in parents.get(k,'').split(','):
            if p and p.strip() not in seen:result.update(merged(p.strip(),seen|{p.strip()}))
        result.update(data.get(k,{}))
        return result
    return {k:merged(k,{k}) for k in data}
sim = parse(files('misc/simulation.ltx')+files('misc/mod_simulation_zone_*.ltx'))
sections = parse(files('misc/squad_descr/*.ltx')+files('creatures/spawn_sections*.ltx')+files('mod_system_zone_*.ltx'))
chars,labels={},{}
for f in files('gameplay/character_desc*.xml'):
    for k,v in re.findall(r'<specific_character\s+id="([^"]+)"(.*?)</specific_character>',re.sub(r'<!--.*?-->','',read(f),flags=re.S),re.S):
        chars[k.lower()] = dict(re.findall(r'<(name|class|community|visual)>\s*([^<]+?)\s*</',v))
for f in files('text/eng/*char*.xml')+files('text/eng/*name*.xml'):
    labels.update(re.findall(r'<string\s+id="([^"]+)"\s*>\s*<text>(.*?)</text>',read(f),re.S))
a=spawn.read_bytes()
if spawn.suffix=='.db0':
    offset=16+struct.unpack_from('<I',a,4)[0]
    a=a[offset:offset+struct.unpack_from('<I',a,offset-4)[0]]
def chunks(data):
    i=0
    while i+8<=len(data):
        key,n=struct.unpack_from('<II',data,i)
        yield key,data[i+8:i+8+n]
        i+=8+n
cs=dict(chunks(a))
points={}
for _,v in chunks(dict(chunks(cs[3]))[1]):
    c=dict(chunks(v))
    name=c[0].rstrip(b'\0').decode('ascii','ignore').lower()
    wp=dict(chunks(dict(chunks(dict(chunks(c[1]))[1]))[0]))[1]
    points[name]=struct.unpack_from('<fff',wp,wp.index(b'\0')+1)

# Anomaly v10 game graph and spawn packets. Locations come from the
# game vertex rather than terrain prefixes (several maps share a prefix).
g=cs[4]
assert g[0]==10
i=28
levels={}
for _ in range(g[27]):
    j=g.index(0,i)
    levels[g[j+13]]=g[i:j].decode()
    i=g.index(0,j+14)+17
smarts={}
for _,v in chunks(dict(chunks(cs[1]))[1]):
    packet=dict(chunks(dict(chunks(v))[1]))[0][2:]
    if not packet.startswith((b'\x01\x00smart_terrain\x00',b'\x01\x00m_trader\x00')):continue
    section,name,payload=packet[2:].split(b'\0',2)
    vertex=struct.unpack_from('<H',payload,48)[0]
    level=levels[g[i+vertex*42+24]]
    smarts[name.decode().lower()]=(level,struct.unpack_from('<fff',payload,2))
rows=[]
def add(smart,squad,slot,section,faction,point,random):
    level,center=smarts[smart]
    p=sections.get(section,{}).get('character_profile',section)
    if section=='esc_m_trader': p='esc_2_12_stalker_trader'
    char=chars.get(p) or chars.get(p+'_default_0') or next((c for c in chars.values() if c.get('class')==p),{})
    mesh=char.get('visual','').lower()
    label=labels.get(char.get('name',''),'')
    key=f'{smart}/{squad}/{slot}'
    assert mesh and (not point or point in points), (key,mesh,point)
    rows.append((level,key,section,faction,label,mesh,random,points[point] if point else center))
smart_files={f.stem: f for f in files('scripts/*/smart/*.ltx')}
for smart,squads in sim.items():
    cfg=parse([smart_files[smart]]) if squads and smart in smart_files else {}
    default=cfg.get('smart_terrain',{}).get('spawn_point')
    for squad,count in squads.items():
        sec=sections[squad]
        faction=sec['faction']
        if faction.startswith('monster'):continue
        fixed=re.findall(r'\w+',sec.get('npc',''))
        pool=re.findall(r'\w+',sec.get('npc_random',''))
        high=int(sec.get('npc_in_squad','1,2').split(',')[-1]) if pool else 0
        for n in range(int(count or 1)):
            for j in range(max(len(fixed),high)):
                random=j>=len(fixed)
                section=pool[(j-len(fixed))%len(pool)] if random else fixed[j]
                add(smart,squad,f'{n+1}/{j+1}',section,faction,sec.get('spawn_point') or cfg.get(squad,{}).get('spawn_point') or default,random)
add('esc_m_trader','direct','1/1','esc_m_trader','trader',None,False)

assert len({row[1] for row in rows})==len(rows)
assert not any(r[2] in ('esc_2_12_stalker_fanat','devushka') for r in rows)
assert any(r[2]=='zat_a2_stalker_barmen' and r[0]=='zaton' for r in rows)
out=['// Generated by NpcCatalog.py. Do not edit by hand.']
for level,key,section,faction,label,mesh,random,pos in sorted(rows,key=lambda r:(r[0],not r[4],r[4],r[1])):
    assert label.isascii()
    values = [json.dumps(t) for t in (level,key,section,faction,label,mesh+'.ogf')]
    values += [str(random).lower()] + [f'{n:.5f}f' for n in pos]
    out.append('{'+','.join(values)+'},')
print(len(rows),'slots,',sum(bool(r[4]) for r in rows),'named,',sum(r[6] for r in rows),'random')
Path(__file__).with_name('NpcCatalog.inl').write_text('\n'.join(out)+'\n',encoding='ascii')
