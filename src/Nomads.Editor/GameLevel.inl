#include "../../xrEngine/xrLevel.h"
#include "../../xrEngine/fmesh.h"
#include "../../xrCDB/xrCDB.h"
#include "../xrRender/Blender_BmmD.h"

// Read the original X-Ray level through its mounted VFS. No scene conversion
// or game objects are persisted in a scenario.
struct EditorLevel {
 struct Part {
  u32 vertex,count,index,triangles;
  u16 material;
  Fmatrix world;
  Fvector center;
  float radius;
  bool tree;
 };
 struct Buffer {u32 first,count;};
 struct Reader {
  IReader* file;
  Reader(const char* name):file(FS.r_open("$level$",name)){}
  ~Reader(){if(file)FS.r_close(file);}
 };
 xr_vector<Part> parts;
 xr_vector<ref_shader> shaders;
 xr_vector<ref_texture_list> terrain;
 xr_vector<Buffer> vb,ib;
 xr_vector<FSlideWindow> windows;
 ID3DVertexBuffer* vertices=nullptr;
 ID3DIndexBuffer* indices=nullptr;
 ref_geom geometry;
 CDB::MODEL collision;
 CDB::COLLIDER picker;
 Fvector start;
 ~EditorLevel(){
  geometry.destroy();
  _RELEASE(vertices);_RELEASE(indices);
 }
 bool buffers(){
  Reader src("level.geom");
  auto f=src.file;
  if(!f||f->find_chunk(fsL_VB)<4)return false;
  const u32 n=f->r_u32();
  if(!n||n>8192)return false;
  xr_vector<FVF::LIT> data;
  for(u32 i=0;i<n;++i){
   D3DVERTEXELEMENT9 decl[65]={};
   u32 len=0,uv=0;
   for(;len<64;++len){
    if(f->elapsed()<int(sizeof(decl[0])))return false;
    auto& e=decl[len];f->r(&e,sizeof(e));
    if(e.Stream==255)break;
    if(e.Usage==D3DDECLUSAGE_TEXCOORD&&!e.UsageIndex)uv=e.Offset;
   }
   if(len>=64||!len||f->elapsed()<4)return false;
   const u32 stride=D3DXGetDeclVertexSize(decl,0),count=f->r_u32();
   if(stride<24||uv+4>stride||count>u32(f->elapsed())/stride)return false;
   const u32 base=u32(data.size());
   vb.push_back({base,count});data.resize(base+count);
   const auto* p=static_cast<const u8*>(f->pointer());
   for(u32 j=0;j<count;++j,p+=stride){
    const float* pos=reinterpret_cast<const float*>(p);
    const s16* tc=reinterpret_cast<const s16*>(p+uv);
    data[base+j].set(pos[0],pos[1],pos[2],0xffffffff,
      (tc[0]+p[19]/255.f)/1024.f,(tc[1]+p[23]/255.f)/1024.f);
   }
   f->advance(stride*count);
  }
  if(data.empty()||FAILED(dx10BufferUtils::CreateVertexBuffer(&vertices,data.data(),u32(data.size()*sizeof(FVF::LIT)))))return false;
  if(f->find_chunk(fsL_IB)<4)return false;
  const auto m=f->r_u32();
  if(!m||m>8192)return false;
  xr_vector<u16> ids;
  for(u32 i=0;i<m;++i){
   if(f->elapsed()<4)return false;
   u32 count=f->r_u32(),base=u32(ids.size());
   if(count>u32(f->elapsed())/2)return false;
   ib.push_back({base,count});ids.resize(base+count);
   f->r(ids.data()+base,count*2);
  }
  if(ids.empty()||FAILED(dx10BufferUtils::CreateIndexBuffer(&indices,ids.data(),u32(ids.size()*2))))return false;
  geometry.create(FVF::F_LIT,vertices,indices);
  if(f->find_chunk(fsL_SWIS)>=4){
   u32 total=f->r_u32();
   for(u32 i=0;i<total;++i){
    if(f->elapsed()<20)return false;
    f->advance(16);u32 count=f->r_u32();
    if(!count||count>u32(f->elapsed())/sizeof(FSlideWindow))return false;
    FSlideWindow win;f->r(&win,sizeof(win));windows.push_back(win);
    f->advance((count-1)*sizeof(win));
   }
  }
  return true;
 }
 void visual(IReader* f){
  if(f->find_chunk(OGF_HEADER)<sizeof(ogf_header))return;
  ogf_header h;f->r(&h,sizeof(h));
  if(h.shader_id>=shaders.size()||!shaders[h.shader_id]||f->find_chunk(OGF_GCONTAINER)<24)return;
  u32 v=f->r_u32(),base=f->r_u32(),nv=f->r_u32();
  u32 i=f->r_u32(),offset=f->r_u32(),ni=f->r_u32();
  if(v>=vb.size()||i>=ib.size()||base>vb[v].count||nv>vb[v].count-base||
     offset>ib[i].count||ni>ib[i].count-offset)return;
  FSlideWindow win={};
  if(f->find_chunk(OGF_SWIDATA)>=28){
   f->advance(20);f->r(&win,sizeof(win));
  }else if(f->find_chunk(OGF_SWICONTAINER)>=4){
   u32 id=f->r_u32();if(id>=windows.size())return;
   win=windows[id];
  }
  if(win.num_tris){
   if(win.offset>ni||3u*win.num_tris>ni-win.offset)return;
   offset+=win.offset;ni=3u*win.num_tris;
  }
  Part p={};p.material=h.shader_id;p.vertex=vb[v].first+base;p.count=nv;
  p.index=ib[i].first+offset;p.triangles=ni/3;
  p.world.identity();
  p.tree=f->find_chunk(OGF_TREEDEF2)>=sizeof(Fmatrix);
  if(p.tree)f->r(&p.world,sizeof(Fmatrix));
  p.center=h.bs.c;p.radius=h.bs.r;
  parts.push_back(p);
 }
 bool visuals(){
  Reader src("level");
  auto f=src.file;
  if(!f||f->find_chunk(fsL_SHADERS)<4)return false;
  u32 count=f->r_u32();if(count>65536)return false;
  shaders.resize(count);terrain.resize(count);
  for(u32 i=0;i<count;++i){
   xr_string name;f->r_stringZ(name);
   size_t slash=name.find('/');
   if(slash==xr_string::npos)continue;
   xr_string texture=name.substr(slash+1).c_str();
   auto comma=texture.find(',');if(comma!=xr_string::npos)texture.resize(comma);
   if(texture.empty()||texture[0]=='$')continue;
   string_path path;
   if(!FS.exist(path,"$level$",texture.c_str(),".dds")&&!FS.exist(path,"$game_textures$",texture.c_str(),".dds"))continue;
   // Ghost terrain at CNPP has a regular diffuse map and no detail mask.
   if(!strncmp(texture.c_str(),"terrain\\",8)&&texture.find("_ghost")==xr_string::npos){
    auto* resources=dxRenderDeviceRender::Instance().Resources;
    auto* blender=resources->_FindBlender(name.substr(0,slash).c_str());
    const auto* ground=blender&&blender->getDescription().CLS==B_BmmD?static_cast<CBlender_BmmD*>(blender):nullptr;
    xr_string mask=texture+"_mask";
    if(!FS.exist(path,"$level$",mask.c_str(),".dds")&&!FS.exist(path,"$game_textures$",mask.c_str(),".dds"))mask=texture;
    const char* names[]={mask.c_str(),ground?ground->oR_Name:"detail\\ground_grass_01",
      ground?ground->oG_Name:"detail\\ground_asphalt_01",ground?ground->oB_Name:"detail\\ground_earth_01",
      ground?ground->oA_Name:"detail\\ground_mud_01"};
    STextureList textures;
    for(u32 slot=0;slot<5;++slot){
     ref_texture t;t.create(names[slot]);textures.emplace_back(slot,t);
    }
    terrain[i]=resources->_CreateTextureList(textures);
    shaders[i].create("yardlevel_ground",texture.c_str());
    Msg("[level-editor] ground %s %s %s %s %s",names[0],names[1],names[2],names[3],names[4]);
   }else shaders[i].create("yardlevel",texture.c_str());
  }
  auto visuals=f->open_chunk(fsL_VISUALS);
  if(!visuals)return false;
  u32 id=0;
  for(auto part=visuals->open_chunk_iterator(id);part;part=visuals->open_chunk_iterator(id,part))visual(part);
  visuals->close();
  std::sort(parts.begin(),parts.end(),[](const Part& a,const Part& b){return a.material<b.material;});
  return !parts.empty();
 }
 float distance(const Fvector& origin,const Fvector& direction,float limit){
  picker.ray_options(CDB::OPT_ONLYNEAREST);
  picker.ray_query(&collision,origin,direction,limit);
  return picker.r_count()?picker.r_begin()->range:limit;
 }
 bool surface(){
  Reader src("level.cform");auto f=src.file;
  if(!f||f->length()<int(sizeof(hdrCFORM)))return false;
  hdrCFORM h;f->r(&h,sizeof(h));
  if(h.version!=CFORM_CURRENT_VERSION||h.vertcount<4||h.facecount<2||
   u64(h.vertcount)*sizeof(Fvector)+u64(h.facecount)*sizeof(CDB::TRI)!=u64(f->elapsed()))return false;
  auto points=(Fvector*)f->pointer();
  collision.build(points,h.vertcount,(CDB::TRI*)(points+h.vertcount),h.facecount);
  h.aabb.getcenter(start);start.y=h.aabb.max.y+1;
  Fvector down;down.set(0,-1,0);
  start.y+=3-distance(start,down,1000);
  return true;
 }
 void camera(const char* id){
  Reader src("level.ai");auto f=src.file;
  if(!f||f->length()<int(sizeof(hdrNODES)))return;
  hdrNODES h;f->r(&h,sizeof(h));
  bool large=h.version==XRAI_LARGE_VERSION;
  if((!large&&h.version!=XRAI_CURRENT_VERSION)||h.size<=0||
     u64(h.count)*(large?sizeof(NodeCompressed13):sizeof(NodeCompressed))>u64(f->elapsed()))return;
  u32 row=u32((h.aabb.max.z-h.aabb.min.z)/h.size+EPS_L+1.5f);
  Fvector center;h.aabb.getcenter(center);
  if(!strcmp(id,"l01_escape"))center.set(-209,0,-144);
  float best=FLT_MAX;
  for(u32 k=0;k<h.count;k+=_max(1u,h.count/30000)){
   u32 xz,y;
   if(large){const auto& p=((NodeCompressed13*)f->pointer())[k].p;xz=p.xz();y=p.y();}
   else{const auto& p=((NodeCompressed*)f->pointer())[k].p;xz=p.xz();y=p.y();}
   Fvector pt;pt.set(h.aabb.min.x+(xz/row)*h.size,h.aabb.min.y+y*h.size_y/65535.f+1.7f,h.aabb.min.z+(xz%row)*h.size);
   float score=_sqr(pt.x-center.x)+_sqr(pt.z-center.z);
   if(score<best){best=score;start=pt;}
  }
 }
 bool load(const char* id){
  Msg("[level-editor] reading %s",id);
  if(!buffers()){Msg("[level-editor] invalid geometry");return false;}
  if(!visuals()){Msg("[level-editor] no visuals");return false;}
  if(!surface()){Msg("[level-editor] invalid collision");return false;}
  camera(id);
  Msg("[level-editor] %s parts=%u start=%.2f %.2f %.2f",id,u32(parts.size()),start.x,start.y,start.z);
  return true;
 }
 void draw(const Fvector& eye,float sn,float cs,float sp,float cp,float aspect){
  int material=-1;
  for(auto& p:parts){
   Fvector v;v.sub(p.center,eye);
   float z=v.x*sn+v.z*cs,depth=z*cp+v.y*sp;
   if(depth < -p.radius||depth>550+p.radius||fabsf(v.x*cs-v.z*sn)>depth/(1.56f*aspect)+2*p.radius||
      fabsf(v.y*cp-z*sp)>depth/1.56f+2*p.radius)continue;
   if(material!=p.material){
    material=p.material;RCache.set_Shader(shaders[material]);RCache.set_Geometry(geometry);RCache.set_CullMode(CULL_NONE);
    if(terrain[material])RCache.set_Textures(terrain[material]);
    RCache.set_c("ring_eye",eye.x,eye.y,eye.z,aspect);
    RCache.set_c("ring_dir",sn,cs,sp,cp);
   }
   const Fmatrix& m=p.world;
   RCache.set_c("uv_scale",p.tree?.5f:1.f,0.f,0.f,0.f);
   RCache.set_c("axis_x",m._11,m._21,m._31,m._41);
   RCache.set_c("axis_y",m._12,m._22,m._32,m._42);
   RCache.set_c("axis_z",m._13,m._23,m._33,m._43);
   RCache.Render(D3DPT_TRIANGLELIST,p.vertex,0,p.count,p.index,p.triangles);
  }
 }
};
