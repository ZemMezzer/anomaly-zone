#include "../xrRender/dxRenderDeviceRender.h"
extern float ps_surge_preview_time;
extern float surge_elapsed, surge_phase, surge_rate, surge_shelter;
extern u32 surge_stamp;
#include "../xrRender/resourcemanager.h"
#include <algorithm>
namespace surgePreview {
constexpr int W=1280,H=720,S=112;
static constexpr char computeSource[] =
#include "SurgeCompute.inl"
;
struct Segment {float x,y,dx,dy,width,gain,embedded,branch;};
struct Frame {float t,storm,wave,arc; unsigned count; float motion; unsigned overhead,pad;};
constexpr unsigned maxSegments=8192-960;
struct Pt {double x,y;};
struct Renderer {
 unsigned seed=83173;
 float grid[1024*1024],cloud[1024*1024];
 struct Puff {float a,l;};
 Puff atlas[8][S*S];
 float seeds[960][4];
 Segment segments[maxSegments];
 unsigned count=0,branch=0;
 ID3D11ComputeShader *prepare=nullptr,*composite=nullptr;
 ID3D11ShaderResourceView *inputs[3]={};
 ID3D11UnorderedAccessView *outputs[2]={};
 ID3D11Buffer *constants=nullptr,*lines=nullptr;
 ID3D11SamplerState *sampler=nullptr;
 ID3D11Texture2D *tex=nullptr,*noise=nullptr;
 ref_texture view,noiseView,roofView;
 ID3D11Texture2D* roof=nullptr;
 Fvector roofCenter;
 const CDB::MODEL* roofModel=nullptr;
 // Rasterize the first static collision seen by vertical rain. Reuse the
 // noise generator's scratch space. Half-metre samples stay world aligned.
 void updateRoof(){
  if(!g_pGameLevel)return;
  auto& space=g_pGameLevel->ObjectSpace;
  const auto model=space.GetStaticModel();
  if(!model)return;
  const auto& eye=Device.vCameraPosition;
  if(roofModel==model && fabsf(eye.x-roofCenter.x)<64 && fabsf(eye.z-roofCenter.z)<64)return;
  roofModel=model;
  roofCenter.set(floorf(eye.x),eye.y,floorf(eye.z));
  Fvector extent;extent.set(256,1024,256);
  CDB::COLLIDER query;
  query.box_options(0);
  query.box_query(model,roofCenter,extent);
  const auto tris=space.GetStaticTris();
  const auto verts=space.GetStaticVerts();
  std::fill_n(grid,1024*1024,-10000.f);
  for(int i=0;i<query.r_count();++i){
   const auto& tri=tris[query.r_begin()[i].id];
   const auto& a=verts[tri.verts[0]];
   Fvector b,c;b.sub(verts[tri.verts[1]],a);c.sub(verts[tri.verts[2]],a);
   float det=b.x*c.z-b.z*c.x;
   if(fabsf(det)<1.e-7f)continue;
   float x0=(a.x-roofCenter.x)*2+511.5f,z0=(a.z-roofCenter.z)*2+511.5f;
   int left=_max(0,iCeil(x0+2*_min(0.f,_min(b.x,c.x))));
   int right=_min(1023,iFloor(x0+2*_max(0.f,_max(b.x,c.x))));
   int top=_max(0,iCeil(z0+2*_min(0.f,_min(b.z,c.z))));
   int bottom=_min(1023,iFloor(z0+2*_max(0.f,_max(b.z,c.z))));
   for(int z=top;z<=bottom;++z)for(int x=left;x<=right;++x){
    float u=((x-x0)*c.z-(z-z0)*c.x)*(.5f/det);
    float v=((z-z0)*b.x-(x-x0)*b.z)*(.5f/det);
    if(u<-.00001f || v<-.00001f || u+v>1.00001f)continue;
    float& height=grid[z*1024+x];
    height=_max(height,a.y+b.y*u+c.y*v);
   }
  }
  HW.pContext->UpdateSubresource(roof,0,nullptr,grid,4096,0);
 }

