"""Build the player-only cut maps from unpacked Anomaly and the client overlay."""
import argparse, math, re, struct as st, zlib
from pathlib import Path

parser=argparse.ArgumentParser()
parser.add_argument('base',type=Path,help='Unpacked gamedata with configs and meshes')
parser.add_argument('output',type=Path,help='Destination gamedata')
parser.add_argument('--overlay',type=Path,default=Path('client/gamedata'))
parser.add_argument('--configs',type=Path)
args=parser.parse_args()
root=args.overlay/'meshes/actors'
archive=args.base/'meshes/actors'
out=args.output/'meshes/actors/az_player'
out.mkdir(parents=True,exist_ok=True)
(args.output/'configs').mkdir(exist_ok=True)
def chunks(b):
 i=0
 while i+8<=len(b):
  k,n=st.unpack_from('<II',b,i)
  yield k,b[i+8:i+8+n]
  i+=8+n
exo=root/'stalker_neutral/stalker_neutral_4.ogf'
def geom(b):
 c=dict(chunks(b));fmt,n=st.unpack_from('<II',c[3]);stride=(len(c[3])-8)//n
 data=[c[3][8+i*stride:8+(i+1)*stride] for i in range(n)]
 v=[st.unpack_from('<3f',r,0 if fmt==1 else fmt*2) for r in data]
 ib=c[4][4:]
 if 6 in c:
  offset,count,_=st.unpack_from('<IHH',c[6],20)
  ib=ib[offset*2:offset*2+count*6]
 faces=list(st.iter_unpack('<HHH',ib))
 return data,v,faces
def parts(v,faces):
 parent={}
 def get(a):
  if parent.setdefault(a,a)!=a:parent[a]=get(parent[a])
  return parent[a]
 keys=[tuple(round(x,4) for x in p) for p in v]
 for i,j,k in faces:
  a,b,c=map(get,(keys[i],keys[j],keys[k]));parent[b]=parent[c]=a
 groups={}
 for f in faces:groups.setdefault(get(keys[f[0]]),[]).append(f)
 return sorted(groups.values(),key=len,reverse=True)
def child(f):return dict(chunks(dict(chunks(f.read_bytes()))[9]))

def bones(f):
 d=dict(chunks(f.read_bytes()))[13];n=st.unpack_from('<I',d)[0];d=d[4:];a=[]
 for _ in range(n):
  name,par,d=d.split(b'\0',2);d=d[60:];a.append((name,par))
 return a

allfiles={p.stem:p for base in [archive,root] for p in base.glob('*/*.ogf')}
cfg=(args.configs or args.base/'configs')/'items/outfits'
detachable={}
catalog={}
prototypes={}
for p in sorted(cfg.glob('*.ltx')):
 for sec,block in re.findall(r'^\[([^\]]+)\]([^\[]+)',p.read_text('cp1251',errors='replace'),re.M):
  m=re.search(r'^\s*actor_visual\s*=\s*([^;\s]+)',block,re.M)
  if not m:continue
  if sec in ('military_exo_outfit','military_proto_exo_outfit'):continue
  name=Path(m[1]).stem
  closed='outfit_restrictions_3' in block or 'outfit_restrictions_2' in block or 'outfit_restrictions_1' in block or re.search(r'helmet_avaliable\s*=\s*false',block)
  if sec.endswith('proto_exo_outfit'):
   prototypes[sec]=name
  if p.name=='o_exoskeleton.ltx':detachable[sec]=name
  if closed or sec=='ghillie_outfit':continue
  catalog.setdefault(name,[]).append(sec)

catalog['stalker_hero_1']=['bare']
def encode(items):
 return b''.join(st.pack('<II',i,len(b))+b for i,b in items)

def part(name,blocks):
 (out/(name+'.part')).write_bytes(encode(enumerate(blocks)))

def loops(pts,ts):
 from collections import Counter,defaultdict
 ps=[tuple(round(x,4) for x in p[:3]) for p in pts]
 edges=Counter(tuple(sorted((ps[a],ps[b]))) for t in ts for a,b in zip(t,t[1:]+t[:1]))
 adj=defaultdict(set)
 for (a,b),n in edges.items():
  if n==1 and all(1.47<y<1.71 and abs(x)<.175 and abs(z)<.19 for x,y,z in (a,b)):
   adj[a].add(b);adj[b].add(a)
 seen=set()
 for p in adj:
  if p in seen:continue
  ring=[]
  while p not in seen and len(adj[p])==2:
   seen.add(p);ring.append(p)
   p=next((q for q in sorted(adj[p]) if q not in seen),None)
   if not p:break
  if len(ring)<5 or ring[0] not in adj[ring[-1]]:continue
  area=sum(a[2]*b[0]-a[0]*b[2] for a,b in zip(ring,ring[1:]+ring[:1]))*.5
  if abs(area)>.007 and all(min(p[k] for p in ring)<-.025 and max(p[k] for p in ring)>.025 for k in (0,2)):
   yield abs(area),ring if area>0 else ring[::-1]

def backwards(f):
 # OGF v4 stores the local bind rotation after each material and IK block.
 data=dict(chunks(f.read_bytes()))[16]
 for i in range(3):
  record=data[4:].split(b'\0',1)[1]
  data=record[228:]
  # Some rigs store the half-turn on the root instead of the pelvis.
  if i==0:root_turn=abs(st.unpack_from('<f',record,192)[0])>3
 return root_turn != (abs(st.unpack_from('<f',record,192)[0])>3)

