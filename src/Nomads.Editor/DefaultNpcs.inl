// The catalog describes spawn slots, never live ALife object IDs.
struct NpcSource {
 const char *map,*key,*section,*faction,*name,*mesh;
 bool random;
 float x,y,z;
};
struct NpcPreview {const NpcSource* source;Item pose;};
xr_vector<NpcPreview> npcs;
int npcPick=-1,npcTop=0;
bool npcTab=false;
bool excluded(int i)const{return removed.count(npcs[i].source->key)!=0;}
void loadNpcs(const char* map){
 static const NpcSource catalog[]={
 #include "NpcCatalog.inl"
 };
 npcs.clear();npcPick=-1;npcTop=0;npcTab=false;
 xr_map<xr_string,int> serial;
 for(const auto& r:catalog){
  if(strcmp(r.map,map))continue;
  Item p;p.x=r.x;p.y=r.y;p.z=r.z;
  auto it=std::find(names.begin(),names.end(),xr_string(r.mesh));
  if(it!=names.end())p.id=int(it-names.begin());
  else Msg("[npc] missing mesh %s (%s)",r.mesh,r.section);
  p.label=!strcmp(r.section,"zat_a2_stalker_barmen")?"Beard (Boroda)":r.name;
  if(p.label.empty()){
   char buf[160];
   sprintf(buf,"%s  %02d",r.faction,++serial[r.faction]);
   p.label=buf;p.label[0]=char(toupper(p.label[0]));
  }
  // Squad members share one engine spawn point. Spread coincident previews
  // around it, without persisting offsets as custom placements.
  for(int attempt=1;attempt<=80;++attempt){
   bool overlap=false;
   for(const auto& other:npcs){
    auto& q=other.pose;
    if(fabsf(p.y-q.y)<1.4f&&_sqr(p.x-q.x)+_sqr(p.z-q.z)<.75f){overlap=true;break;}
   }
   if(!overlap)break;
   float rad=.94f*sqrtf(float(attempt));
   p.x=r.x+cosf(2.4f*attempt)*rad;p.z=r.z+sinf(2.4f*attempt)*rad;
   Fvector from,down;from.set(p.x,r.y+.8f,p.z);down.set(0,-1,0);
   float t=level->distance(from,down,2.f);p.y=t>0&&t<2?from.y-t:r.y;
  }
  npcs.push_back({&r,p});
 }
 Msg("[npc] %s slots=%u exclusions=%u",map,u32(npcs.size()),u32(removed.size()));
}
void toggleNpc(){
 if(npcPick<0||blockSave)return;
 const char* key=npcs[npcPick].source->key;
 mark();
 if(!removed.erase(key)){removed.insert(key);msg="Removed from this scenario";}
 else msg="NPC restored";
}
void focusNpc(){
 if(npcPick<0)return;
 auto& p=npcs[npcPick].pose;
 radius=3.1f;pitch=-.12f;
 Fvector origin;origin.set(p.x,p.y+1.f,p.z);
 // Find a clear view even inside the Skadovsk and other small rooms.
 for(int j=0;j<12;j++){
  float angle=PI+j*(PI/6.f);
  Fvector dir;dir.set(-sinf(angle)*cosf(pitch),-sinf(pitch),-cosf(angle)*cosf(pitch));
  float t=level->distance(origin,dir,3.4f);
  if(t>=3.4f||t<=0){yaw=angle;radius=3.1f;break;}
  if(j==0||t-.2f>radius){radius=_max(.5f,t-.2f);yaw=angle;}
 }
 x=origin.x;y=origin.y;z=origin.z;advance(-radius);
}
void selectNpc(int i,bool focus){
 cancel();clearPick();npcPick=i;npcTab=true;
 if(focus)focusNpc();
 else npcTop=_max(0,i-3);
}
float npcHit(int i){
 const auto& p=npcs[i].pose;
 Item box;box.trigger=true;box.sx=.8f;box.sy=1.9f;box.sz=.8f;
 box.x=p.x;box.y=p.y+.95f;box.z=p.z;
 return boxHit(box);
}
void drawNpcs(ImDrawList* dl){
 dl->PushClipRect({266,58},{W-8,dock()},true);
 for(int i=0;i<int(npcs.size());++i){
  if(excluded(i)||!visible(-1-i))continue;
  const Item& p=npcs[i].pose;
  Fvector v;v.set(p.x-eye.x,p.y+2.12f-eye.y,p.z-eye.z);
  float dist=v.magnitude(),fwd=v.x*sn+v.z*cs,depth=fwd*cp+v.y*sp;
  if(dist>175.f)continue;
  if(depth<.05f){if(dist<6.f)draw(p,i==npcPick?1.f:0.f);continue;}
  float px=W*.5f+(v.x*cs-v.z*sn)*.78f*H/depth;
  float py=H*.5f-(v.y*cp-fwd*sp)*.78f*H/depth;
  if(px<100||px>W+150)continue;
  draw(p,i==npcPick?1.f:0.f);
  if(webActive&&!webLabels)continue;
  if(i!=npcPick&&(dist>28.f||(!*npcs[i].source->name&&dist>9.f)))continue;
  v.mul(1.f/dist);
  if(level->distance(eye,v,dist)<dist-.1f)continue;
  float size=14.f;
  float width=ImGui::GetFont()->CalcTextSizeA(size,FLT_MAX,0,p.label.c_str()).x;
  dl->AddRectFilled({px-width*.5f-6,py-3},{px+width*.5f+6,py+17},IM_COL32(17,21,23,220),4);
  dl->AddText(ImGui::GetFont(),size,{px-width*.5f,py},i==npcPick?IM_COL32(255,193,98,255):IM_COL32(168,228,208,255),p.label.c_str());
 }
 dl->PopClipRect();
}
