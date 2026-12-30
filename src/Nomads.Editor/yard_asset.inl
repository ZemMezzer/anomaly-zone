
struct PropGPU {
 ID3DVertexBuffer* vb=nullptr;
 ref_geom geom;
 xr_vector<LabBatch> batches;
 float w=0,h=0,d=0,ox=0,oy=0,oz=0;
 ~PropGPU(){geom.destroy();if(vb){HW.stats_manager.decrement_stats_vb(vb);_RELEASE(vb);}}
 void load(const xr_string& name){
  xr_vector<FVF::LIT> vertices;
  struct Pose{float x,y,z,yaw;}; Pose poses[1]={};
  u32 count=1;
  auto file=FS.r_open("$game_meshes$",name.c_str());
  if(!file){Msg("[yard] missing %s",name.c_str());return;}
  Fbox box;
  if(file->find_chunk(1)<28){FS.r_close(file);return;}
  file->r_u32();file->r(&box,24);
  Fvector center;box.getcenter(center);ox=-center.x;oy=-center.y;oz=-center.z;
  Msg("[yard] %s %.4f %.4f %.4f",name.c_str(),box.max.x-box.min.x,box.max.y-box.min.y,box.max.z-box.min.z);
  w=box.max.x-box.min.x;h=box.max.y-box.min.y;d=box.max.z-box.min.z;
  if(!(w>0&&h>0&&d>0&&w<300&&h<300&&d<300)){FS.r_close(file);return;}
  auto children=file->open_chunk(9);
  for(u32 k=0;k<128;k++){
   auto part=children?children->open_chunk(k):(k?nullptr:file);
   if(!part)break;
   do{
    if(!part->find_chunk(2))break;
    shared_str tex;part->r_stringZ(tex);
    if(!tex.size())break;
    if(strstr(tex.c_str(),"glow\\")||strstr(tex.c_str(),"lights\\"))break;
    u32 len=part->find_chunk(3);if(len<8)break;
    u32 fmt=part->r_u32(),nv=part->r_u32();
    if(!nv || (len-8)%nv)break;
    u32 stride=(len-8)/nv;
    auto data=(const u8*)part->pointer();
    Msg("[yardpart] %s %u %x",tex.c_str(),stride,fmt);
    if(!tex.size() || tex.size()>200)break;
    xr_string path=tex.c_str();path+=".dds";
    if(!FS.exist("$game_textures$",path.c_str()))break;
    u32 pos=stride==60?0:stride==64?4:stride==70?6:stride==76?8:0;
    if(stride!=60&&stride!=64&&stride!=70&&stride!=76&&stride!=32)break;
    u32 uv=stride==60?48:stride-8;
    u32 ilen=part->find_chunk(4);if(ilen<4)break;
    u32 ni=part->r_u32(),offset=0;
    auto idx=(const u16*)part->pointer();
    if(ni>(ilen-4)/2)break;
    if(part->find_chunk(6)>=28){
     part->advance(16);
     if(part->r_u32()){offset=part->r_u32();ni=3u*part->r_u16();}
    }
    if(ni>1500000 || !ni || ni%3 || offset>(ilen-4)/2 || ni>(ilen-4)/2-offset)break;
    if(stride==32 && fmt!=0x112)break;
    batches.emplace_back();auto& b=batches.back();
    b.first=u32(vertices.size());b.count=count*ni;
    b.material.create("yardedit",tex.c_str());
    for(auto& q:poses){
     float c=cosf(q.yaw),s=sinf(q.yaw);
     for(u32 j=0;j<ni;j++){
      u32 index=idx[offset+j];if(index>=nv)index=0;
      auto src=data+index*stride;
      float p[3],t[2];memcpy(p,src+pos,12);memcpy(t,src+uv,8);
      float x=p[0]-center.x,z=p[2]-center.z;
      FVF::LIT v;v.set(q.x+c*x-s*z,q.y+p[1]-box.min.y,q.z+s*x+c*z,0xffffffff,t[0],t[1]);
      vertices.push_back(v);
     }
    }
   }while(false);
   if(children)part->close();
  }
  if(children)children->close();
  FS.r_close(file);

  if(vertices.empty())return;
  R_CHK(dx10BufferUtils::CreateVertexBuffer(&vb,vertices.data(),u32(vertices.size()*sizeof(FVF::LIT)),true));
  HW.stats_manager.increment_stats_vb(vb);geom.create(FVF::F_LIT,vb,0);
 }
};