def lining(candidates,rev,exact_4w=False):
 # Match the sewn edge even across UV splits; pull the centre down inside.
 exact=[(area,r,d,rows,pts) for d,rows,pts,ts in candidates for area,r in loops(pts,ts)]
 if exact:
  _,rim,d,rows,pts=max(exact,key=lambda q:q[0])
 else:
  # Fragmented or already closed seams have no continuous boundary.
  d,rows,pts,ts=max(candidates,key=lambda q:sum(abs(x)<.15 and 1.53<y<1.62 and abs(z)<.15 for x,y,z,*_ in q[2]))
  rim=[(.112*math.sin(a),1.579,.115*math.cos(a)+(.015 if rev else -.015)) for a in (j*math.pi/8 for j in range(16))]
 bypos={tuple(round(v,4) for v in p[:3]):r for p,r in zip(pts,rows)}
 sample=min(pts,key=lambda p:abs(p[0]-.08)+abs(p[1]-1.59)+abs(p[2]))
 u,v=sample[3:]
 dst=dict(chunks(child(exo)[0]))
 dst[2]=d[2]
 verts=[]
 for x,y,z in rim+[(0,min(p[1] for p in rim)-.015,0)]:
  r=bypos.get((x,y,z)) if exact else None
  bones4=(12,)*4
  weights=(0,0,0)
  if r:
   n={60:1,64:2,70:3,76:4}[len(r)]
   ids=st.unpack_from('<'+str(n)+'H',r,56 if n==1 else 0)
   # 2W uses lerp(first, second, w). 4W assigns w to the first
   # bone and the remainder to the last, so swap the pair at the seam.
   if n==2:ids=ids[::-1]
   bones4=ids+(ids[-1],)*(4-n)
   if exact_4w and n==4:x,y,z=st.unpack_from("<3f",r,8)
   if n==2:x,y,z=st.unpack_from('<3f',r,4)
   weights=st.unpack_from('<'+str(n-1)+'f',r,48+2*n)+(0,)*(4-n)
  verts.append(st.pack('<4H17f',*bones4,x,y,z,0,1,0,1,0,0,0,0,-1,*weights,u+x*.12,v-z*.12))
 n=len(rim)
 dst[3]=st.pack('<II',4,n+1)+b''.join(verts)
 dst[4]=st.pack('<I',3*n)+b''.join(st.pack('<HHH',n,k,(k+1)%n) for k in range(n))
 return encode(dst.items())

def jacket_collar(d,rows,pts,keep):
 # Reuse the jacket's own surface and skin weights. Lift the back edge
 # up to the sides, including all UV splits and the inside lining.
 moved=set()
 for j,(x,y,z,u,v) in enumerate(pts):
  if y<1.63 or z>-.07 or abs(x)>.11:continue
  dy=.026 if abs(x)<.06 else .022
  z+=.003 if abs(x)<.06 else 0
  pts[j]=(x,y+dy,z,u,v)
  rows[j]=rows[j][:8]+st.pack('<3f',x,y+dy,z)+rows[j][20:]
  moved.add(j)
 patch=dict(chunks(lining([(d,rows,pts,keep)],False)))
 assert patch[2]==d[2] and len(rows[0])==76 and moved
 verts,_,tris=geom(encode(patch.items()))
 remap={}
 for t in keep:
  if moved.isdisjoint(t):continue
  for j in t:
   if j not in remap:
    remap[j]=len(verts)
    verts.append(rows[j])
  tris.append(tuple(remap[j] for j in t))
 patch[3]=st.pack('<II',4,len(verts))+b''.join(verts)
 patch[4]=st.pack('<I',3*len(tris))+b''.join(st.pack('<HHH',*t) for t in tris)
 return encode(patch.items()),[t for t in keep if moved.isdisjoint(t)]

# Texture centres on the original fabric, away from the removed mask.
tank_valves={
 'stalker_dolg2a_mas3',
 'stalker_merc_sun1_old',
 'stalker_bondit_zara',
 'stalker_isg_merc',
 'stalker_merc_sun1_merc',
 'stalker_neutral2c_merc'
}
packs={
 'stalker_dolg_2',
 'stalker_dolg2a',
 'stalker_greh_2a_mask',
 'stalker_merc_sun1',
 'stalker_monolith_2',
 'stalker_neutral2e',
 'stalker_neutral2a',
 'stalker_neutral2b',
 'stalker_neutral_2',
 'stalker_neutral2g',
 'stalker_neutral2d',
 'stalker_freedom_2'
}
strip_rig={
 'stalker_bandit_2a',
 'stalker_nebo_s_old',
 'stalker_dolg2a_old',
 'stalker_ecolog_guard',
 'stalker_isg_outfit',
 'stalker_freedom_1'
}
webbing={
 'stalker_bandit_5_gasmask',
 'stalker_soldier_3',
 'stalker_freedom_3'
}
berill={
 'stalker_merc_berill_specnaz'
}
coats={
 'dark_dolg',
 'dark_free'
}

collars={
 'stalker_nebo_2':(.735,.151,1.624),
 'dark_free':(.15,.33,1.62),
 'dark_dolg':(.15,.33,1.62),
 'st_nt_1':(.914,.065,1.636),
 'stalker_nebo_1':(.29,.667,1.602),
 'stalker_nebo_3':(.21,.29,1.594),
 'stalker_neutral2apex':(.25,.83,1.621),
 'stalker_bandit_3_mask':(.35,.69,1.601),
}