 Fvector4 timing,stroke;
 shared_str mappedLevel;
 const CInifile* mappedIni=nullptr;
 Fvector4 bounds,rect,target;
 bool located=false,reported=false,overhead=false;
 static bool atlasRect(LPCSTR key,Fvector4& out){
  if(!key || !*key || !pGameIni || !pGameIni->line_exist(key,"global_rect"))return false;
  out=pGameIni->r_fvector4(key,"global_rect");
  return out.z>out.x && out.w>out.y;
 }
 Fvector4 bearing(){
  Fvector4 direction;
  if(overhead){
   // Fixed east/north basis at the zenith, including at the atlas centre.
   direction.set(0,1,0,1);
   return direction;
  }
  direction.set(0,1,780,0); // north at reference distance for unmapped scenes
  if(!g_pGameLevel || !g_pGameLevel->pLevel || !pGameIni)return direction;
  const shared_str level=g_pGameLevel->name();
  const auto ini=g_pGameLevel->pLevel;
  if(level!=mappedLevel || ini!=mappedIni){
   mappedLevel=level;
   mappedIni=ini;
   reported=false;
   located=atlasRect(level.c_str(),rect) &&
    (atlasRect("l13_generators",target) || atlasRect("l12u_sarcofag",target) ||
     atlasRect("l12_stancia",target));
   if(located && ini->line_exist("level_map","bound_rect")){
    bounds=ini->r_fvector4("level_map","bound_rect");
    located=bounds.z>bounds.x && bounds.w>bounds.y;
   }else located=false;
  }
  if(!located)return direction;
  // PDA atlas Y runs south, while local Z runs north. Convert the
  // observer, not the camera yaw, so a turn cannot move the epicentre.
  const Fvector& eye=Device.vCameraPosition;
  const float x=rect.x+(eye.x-bounds.x)*(rect.z-rect.x)/(bounds.z-bounds.x);
  const float y=rect.w-(eye.z-bounds.y)*(rect.w-rect.y)/(bounds.w-bounds.y);
  const float dx=(target.x+target.z)*.5f-x;
  const float dz=y-(target.y+target.w)*.5f;
  const float distance=sqrtf(dx*dx+dz*dz);
  direction.z=distance;
  if(distance>.001f)direction.set(dx/distance,dz/distance,distance,0);
  if(!reported && timing.y>0){
   Msg("[Surge] %s atlas=(%.2f,%.2f) target=(%.2f,%.2f) bearingXZ=(%.5f,%.5f) distance=%.2f",
    level.c_str(),x,y,x+dx,y-dz,direction.x,direction.y,distance);
   reported=true;
  }
  return direction;
 }
 float prev=-1, elapsed=-1, shelter=0;
 double rnd(){seed=seed*1664525u+1013904223u;return seed/4294967296.;}
 static double smooth(double x){return x<=0?0:x>=1?1:x*x*(3-2*x);}
 double n(double x,double y){
  x+=8192;y+=8192;
  int i=int(x),j=int(y); double u=x-i,v=y-j;
  int a=(j&1023)<<10,d=((j+1)&1023)<<10,k=(i+1)&1023;i&=1023;
  return (cloud[a+i]*(1-u)+cloud[a+k]*u)*(1-v)+(cloud[d+i]*(1-u)+cloud[d+k]*u)*v;
 }
 void init(){
  for(auto& f:grid) f=float(rnd());
  ZeroMemory(cloud,sizeof(cloud));

  double amp=.43;
  for(int size=256;size;size/=2,amp*=.62){
   int mask=1024/size-1;
   for(int y=0;y<1024;y++){
    int j=y/size,a=j*1024,d=((j+1)&mask)*1024;
    double v=smooth(double(y)/size-j);
    for(int x=0;x<1024;x++){
     int i=x/size,k=(i+1)&mask; double u=smooth(double(x)/size-i);
     cloud[y*1024+x]+=float(amp*((grid[a+i]*(1-u)+grid[a+k]*u)*(1-v)+(grid[d+i]*(1-u)+grid[d+k]*u)*v));
    }
   }
  }
  for(int i=0;i<800*450;i++)rnd(); // reference grain precedes the 540 random cells
  for(int k=0;k<8;k++)for(int j=0;j<S;j++)for(int i=0;i<S;i++){
   double x=i/56.-1,y=j/56.-1,tr=1,light=0;
   for(int m=0;m<15&&tr>.01;m++){
    double z=.98-m*.14,f=n(175*k+x*255+z*64,311*k+y*255-z*97)-.52;
    double d=smooth((.56-x*x-y*y-z*z+f*1.3)*3)*.58;
    light+=tr*d*smooth(.46-y*.65+f*1.9+z*.23);tr*=1-d;
   }
   atlas[k][j*S+i]={float(round(255*(1-tr))/255),float(round(255*light/(1.001-tr))/255)};
  }
  for(int i=0;i<540;i++){
   auto& c=seeds[i];
   c[0]=float(rnd()*6.283);c[1]=float(rnd());c[2]=float(rnd());c[3]=float(.6+.68*rnd());
  }
  seed=543;
  for(int i=540;i<960;i++){
   for(int j=0;j<3;j++)seeds[i][j]=float(rnd());
   seeds[i][3]=0;
  }
  D3D11_TEXTURE2D_DESC desc={};
  desc.Width=W;desc.Height=H*2;desc.MipLevels=desc.ArraySize=desc.SampleDesc.Count=1;
  desc.Format=DXGI_FORMAT_R32G32B32A32_FLOAT;desc.BindFlags=D3D11_BIND_SHADER_RESOURCE|D3D11_BIND_UNORDERED_ACCESS;
  CHK_DX(HW.pDevice->CreateTexture2D(&desc,nullptr,&tex));
  CHK_DX(HW.pDevice->CreateUnorderedAccessView(tex,nullptr,&outputs[1]));
  desc.BindFlags=D3D11_BIND_SHADER_RESOURCE;
  view=dxRenderDeviceRender::Instance().Resources->_CreateTexture("$user$surge_preview");
  view->surface_set(tex);
  desc.Width=desc.Height=1024;desc.Format=DXGI_FORMAT_R32_FLOAT;
  D3D11_SUBRESOURCE_DATA data={cloud,4096,0};
  CHK_DX(HW.pDevice->CreateTexture2D(&desc,&data,&noise));
  noiseView=dxRenderDeviceRender::Instance().Resources->_CreateTexture("$user$surge_noise");
  noiseView->surface_set(noise);
  CHK_DX(HW.pDevice->CreateTexture2D(&desc,nullptr,&roof));
  roofView=dxRenderDeviceRender::Instance().Resources->_CreateTexture("$user$surge_roof");
  roofView->surface_set(roof);
  desc.Width=S;desc.Height=S*8;desc.Format=DXGI_FORMAT_R32G32_FLOAT;
  D3D11_SUBRESOURCE_DATA tiles={atlas,S*sizeof(Puff),0};
  ID3D11Texture2D* tileTexture=nullptr;
  CHK_DX(HW.pDevice->CreateTexture2D(&desc,&tiles,&tileTexture));
  CHK_DX(HW.pDevice->CreateShaderResourceView(tileTexture,nullptr,&inputs[2]));
  _RELEASE(tileTexture);
  D3D11_SAMPLER_DESC sd={};
  sd.Filter=D3D11_FILTER_MIN_MAG_LINEAR_MIP_POINT;
  sd.AddressU=sd.AddressV=sd.AddressW=D3D11_TEXTURE_ADDRESS_CLAMP;
  sd.ComparisonFunc=D3D11_COMPARISON_NEVER;sd.MaxAnisotropy=1;
  CHK_DX(HW.pDevice->CreateSamplerState(&sd,&sampler));
  D3D11_BUFFER_DESC bd={};
  bd.BindFlags=D3D11_BIND_CONSTANT_BUFFER;bd.ByteWidth=sizeof(Frame);
  CHK_DX(HW.pDevice->CreateBuffer(&bd,nullptr,&constants));
  bd.MiscFlags=D3D11_RESOURCE_MISC_BUFFER_STRUCTURED;
  bd.BindFlags=D3D11_BIND_SHADER_RESOURCE;
  bd.ByteWidth=sizeof(seeds);bd.StructureByteStride=16;
  ID3D11Buffer* buffer=nullptr;
  D3D11_SUBRESOURCE_DATA initial={seeds,0,0};
  CHK_DX(HW.pDevice->CreateBuffer(&bd,&initial,&buffer));
  CHK_DX(HW.pDevice->CreateShaderResourceView(buffer,nullptr,&inputs[0]));
  _RELEASE(buffer);
  bd.ByteWidth=sizeof(segments);bd.StructureByteStride=sizeof(Segment);
  CHK_DX(HW.pDevice->CreateBuffer(&bd,nullptr,&lines));
  CHK_DX(HW.pDevice->CreateShaderResourceView(lines,nullptr,&inputs[1]));
  bd.BindFlags=D3D11_BIND_UNORDERED_ACCESS;
  bd.StructureByteStride=48;bd.ByteWidth=960*48;
  CHK_DX(HW.pDevice->CreateBuffer(&bd,nullptr,&buffer));
  D3D11_UNORDERED_ACCESS_VIEW_DESC ud={};
  ud.ViewDimension=D3D11_UAV_DIMENSION_BUFFER;ud.Buffer.NumElements=960;
  CHK_DX(HW.pDevice->CreateUnorderedAccessView(buffer,&ud,&outputs[0]));
  _RELEASE(buffer);
  compile("prepare",&prepare);
  compile("composite",&composite);
 }
 void compile(const char* entry,ID3D11ComputeShader** result){
  ID3DBlob *code=nullptr,*errors=nullptr;
  HRESULT hr=D3DCompile(computeSource,sizeof(computeSource)-1,"SurgeCompute",nullptr,nullptr,
   entry,"cs_5_0",D3DCOMPILE_OPTIMIZATION_LEVEL3,0,&code,&errors);
  if(errors){Msg("[Surge] %s",(const char*)errors->GetBufferPointer());_RELEASE(errors);}
  if(FAILED(hr) || !code){ Msg("[Surge] Cannot compile %s (%08x)",entry,unsigned(hr)); _RELEASE(code); return; }
  CHK_DX(HW.pDevice->CreateComputeShader(code->GetBufferPointer(),code->GetBufferSize(),nullptr,result));
  _RELEASE(code);
 }
 ~Renderer(){
  view->surface_set(nullptr);noiseView->surface_set(nullptr);roofView->surface_set(nullptr);_RELEASE(roof);
  for(auto& v:inputs){_RELEASE(v);}
  for(auto& v:outputs){_RELEASE(v);}
  _RELEASE(constants);_RELEASE(lines);_RELEASE(sampler);
  _RELEASE(prepare);_RELEASE(composite);_RELEASE(tex);_RELEASE(noise);
 }
 void dispatch(const Frame& frameData){
  auto ctx=HW.pContext;
  if(count){
   D3D11_BOX range={0,0,0,UINT(count*sizeof(Segment)),1,1};
   ctx->UpdateSubresource(lines,0,&range,segments,0,0);
  }
  ctx->UpdateSubresource(constants,0,nullptr,&frameData,0,0);
  // Restore bindings touched outside the engine state cache.
  ID3D11ComputeShader* oldShader=nullptr;
  ID3D11Buffer* oldBuffer=nullptr;
  ID3D11SamplerState* oldSampler=nullptr;
  ID3D11ShaderResourceView* oldInputs[3]={};
  ID3D11UnorderedAccessView* oldOutputs[2]={};
  ctx->CSGetShader(&oldShader,nullptr,nullptr);
  ctx->CSGetConstantBuffers(0,1,&oldBuffer);
  ctx->CSGetSamplers(0,1,&oldSampler);
  ctx->CSGetShaderResources(0,3,oldInputs);
  ctx->CSGetUnorderedAccessViews(0,2,oldOutputs);
  ctx->CSSetConstantBuffers(0,1,&constants);
  ctx->CSSetSamplers(0,1,&sampler);
  ctx->CSSetShaderResources(0,3,inputs);
  ctx->CSSetUnorderedAccessViews(0,2,outputs,nullptr);
  ctx->CSSetShader(prepare,nullptr,0);
  ctx->Dispatch(15,1,1);
  ctx->CSSetShader(composite,nullptr,0);
  ctx->Dispatch(W/16,H/16,1);
  ctx->CSSetUnorderedAccessViews(0,2,oldOutputs,nullptr);
  ctx->CSSetShaderResources(0,3,oldInputs);
  ctx->CSSetSamplers(0,1,&oldSampler);
  ctx->CSSetConstantBuffers(0,1,&oldBuffer);
  ctx->CSSetShader(oldShader,nullptr,0);
  for(auto& v:oldInputs){_RELEASE(v);}
  for(auto& v:oldOutputs){_RELEASE(v);}
  _RELEASE(oldShader);_RELEASE(oldBuffer);_RELEASE(oldSampler);
 }
 void bolt(Pt a,Pt b,double w,int depth,double gain,bool embedded=false){
  Pt pts[1024];int points=1;pts[0]=a;
  auto split=[&](auto& self,Pt p,Pt q,double len)->void{
   if(len<3){pts[points++]=q;return;}
   double f=(rnd()-.5)*.41;
   Pt mid={(p.x+q.x)/2+(p.y-q.y)*f,(p.y+q.y)/2+(q.x-p.x)*f};
   self(self,p,mid,len*.53);
   if(depth>0&&len>28&&rnd()<.32)bolt(mid,{mid.x+(rnd()-.5)*len*1.65,mid.y+len*(.35+rnd()*.5)},w*.45,depth-1,gain,embedded);
   self(self,mid,q,len*.53);
  };
  split(split,a,b,hypot(b.x-a.x,b.y-a.y));
  ++branch;
  for(int j=1;j<points && count<maxSegments;j++){
   segments[count++]={float(pts[j-1].x*1.632-12.8),float(pts[j-1].y*1.632-7.2),
    float((pts[j].x-pts[j-1].x)*1.632),float((pts[j].y-pts[j-1].y)*1.632),
    float(w*.816),float(gain),embedded?1.f:0.f,float(branch)};
  }
 }
 // Cloud-to-ground leaders on either side of the epicentre. Each return
 // stroke reuses the same branches instead of jumping to another location.
 struct Strike { double at,x,y,end;unsigned key; };
 void frame(double seconds,float clock){
  if(!prepare || !composite){timing.set(0,0,0,0);stroke.set(0,0,0,0);return;}
  // Keep the original peak and decay. Start the descent after the red sky settles.
  const double d=seconds-8.;
  const double t=d<=0 ? 1. : d<12. ? 1.+d*.5+d*d/72. : seconds-11.;
  const double tint=smooth((seconds-.5)/5.5)*(1.-smooth((t-20.)/4.));
  const double shape=smooth(d/9.);
  const double charge=smooth((d-6.)/4.);
  const Strike strikesEarly[]={{3.50,305,47,321,8201},{6.58,596,61,696,9321},
    {9.92,58,85,38,4034},{13.04,678,74,628,3703}};
  double pulse=0,origin=0,altitude=0;
  unsigned active=0;
  for(unsigned i=0;i<4;i++){
   const double age=seconds-strikesEarly[i].at;
   if(age<0 || age>.8)continue;
   pulse=exp(-age*8);
   if(age>.13)pulse+=.58*exp(-18*(age-.13));
   active=i;origin=strikesEarly[i].x;altitude=strikesEarly[i].y;
  }
  const bool zenith=g_pGameLevel && g_pGameLevel->name().c_str() && !strcmp(g_pGameLevel->name().c_str(),"l13_generators");
  if(prev!=float(seconds) || clock!=elapsed || overhead!=zenith){
   overhead=zenith;
   elapsed=clock;
   prev=float(seconds);count=branch=0;
   double storm=smooth((t-1)/6)*(1-smooth((t-20)/4)),wave=smooth((t-16)/4.5);
   double strikes[]={5.2,7.6,10,12,14.6,16.2,18.4,19.7};
   int idx=0;while(idx<7&&strikes[idx+1]<=t)idx++;
   double dt=t-strikes[idx],flash=dt<0?0:charge*exp(-dt*4);
   double arc=charge*storm*(.41+.12*sin(5*t)+.13*cos(t*3)+flash*.62);
   double growth=smooth((t-2)/7);
   Pt start={400+sin(t*.67+3)*10,104+133*growth};
   if(overhead)start={400,225};
   seed=123+idx*719+int(t*6);
   if(arc>.02){
    double gain=(arc>1?1:arc)*(1-wave*.88);
    if(overhead){
     // Seen along its axis, the central discharge stays inside the eye.
     bolt(start,{412,239},1.04,2,gain,true);
    }else{
     bolt(start,{405,341},1.04,2,gain,true);
     bolt({start.x+4,start.y},{406,341},.58,1,gain,true);
    }
   }
   // Ordinary lightning is in front of the cloud, still behind scene geometry.
   if(pulse>.01){
    const Strike& s=strikesEarly[active];
    seed=s.key;
    bolt({s.x,s.y},{s.end,345},1.24,3,pulse);
   }
   if(arc>.02&&flash>.04){
     int sign=idx%2?1:-1;
     Pt fork={start.x+sign*235,15};
     bolt(start,fork,1.15,3,flash*(1-wave*.7));
     bolt(fork,{start.x+sign*288,345},1.3,3,flash*(1-wave*.7));
   }
   dispatch({float(t),float(storm),float(wave),float(arc),count,clock<0?float(t):clock*.65f,overhead?1u:0u,0u});
  }
  timing.set(float(t),float(tint),float(shape),float(charge));
  stroke.set(float(pulse),float(origin),float(altitude),0.f);
 }
};
static Renderer* instance=nullptr;
void bind(){
 if(!instance || instance->timing.y<=0){
  RCache.set_c("surge_time",0.f,0.f,0.f,0.f);
  return;
 }
 {
  RCache.set_c("surge_time",instance->timing);
  RCache.set_c("surge_clock",instance->elapsed,instance->shelter,instance->roofCenter.x,instance->roofCenter.z);
  RCache.set_c("surge_stroke",instance->stroke);
  RCache.set_c("surge_bearing",instance->bearing());
 }
}
void update(){
 const bool preview=strstr(Core.Params,"-surge_preview")!=nullptr;
 const float dt=float(Device.dwTimeGlobal-surge_stamp)*.001f;
 const float phase=preview?ps_surge_preview_time:surge_phase+dt*surge_rate;
 if(!preview && (surge_elapsed<0 || dt>4.f || phase>=35.f)){
  if(instance){instance->timing.set(0,0,0,0);instance->prev=-1;instance->roofModel=nullptr;}
  return;
 }
 if(!instance){instance=xr_new<Renderer>();instance->init();}
 const float target=preview?0.f:surge_shelter;
 if(instance->prev<0)instance->shelter=target;
 else instance->shelter+=clampr(target-instance->shelter,-Device.fTimeDelta*3.f,Device.fTimeDelta*3.f);
 instance->updateRoof();
 instance->frame(phase,preview?-1.f:surge_elapsed+dt);
}
}
void releaseSurgePreview(){xr_delete(surgePreview::instance);}
