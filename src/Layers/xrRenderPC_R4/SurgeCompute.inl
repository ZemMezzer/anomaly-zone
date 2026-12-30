R"SURGE(
// Fixed 1280x720 reference plane. Second half contains camera-space debris.
struct Sprite { float4 rect, material, extra; };
struct Segment { float4 lineXY; float4 style; };
StructuredBuffer<float4> initial : register(t0);
StructuredBuffer<Segment> bolts : register(t1);
Texture2D<float2> atlas : register(t2);
SamplerState linearClamp : register(s0);
RWStructuredBuffer<Sprite> sprites : register(u0);
RWTexture2D<float4> outputLayer : register(u1);
cbuffer Frame : register(b0) {
 float clockTime, storm, wave, arc;
 uint segmentCount;
 float motionTime; uint overhead, padding;
}
[numthreads(64,1,1)]
void prepare(uint i:SV_GroupIndex,uint3 group:SV_GroupID){
 i+=group.x*64;
 if(i>=960)return;
 float4 p=initial[i];
 float t=motionTime;
 Sprite s;
 if(i<540){
  float h=p.y, angle=p.x+t*(.22+.68*(1-h)*(1-h))-h*5+.09*sin(t+p.x);
  float radius=(.32+2.12*h*h)*(.72+p.z*.54);
  float y=2.68-(1-h)*1.64*smoothstep(2.,9.,t)+.09*sin(angle*3+h*9)+.1*(p.z-.5);
  float z=radius*cos(angle), scale=470./(5.2+z);
  float b=.5+.5*sin(angle*2+h*16);
  float2 center=float2(400,340)+float2(radius*sin(angle)+.115*sin(y*3+t*.67),-y)*scale;
  // On Generators project the same spiral along the vertical axis.
  // Height now controls depth and the lower rings expand as they descend.
  if(overhead){
   scale=250./(1.65+y);
   center=float2(400,225)+float2(radius*sin(angle),z)*scale;
   z=y-1.6;
  }
  float2 size=(.52+h*.95)*scale*p.w*1.632*float2(1,overhead ? 1. : .64+.14*b);
  s.rect=float4(center*1.632-float2(12.8,7.2)-size*.5,size);
  float a=storm*(1-wave*.94)*(.55+.23*b)*(1-smoothstep(.8,1.,h)*.64);
  float light=max(0.,1-h/.45);
  s.material=float4(a,a*(.14+b*.52+h*.27),saturate(a*arc*1.7*light*light),exp(-4.8*z));
  s.extra=float4(smoothstep(0.,1.,.5-z/.5),i%8,0,0);
 }else{
  uint j=i-540;
  float z=p.x*p.x*p.x, phase=frac(p.y+t*.041*(1+z));
  float2 origin=1.6*float2(frac(p.z+t*59*(1+z)/1200)*1200-200,367-phase*(350+z*120)+sin(t*2+j)*19);
  float a=j%9?t*6+j:-.7;
  s.rect=float4(origin-22,44,44);
  s.material=float4(cos(a),sin(a),1.6*(1+z*5)*(j%9?1:2),1.6*(.6+z*1.3));
  s.extra=float4(storm*sin(phase*3.14159265)*(.3+.63*wave),0,0,0);
 }
 sprites[i]=s;
}
float3 boltColor(float4 style,float nearest,float core){
 float4 cover=saturate(style.x*float4(15,6,2,1)+.5-sqrt(nearest))*float4(.094,.267,.6,1);
 return (float3(149,106,255)*cover.x+float3(167,154,255)*cover.y+float3(206,209,255)*cover.z+float3(255,250,255)*cover.w)*style.y*lerp(1.,core,style.z);
}
// Sorted bit sets preserve branch order and the same floating point
// accumulation order across frames. One workgroup covers a 16x16 tile.
groupshared uint mask[256];
groupshared uint occupied[8];
[numthreads(16,16,1)]
void composite(uint3 pixel:SV_DispatchThreadID,uint lane:SV_GroupIndex,uint3 group:SV_GroupID){
 mask[lane]=0;
 if(lane<8)occupied[lane]=0;
 GroupMemoryBarrierWithGroupSync();
 float2 top=group.xy*16.;
 for(uint i=lane;i<960+segmentCount;i+=256){
  float4 box;
  if(i<960){
   if(storm<.01)continue;
   box=sprites[i].rect;
  }else{
   Segment bolt=bolts[i-960];
   float pad=bolt.style.x*15+1;
   box=float4(bolt.lineXY.xy+min(0.,bolt.lineXY.zw)-pad,abs(bolt.lineXY.zw)+2*pad);
  }
  if(all(box.xy<top+16)&&all(box.xy+box.zw>top))
   InterlockedOr(mask[i>>5],1u<<(i&31));
 }
 GroupMemoryBarrierWithGroupSync();
 if(mask[lane])InterlockedOr(occupied[lane>>5],1u<<(lane&31));
 GroupMemoryBarrierWithGroupSync();
 float2 pos=pixel.xy+.5;
 float4 accum=0, debris=0;
 float transmission=1, core=1;
 float3 discharge=0;
 float last=-1, nearest=1e9;
 float4 style=0;
 [loop]for(uint k=0;k<8;k++){
  uint words=occupied[k];
  [loop]while(words){
   uint wi=k*32+firstbitlow(words);
   words&=words-1;
   uint bits=mask[wi];
   [loop]while(bits){
    uint index=wi*32+firstbitlow(bits);
    bits&=bits-1;
    if(index>=960){
     Segment seg=bolts[index-960];
     float2 p=pos-seg.lineXY.xy, d=seg.lineXY.zw;
     p-=d*saturate(dot(p,d)/(dot(d,d)+1.e-6));
     if(last!=seg.style.w){
      discharge+=boltColor(style,nearest,core);
      last=seg.style.w;
      style=seg.style;
      nearest=1e9;
     }
     nearest=min(nearest,dot(p,p));
     continue;
    }
    Sprite s=sprites[index];
    float2 uv=(pos-s.rect.xy)/s.rect.zw;
    if(any(uv<0.)||any(uv>=1.))continue;
    float4 m=s.material;
    if(index<540){
     uv=clamp(uv,.5/112.,1.-.5/112.);
     float2 al=atlas.SampleLevel(linearClamp,float2(uv.x,(uv.y+s.extra.y)/8.),0);
     if(al.x<=.001)continue;
     float3 coeff=m.xyz*al.x;
     coeff.x*=1.-coeff.y;
     coeff.xy*=1.-coeff.z;
     float a=coeff.x+coeff.y+coeff.z;
     float3 col=(float3(17,6,14)+float3(69,5,10)*al.y)*coeff.x+
                (float3(36,5,10)+float3(128,15,13)*al.y)*coeff.y+
                (float3(49,19,38)+float3(148,120,171)*al.y)*coeff.z;
     accum+=float4(col,a)*m.w;
     transmission*=1.-a;
     core*=1.-s.extra.x*a;
    }else{
     float2 v=pos-s.rect.xy-22.;
     float2 r=float2(dot(v,m.xy),dot(v,float2(-m.y,m.x)));
     float2 f=smoothstep(0.,1.,.5+m.zw*.5-abs(r-m.zw*.5));
     float a=s.extra.x*f.x*f.y;
     float3 color=(index-540)%9?float3(16,6,9):float3(255,196,138);
     debris=lerp(debris,float4(color,1),a);
    }
   }
  }
 }
 discharge+=boltColor(style,nearest,core);
 // Dissolve the upper cloud deck into the continuous sky before adding
 // lightning. Work in funnel space so the blend follows the apparent size.
 float2 cloudPos=(pos+float2(12.8,7.2))/1.632;
 float descent=smoothstep(2.,9.,clockTime);
 float2 offset=cloudPos-float2(400.,104.+133.*descent);
 float deck=smoothstep(5.,178.,cloudPos.y);
 float skirt=1.-smoothstep(48.,257.,length(offset*float2(1.,.74)));
 float opacity=lerp(.18,.92,skirt)*deck;
 if(overhead)opacity=.92*(1.-smoothstep(118.,215.,length(cloudPos-float2(400.,225.))));
 float alpha=(1.-transmission)*opacity;
 outputLayer[pixel.xy]=float4(accum.rgb*(alpha/max(1.e-16,accum.a))+discharge,alpha);
 outputLayer[pixel.xy+uint2(0,720)]=float4(debris.rgb/max(debris.a,1.e-9),debris.a);
}
)SURGE"