def fitted_collar(name,patch,rim,rev=None):
 # Bridge the exact skinned boundary to a raised cloth edge. The inside
 # slopes down under the neck. Keep the original weights at the outer seam.
 u,v,height=collars.get(name,(.78,.207,1.622))
 d=dict(chunks(patch))
 old,_,_=geom(patch)
 n=len(rim)
 verts=[]
 tris=[]
 front=-1 if name in coats or name in ('st_nt_1','stalker_neutral2apex') else 1
 if name in low_necks or name in detachable.values():
  d[2]=collar_material
  front=-1 if rev else 1
 for ring in range(4):
  for j,(x,y,z) in enumerate(rim):
   a=math.atan2(x,z+.02*front)
   sn,cs=math.sin(a),math.cos(a)
   if ring:
    radius=(0,.074,.068,.048)[ring]
    x=radius*sn
    z=(radius+.004)*cs-.021*front
    if name=="stalker_neutral2apex" and cs>0:
     z+=.019*cs
    y=height-.019*cs*front+(0,0,.004,-.018)[ring]
   slope=(.55,.75,0,-.65)[ring]
   row=st.pack('<4H17f',12,12,12,12,x,y,z,slope*sn,math.sqrt(1-slope*slope),slope*cs,
     cs,0,-sn,0,1,0,1,0,0,u+x*.57,v-z*.46+.009*ring)
   if not ring:
    row=old[j][:20]+row[20:56]+old[j][56:68]+row[68:]
   verts.append(row)
   if ring:
    k=(ring-1)*n+j
    h=(ring-1)*n+(j+1)%n
    tris.extend([(k,h,h+n),(k,h+n,k+n)])
 verts.append(st.pack('<4H17f',12,12,12,12,0,height-.044,0,0,1,0,1,0,0,0,0,-1,1,0,0,u,v))
 tris.extend((4*n,3*n+j,3*n+(j+1)%n) for j in range(n))
 d[3]=st.pack('<II',4,len(verts))+b''.join(verts)
 d[4]=st.pack('<I',3*len(tris))+b''.join(st.pack('<HHH',*t) for t in tris)
 return encode(d.items())

def red_collar(d,rows,pts,keep):
 # The original jacket is double-sided. Both faces stop at the drawstring
 # opening. Sew the lining to the actual rim, continuing above the eyelets.
 rim=[4226,4234,4244,4314,4315,4351,4323,4319,4309,4301,4178,4302,4346,4352]
 assert len(rows[0])==70 and all(1.57<pts[j][1]<1.69 for j in rim)
 patch=dict(chunks(child(exo)[0]))
 patch[2]=d[2]
 verts=[]
 tris=[]
 remap={}
 def fixed(row):
  return st.pack('<3H',12,12,12)+row[6:54]+st.pack('<ff',1,0)+row[62:]
 moving={j for t in keep for j in t if set(st.unpack_from('<3H',rows[j])) & {14,15}}
 for t in keep:
  if moving.isdisjoint(t):continue
  for j in t:
   if j not in remap:
    remap[j]=len(verts)
    verts.append(fixed(rows[j]) if j in moving else rows[j])
  tris.append(tuple(remap[j] for j in t))
 # Draw the front lip out to the drawstrings, then roll it in towards
 # the neck. Cap the inside, retaining a closed surface in every pose.
 n=len(rim)
 start=len(verts)
 for layer in range(4):
  for k,j in enumerate(rim):
   x,y,z=pts[j][:3]
   a=math.atan2(x-.005,z-.015)
   sn,cs=math.sin(a),math.cos(a)
   front=max(0,-cs)
   if layer:
    x=.005+sn*(.092,.076,.048)[layer-1]
    z=.013+cs*(.072,.065,.046)[layer-1]-(.072,.043,.012)[layer-1]*front**4
    y=(1.641,1.643,1.594)[layer-1]-.03*front
   u=.42+x*.32
   v=.266+(1.63-y)*.36+layer*.003
   slope=(.98,.95,-.6,-.8)[layer]
   verts.append(st.pack('<3H16f',12,12,12,x,y,z,slope*sn,math.sqrt(1-slope*slope),slope*cs,cs,0,-sn,0,1,0,1,0,u,v))
   if layer:
    b=start+(layer-1)*n+k
    c=start+(layer-1)*n+(k+1)%n
    tris.extend([(b,c,c+n),(b,c+n,b+n)])
 center=len(verts)
 verts.append(st.pack('<3H16f',12,12,12,0,1.54,0,0,1,0,1,0,0,0,0,-1,1,0,.42,.21))
 tris.extend((center,start+3*n+k,start+3*n+(k+1)%n) for k in range(n))
 patch[3]=st.pack('<II',3,len(verts))+b''.join(verts)
 patch[4]=st.pack('<I',3*len(tris))+b''.join(st.pack('<HHH',*t) for t in tris)
 return encode(patch.items()),[t for t in keep if moving.isdisjoint(t)]

collar_material=b'act\\act_ryukzak_black\0models\\model\0'
proto_bodies=set(prototypes.values())
low_necks=packs | strip_rig | tank_valves | proto_bodies

def neck_band(patch,rev):
 # Only low-cut outfits need the undercollar. Keep the base on the torso, then
 # blend toward the head like the skin at the nape. The lip turns inward
 # under the jaw, lower in front to clear the chin when looking down.
 d=dict(chunks(patch))
 assert d[2]==collar_material
 rows,_,ts=geom(patch)
 front=-1 if rev else 1
 segments=24
 # height fraction, half width, depth, normal tilt, texture row
 profile=[(0,.087,.100,-.15,.298),(.42,.091,.101,.18,.241),
          (.76,.082,.090,.35,.181),(.88,.083,.089,-.1,.16),
          (.98,.082,.087,.5,.145),(1,.077,.082,1.35,.136),
          (.98,.070,.074,2.55,.145),(.76,.048,.049,2.9,.21)]
 for j,(level,width,depth,tilt,v) in enumerate(profile):
  for k in range(segments+1):
   a=2*math.pi*(k%segments)/segments
   sn,cs=math.sin(a),math.cos(a)
   back=(1-cs)*.5
   height=1.593+.071*back
   x=width*sn
   y=1.525+level*(height-1.525)
   z=depth*cs-.024+.009*level
   w=max(0,min(1,(y-1.604)/.06))*(.34+.39*back)
   # Mirror the weave at the sides so no UV seam crosses the nape.
   u=.78+.085*math.cos(2*a)
   slope=math.cos(tilt)
   # Body patches use the outfit's own bind orientation.
   x,z,sn,cs=x*front,z*front,sn*front,cs*front
   rows.append(st.pack('<4H17f',15,12,12,12,x,y,z,
     slope*sn,math.sin(tilt),slope*cs,cs,0,-sn,
     -sn*math.sin(tilt),slope,-cs*math.sin(tilt),w,0,0,u,v))
   if j and k:
    b=len(rows)-1
    h=b-segments-1
    ts.extend([(h-1,h,b),(h-1,b,b-1)])
 d[3]=st.pack('<II',4,len(rows))+b''.join(rows)
 d[4]=st.pack('<I',3*len(ts))+b''.join(st.pack('<HHH',*t) for t in ts)
 return encode(d.items())

def hunter_respirator(patch,body):
 # The Hunter atlas shares the Vityaz mask UVs. Reuse the existing 4W
 # clothing surface, sampling black cloth for the collar on this atlas.
 d=dict(chunks(patch))
 d[2]=body[2]
 rows,_,ts=geom(patch)
 for j,r in enumerate(rows):
  u,v=st.unpack_from('<2f',r,-8)
  rows[j]=r[:-8]+st.pack('<2f',.88+(u-.78)*.82,.27+(v-.21)*.63)
 src,v,t=geom(child(allfiles['stalker_dolg2a_mas3'])[1])
 mask=[g for g in parts(v,t) if len(g) in (82,70) and
       all(1.43< v[j][1]<1.57 and v[j][2]>.13 for tri in g for j in tri)]
 assert sorted(map(len,mask))==[70,70,82] and len(src[0])==76
 ids={}
 for g in mask:
  for tri in g:
   for j in tri:
    if j in ids:continue
    ids[j]=len(rows)
    r=list(st.unpack('<4H17f',src[j]))
    # Rotate position and tangent frame into the reversed bind pose.
    for k in range(4,16,3):
     r[k],r[k+2]=-r[k],-r[k+2]
    r[5]+=.025
    r[6]-=.003
    rows.append(st.pack('<4H17f',*r))
   ts.append(tuple(ids[j] for j in tri))
 d[3]=st.pack('<II',4,len(rows))+b''.join(rows)
 d[4]=st.pack('<I',3*len(ts))+b''.join(st.pack('<HHH',*t) for t in ts)
 return encode(d.items())

def cut(f):
 # Match the bind-pose neckline. Keep shoulder pads, back frames and equipment.
 result=[(0,st.pack('<I',zlib.crc32(f.read_bytes())))]
 if f.stem=='stalker_neutral_1':
  result.append((0x7001,st.pack('<f',.03)))
 rev=backwards(f) or f.stem=='stalker_nebo_b'
 if rev:result.append((0x7002,b'1'))
 candidates=[]
 total=0
 for i,b in child(f).items():
  d=dict(chunks(b))
  # Keep all servos and shoulder braces, including the high ones.
  if f.stem in proto_bodies and d[2].split(b'\0')[0].endswith(b'\\act_exoskeleton'):
   continue
  fmt,n=st.unpack_from('<II',d[3])
  stride=(len(d[3])-8)//n
  fmt={60:1,64:2,70:3,76:4}[stride]
  rows=[d[3][8+j*stride:8+(j+1)*stride] for j in range(n)]
  def vertex(row):
   p=st.unpack_from('<3f',row,0 if fmt==1 else fmt*2)
   return p+st.unpack_from('<2f',row,48 if fmt==1 else -8)
  pts=list(map(vertex,rows))
  ib=d[4][4:]
  if 6 in d:
   offset,count,_=st.unpack_from('<IHH',d[6],20)
   ib=ib[offset*2:offset*2+count*6]
  triangles=list(st.iter_unpack('<HHH',ib))
  # The hood and jacket can share vertices at the seam. Follow UV islands
  # so the existing cloth at the neck and the shoulder frame stay intact.
  drop=set()
  for island in parts(pts,triangles):
   vs=[pts[j] for tri in island for j in tri]
   bottom=min(p[1] for p in vs)
   top=max(p[1] for p in vs)
   radius=max(abs(p[0]) for p in vs)
   # Preserve gear UV islands above the hood cutoff.
   # The Night Hunter's cylinders are on +Z in its reversed bind pose.
   if f.stem in tank_valves and all((p[2] if rev else -p[2])>.11 for p in vs):continue
   if f.stem in packs and len(island)==5 and bottom>1.60 and max(p[2] for p in vs)<-.11:continue
   if f.stem in webbing and min(abs(p[0]) for p in vs)>.105 and top<1.66:continue
   # Remove both folded hood flaps before tracing the Nomad's shirt seam.
   if f.stem=='st_nt_1' and i==0 and len(island) in (284,114) and bottom>1.58 and max(p[2] for p in vs)<0:
    drop.update(island)
    continue
   if f.stem=='st_nt_1' and i==0 and len(island)==8 and top<1.66:continue
   if f.stem in berill and len(island)==4 and bottom>1.61:continue
   if f.stem in coats and len(island)==212 and top>1.8:
    drop.update(island)
    continue
   if bottom>1.50 and (top>1.73 or (radius<.148 and (top>1.668 or bottom>1.60))):
    drop.update(island)
   elif top>1.73 and bottom<1.51:
    # A few suits have a continuous torso and hood.
    for t in island:
     if sum(pts[j][1] for j in t)>3*1.635 and max(abs(pts[j][0]) for j in t)<.15:
      drop.add(t)
  keep=[t for t in triangles if t not in drop]
  # Identify disconnected mask and breathing rig pieces after the hood cut.
  if f.stem in strip_rig | berill | {'stalker_neutral_6'}:
   for g in parts([p[:3] for p in pts],keep):
    bottom=min(pts[j][1] for t in g for j in t)
    if ((f.stem in strip_rig and len(g) in (224,204,70,6) and bottom>1.29) or
        (f.stem in berill and len(g)==18 and bottom>1.58) or
        (f.stem=='stalker_neutral_6' and i==6 and len(g)==144 and bottom>1.60)):
     drop.update(g)
   keep=[t for t in keep if t not in drop]
  if f.stem in collars:
   for g in parts([p[:3] for p in pts],keep):
    bottom=min(pts[j][1] for t in g for j in t)
    if ((f.stem=='stalker_nebo_3' and len(g)==84 and bottom>1.57) or
        (f.stem=='stalker_bandit_3_mask' and len(g)==6 and bottom>1.57) or
        (f.stem=='stalker_neutral2apex' and len(g) in (204,70,28,6) and bottom>1.29)):
     drop.update(g)
   keep=[t for t in keep if t not in drop]
  # The soldier's head is a separate surface. Its back and straps are intact.
  if f.stem=='stalker_soldier1e' and i==1:
   keep=triangles
  if f.stem=='stalker_nebo_b':
   # The detached respirator valve sits below the hood cutoff.
   for group in parts([p[:3] for p in pts],keep):
    if len(group)==64 and all(1.58<pts[j][1]<1.65 and abs(pts[j][0])<.034 for t in group for j in t):
     drop.update(group)
   keep=[t for t in keep if t not in drop]
  if st.unpack_from('<f',d[1],8)[0]>1.50 and max(abs(st.unpack_from('<f',d[1],k)[0]) for k in (4,16))<.145:
   keep=[]
  if f.stem=='stalker_renegade_1_2' and i==0:
   patch,keep=red_collar(d,rows,pts,keep)
   result.append((0x7000,patch))
  if f.stem=='stalker_neutral_1' and i==0:
   patch,keep=jacket_collar(d,rows,pts,keep)
   result.append((0x7000,patch))
  if keep:candidates.append((d,rows,pts,keep))
  total+=len(keep)
  if len(keep)*6!=len(ib):
   result.append((i+1,st.pack('<I',3*len(keep))+b''.join(st.pack('<HHH',*t) for t in keep)))
 if f.stem in collars:
  if f.stem=='st_nt_1':
   # The Nomad is double-sided. Count each face once for boundary tracing only.
   candidates=[(d,rows,p,list({tuple(sorted(p[j][:3] for j in t)):t for t in ts}.values()))
               for d,rows,p,ts in candidates]
  _,rim=max((pair for _,_,pts,ts in candidates for pair in loops(pts,ts)),key=lambda pair:pair[0])
  if f.stem=='st_nt_1':assert len(rim)==23
  result.append((0x7000,fitted_collar(f.stem,lining(candidates,rev),rim)))
 elif f.stem in low_necks:
  _,rim=max(pair for _,_,pts,ts in candidates for pair in loops(pts,ts))
  assert len(rim)==(10 if f.stem=='stalker_dolg_2_proto' else 12),f
  patch=fitted_collar(f.stem,lining(candidates,rev),rim,rev)
  patch=neck_band(patch,rev)
  if f.stem=='stalker_merc_sun1_old':
   assert rev and len(candidates)==1
   patch=hunter_respirator(patch,candidates[0][0])
  result.append((0x7000,patch))
 elif f.stem!='stalker_soldier1e' and not any(k==0x7000 for k,_ in result):
  result.append((0x7000,lining(candidates,rev)))
 assert total>300 and len(result)>1,f
 (out/(f.stem+'.cut')).write_bytes(encode(result))

def extend_neck(face):
 # Extend the donor's actual boundary, preserving its weights. The last
 # ring sits below the clothing and follows bip01_spine2.
 from collections import Counter
 d=dict(chunks(face))
 rows,points,tris=geom(face)
 assert st.unpack_from('<I',d[3])[0]==4
 xyz=[tuple(round(v,4) for v in p) for p in points]
 edges=Counter(tuple(sorted((xyz[a],xyz[b]))) for t in tris for a,b in zip(t,t[1:]+t[:1]))
 rim={p for edge,n in edges.items() if n==1 for p in edge if p[1]<1.65}
 # Keep both copies of the UV seam at the nape. Welding them paints
 # triangles across the whole face atlas. Skins 00 and 06 have unused
 # black areas below the jaw, so stay inside their shared skin strip.
 rim_indices=sorted((i for i,p in enumerate(xyz) if p in rim),key=lambda i:st.unpack_from('<f',rows[i],-8)[0])
 strip=[]
 for i in rim_indices:
  u,v=st.unpack_from('<2f',rows[i],-8)
  if strip and xyz[strip[-1]]==xyz[i]:continue
  strip.append(i)
 assert len(strip)==13 and xyz[strip[0]]==xyz[strip[-1]]
 for i,p in enumerate(xyz):
  if p[1]>1.644:continue
  u,v=st.unpack_from('<2f',rows[i],-8)
  if v<.78:continue
  side=min(1,abs(u-.554)/.34)
  u=max(.13,min(.977,u))
  v=min(v,.944-.14*side)
  rows[i]=rows[i][:-8]+st.pack('<2f',u,v)
 # Tuck the lower edge inside the collar, keeping the nape narrow.
 prev=strip
 for step in (1,2):
  ring=[]
  for j,idx in enumerate(strip):
   x,y,z=points[idx]
   a=math.pi-2*math.pi*j/12
   sn,cs=math.sin(a),math.cos(a)
   u,v=st.unpack_from('<2f',rows[idx],-8)
   ring.append(len(rows))
   rows.append(st.pack('<4H17f',12,12,12,12,
     x*(1-.05*step), y-.033*step, z*(1-.11*step)+.001*step,
     sn,0,cs, -cs,0,sn, 0,-1,0, 1,0,0,u,v+.004*step))
  for j in range(1,len(strip)):
   tris.extend([(prev[j-1],ring[j],ring[j-1]),(prev[j-1],prev[j],ring[j])])
  prev=ring
 d[3]=st.pack('<II',4,len(rows))+b''.join(rows)
 d[4]=st.pack('<I',len(tris)*3)+b''.join(st.pack('<HHH',*t) for t in tris)
 return encode(d.items())

bodies={};outfits={}
for name,sections in sorted(catalog.items()):
 f=allfiles[name]
 assert bones(f)==bones(exo),name
 cut(f)
 bodies[name]='actors\\'+f.parent.name+'\\'+f.name
 outfits.update({sec:name for sec in sections})
def get(stem,*ids):
 f=allfiles[stem]
 assert bones(f)==bones(exo)
 return [child(f)[i] for i in ids]

# Use the same facial topology for all skins to keep glasses and straps aligned.
face=get('stalker_neutral_2_backpack_helm_battle_nogas',4)[0]
faces={'face01':'01','face00':'00','face06':'06','face05':'05','facehero':'hero',
       'faceisg':'isg_01','facer1':'r1','facerng1':'rngd_01','facerng2':'rngd_02'}
# Extract full-detail helmet surfaces without the donor's body or LOD tables.
def head_surface(block,hood=None,scale=None):
 d=dict(chunks(block))
 rows,v,ts=geom(block)
 if hood:
  islands=parts([p+st.unpack_from('<ff',r,-8) for p,r in zip(v,rows)],ts)
  ts=[t for g in islands if (hood!='seva' or len(g)>4) and all(v[j][1]>1.55 and abs(v[j][0])<.12 for t in g for j in t) for t in g]
  assert len(ts)=={'seva':230,'sphere':256}[hood]
  if hood=='sphere':
   # The M12 donor's neck and chin flap overlap the separate balaclava.
   # Both UV islands reach below the shell. Keep the underside of the rim.
   neck=[g for g in islands if g[0] in ts and min(v[j][1] for t in g for j in t)<1.63]
   assert sorted(map(len,neck))==[4,22]
   discard={t for g in neck for t in g}
   ts=[t for t in ts if t not in discard]
   # Match the drop of the Sphere 08 shell and turn its underside
   # inward to the head. Move both UV copies of every rim vertex.
   # Keys are the M12 donor positions in mm (absolute X, Y, Z).
   rim={
    (1,1702,-88):(0,1668,-91),
    (53,1697,-77):(55,1663,-79),(52,1697,-77):(55,1663,-79),
    (76,1685,-55):(77,1658,-57),(74,1685,-55):(77,1658,-57),
    (91,1671,-22):(91,1656,-22),(90,1671,-22):(91,1656,-22),
    (1,1708,-66):(0,1652,-52),
    (51,1704,-51):(31,1650,-40),(49,1704,-51):(31,1650,-40),
    (60,1692,-13):(49,1649,-10),(58,1692,-13):(49,1649,-10),
    (66,1688,24):(53,1655,20),(64,1688,24):(53,1655,20)}
   moved=set()
   for j in {j for t in ts for j in t}:
    x,y,z=v[j]
    key=tuple(round(a*1000) for a in (abs(x),y,z))
    if key not in rim:continue
    moved.add(key)
    a,b,c=rim[key]
    rows[j]=rows[j][:8]+st.pack('<3f',math.copysign(a/1000,x),b/1000,c/1000)+rows[j][20:]
   assert moved==rim.keys(),rim.keys()-moved
  if hood=='seva':
   # The two hose sockets are open on the detached hood.
   from collections import Counter
   xyz=[tuple(round(x,5) for x in p) for p in v]
   edges=[(a,b) for t in ts for a,b in zip(t,t[1:]+t[:1])]
   counts=Counter(tuple(sorted((xyz[a],xyz[b]))) for a,b in edges)
   for side in (-1,1):
    nxt={xyz[b]:a for a,b in edges if counts[tuple(sorted((xyz[a],xyz[b])))]==1
         and all(1.68<y<1.75 and side*x>.055 and z<0 for x,y,z in (v[a],v[b]))}
    assert len(nxt)==8
    ring=[next(iter(nxt.values()))]
    for _ in range(7):ring.append(nxt[xyz[ring[-1]]])
    assert nxt[xyz[ring[-1]]]==ring[0]
    ts.extend((ring[0],ring[k],ring[k+1]) for k in range(1,7))
 if scale:
  off=0 if len(rows[0])==60 else 8
  rows=[r[:off]+st.pack('<3f',x*scale[0],y,z*scale[1]+scale[2])+r[off+12:] for r,(x,y,z) in zip(rows,v)]
 return static_surface(d,rows,ts)

def static_surface(d,rows,ts):
 d=d.copy()
 remap={}
 result=[]
 for t in ts:
  for j in t:
   if j in remap:continue
   remap[j]=len(result)
   r=rows[j]
   result.append(r)
 d[1]=d[1][:1]+bytes([5])+d[1][2:]
 d[3]=d[3][:4]+st.pack('<I',len(result))+b''.join(result)
 d[4]=st.pack('<I',len(ts)*3)+b''.join(st.pack('<H',remap[j]) for t in ts for j in t)
 return encode((i,d[i]) for i in (1,2,3,4))

for key,skin in faces.items():
 # Repack the texture chunk because skin names differ in length.
 head=dict(chunks(extend_neck(face)))
 head[2]=head[2].replace(b'act_face_01',b'act_face_'+skin.encode())
 part(key,[encode(head.items())])

seva,visor=get('stalker_neutral_nauchniy',1,0)
visor=dict(chunks(head_surface(visor)))
visor[2]=b'act\\az_seva_cop_head_glass\0'+visor[2].split(b'\0',1)[1]
part('seva',[head_surface(seva,'seva'),encode(visor.items())])
army,mask=get('stalker_soldier_4',0,1)
# A close-fitting balaclava covers the nape and the temples.
liner=head_surface(extend_neck(face).replace(b'act_face_01',b'act_face_08'),scale=(.93,.78,-.004))
# M12 has painted lenses on the mask atlas. Split the two lens islands
# into a separate draw using the same glass texture and shader as Sphere 08.
def sphere_mask(block,glass):
 d=dict(chunks(block))
 rows,v,ts=geom(block)
 assert len(rows[0])==60
 uv=[st.unpack_from('<ff',r,48) for r in rows]
 lenses=[g for g in parts([p+q for p,q in zip(v,uv)],ts)
         if len(g)==27 and all(v[j][1]>1.72 for t in g for j in t)]
 assert len(lenses)==2
 lens=set(lenses[0]+lenses[1])
 rubber=static_surface(d,rows,[t for t in ts if t not in lens])
 d[2]=dict(chunks(glass))[2]
 return [rubber,static_surface(d,rows,[t for t in ts if t in lens])]

glass=get('stalker_neutral_2_backpack_helm_tactic',5)[0]
part('battle',[head_surface(army,'sphere')]+sphere_mask(mask,glass))
part('resp',[liner]+[head_surface(b,scale=(1.04,1,.006)) for b in get('stalker_neutral_2_backpack_helm_tactic',4,5)])
part('tactic',get('stalker_neutral_2_backpack_helm_tactic',3,4,5))
def ach_cheeks(shell):
 # Fit the inside of both cheek pads to the jaw. Move every UV copy
 # together, leaving the outer shell and the goggles unchanged.
 data=dict(chunks(shell))
 rows,v,ts=geom(shell)
 assert len(rows[0])==60 and len(ts)==238
 moved=0
 for j,(x,y,z) in enumerate(v):
  if not (1.635<y<1.67 and .01<z<.061 and .053<abs(x)<.071):continue
  width=.043 if y<1.64 else .045 if z>.055 else .049 if z>.04 else .053
  rows[j]=st.pack('<f',math.copysign(width,x))+rows[j][4:]
  moved+=1
 assert moved==25,moved
 data[3]=data[3][:8]+b''.join(rows)
 return encode(data.items())

ach,frame,lens=get('stalker_neutral_2_backpack_helm_battle_nogas',2,3,5)
part('ach7ex',[ach_cheeks(ach),frame,lens])
def ach7_lining(shell):
 # Pull only the inner edge of the ACH-7 pads into the jaw and temples.
 # The donor exports both windings and multiple UV copies at the seams.
 data=dict(chunks(shell))
 rows,v,ts=geom(shell)
 assert len(rows[0])==60 and len(ts)==784
 moved=set()
 for j,(x,y,z) in enumerate(v):
  if not (.06<abs(x)<.08 and 1.64<y<1.751 and -.015<z<.051):continue
  width=.055 if z<0 or y>1.70 else .053 if y>1.66 else .049
  rows[j]=st.pack('<f',math.copysign(width,x))+rows[j][4:]
  moved.add(v[j])
 assert len(moved)==10
 # Continue the temple padding across the brow. Tuck the inner lip
 # into the forehead without lowering the visor over the eyes.
 brow=set()
 for j,(x,y,z) in enumerate(v):
  if not (1.751<y<1.755 and .085<z<.115 and abs(x)<.06):continue
  brow.add(v[j])
  a,b=(.049,.070) if abs(x)>.04 else (.029,.085) if abs(x)>.01 else (0.,.092)
  rows[j]=st.pack('<3f',math.copysign(a,x),y,b)+rows[j][12:]
 assert len(brow)==5
 data[3]=data[3][:8]+b''.join(rows)
 return encode(data.items())

part('light',[ach7_lining(get('stalker_neutral_2_backpack_helm_tactic_nogas',2)[0])])
def gp5_shell(block):
 # The donor includes a partial face, two eyeballs and two small eye
 # details behind opaque lenses. One eye shares a position with the face.
 rows,v,ts=geom(block)
 islands=parts([p+st.unpack_from('<2f',r,-8) for p,r in zip(v,rows)],ts)
 hidden=[g for g in islands if len(g) in (322,70,2) and
         all(1.68<v[j][1]<1.78 and .035<v[j][2]<.103 for t in g for j in t)]
 if len(ts)==874 and not hidden:return block  # Cleaned GP-5 outfit donor
 assert sorted(map(len,hidden))==[2,2,70,70,322]
 discard={t for g in hidden for t in g}
 return static_surface(dict(chunks(block)),rows,[t for t in ts if t not in discard])

gp5,glass=get('stalker_neutral_2_gp5',3,1)
part('gp5',[gp5_shell(gp5),glass])
part('cloth',[extend_neck(face).replace(b'act_face_01',b'act_face_08')])
base=child(exo)
data,v,fs=geom(base[0])
uvgroups=parts([p+st.unpack_from('<2f',r,68) for p,r in zip(v,data)],fs)
# The hood shares the neckline with the torso, but has its own UV island.
hood=[g for g in uvgroups if max(v[i][1] for f in g for i in f)>1.88]
assert len(hood)==1 and len(hood[0])==1528
hidden=set(hood[0])
for g in parts(v,fs):
 vv=[v[i] for f in g for i in f]
 if min(p[1] for p in vv)>1.60 and max(abs(p[0]) for p in vv)<.12:
  hidden.update(g)

shell=dict(chunks(base[0]))
shell[4]=st.pack('<I',3*len(hidden))+b''.join(st.pack('<HHH',*t) for t in fs if t in hidden)
# Keep only the hood and opaque lenses, even with an older donor mesh.
assert b'act_stalker_nauch_glass' in dict(chunks(base[1]))[2]
part('sealed',[encode(shell.items()),base[1]])
gear={'none':True,'light':True,'ach7ex':True,'battle':True,'seva':False,'tactic':True,'resp':False,'gp5':False,'cloth':False,'sealed':False}
helmets={}
for k,items in dict(cloth='bandana cloth_mask rp_bala',gp5='resp respirator respirator_old respirator_gp5 ppm88 ranger',seva='protective',sealed='exo',light='hardhat hardhat_snag ach7',battle='battle',ach7ex='ach7ex',tactic='tactic m40 m50').items():
 helmets.update({'helm_'+item:k for item in items.split()})
def open_exo(f):
 result=[(0,st.pack('<I',zlib.crc32(f.read_bytes())))]
 candidates=[]
 for i,b in child(f).items():
  tex=dict(chunks(b))[2].split(b'\0')[0]
  if tex.endswith(b'act_exoskeleton'):continue
  data,v,fs=geom(b)
  keep=[]
  if not tex.endswith(b'act_stalker_nauch_glass'):
   uv=[p+st.unpack_from('<2f',r,-8 if len(r)>60 else 48) for p,r in zip(v,data)]
   for g in parts(uv,fs):
    x,y,z=zip(*(v[j] for t in g for j in t))
    if min(y)>1.50 and max(map(abs,x))<.14 and max(y)>1.59:continue
    keep.extend(g)
  if keep:
   # Some exoskeletons export both windings of each triangle.
   unique={tuple(sorted(v[j] for j in t)):t for t in keep}
   candidates.append((dict(chunks(b)),data,uv,list(unique.values())))
  if len(keep)!=len(fs):
   result.append((i+1,st.pack('<I',3*len(keep))+b''.join(st.pack('<HHH',*t) for t in keep)))
 _,rim=max(pair for _,_,pts,ts in candidates for pair in loops(pts,ts))
 assert len(rim) in (12,16),f
 patch=fitted_collar(f.stem,lining(candidates,False,exact_4w=True),rim,False)
 result.append((0x7000,patch))
 (out/(f.stem+'.cut')).write_bytes(encode(result))

# These suits ship with fitted cuts for the custom frame and visor.
field_models={'bandit_exo_outfit':'az_field_bandit','renegade_exo_outfit':'az_field_renegade','field_exo_outfit':'az_field_loner'}
detachable.update(field_models)
for sec,name in detachable.items():
 f=allfiles[name]
 if sec in field_models:
  data=f.with_suffix('.cut').read_bytes()
  if st.unpack_from('<I',data,8)[0]!=zlib.crc32(f.read_bytes()):
   raise ValueError('Outdated cut for '+name)
  (out/(name+'.cut')).write_bytes(data)
 else:
  open_exo(f)
 bodies[name]='actors\\'+f.parent.name+'\\'+f.name
 outfits[sec]=name

def section(name,entries):
 return '['+name+']\n'+''.join(f'{k} = {str(v).lower()}\n' for k,v in sorted(entries.items()))+'\n'
cfgtext=section('az_bodies',bodies)+section('az_outfits',outfits)+section('az_faces',dict.fromkeys(faces,True))+section('az_gear',gear)+section('az_helmets',helmets)
cfgtext+=section('az_detachable',{sec:'dynamics\\outfit\\'+(field_models[sec]+'_open_outfit' if sec in field_models else 'az_open_'+sec) for sec in detachable})
for sec in sorted(prototypes):
 cfgtext+=f'![{sec}]\nhelmet_avaliable = true\nvisual = dynamics\\outfit\\az_{sec}\n\n'
(args.output/'configs/mod_system_az_player.ltx').write_text(cfgtext,encoding='ascii')
print(len(bodies),len(outfits),len(helmets))

