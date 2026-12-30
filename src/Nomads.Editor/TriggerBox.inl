// Empty nodes use their world position as center and Scale as full dimensions in metres.
bool insideTrigger(const Item& p,const Fvector& point)const{
 if(!p.trigger)return false;
 YardAxes axes(p.a,p.rx,p.rz);
 Fvector d;d.set(point.x-p.x,point.y-p.y,point.z-p.z);
 return fabsf(d.dotproduct(axes.axis[0]))<=p.sx*.5f &&
        fabsf(d.dotproduct(axes.axis[1]))<=p.sy*.5f &&
        fabsf(d.dotproduct(axes.axis[2]))<=p.sz*.5f;
}
void drawTriggers(ImDrawList* dl){
 dl->PushClipRect({265,0},{W,dock()},true);
 for(int i=0;i<int(items.size());++i){
  const auto& p=items[i];
  if(!p.trigger||!visible(p.uid))continue;
  YardAxes axes(p.a,p.rx,p.rz);
  Fvector corners[8];
  for(int j=0;j<8;++j){
   Fvector v;v.set(p.x-eye.x,p.y-eye.y,p.z-eye.z);
   v.mad(axes.axis[0],(j&1?.5f:-.5f)*p.sx);
   v.mad(axes.axis[1],(j&2?.5f:-.5f)*p.sy);
   v.mad(axes.axis[2],(j&4?.5f:-.5f)*p.sz);
   float forward=v.x*sn+v.z*cs;
   corners[j].set(v.x*cs-v.z*sn,v.y*cp-forward*sp,forward*cp+v.y*sp);
  }
  const bool selected=chosen(i);
  ImU32 color=insideTrigger(p,eye)?IM_COL32(98,238,146,230):
    selected?IM_COL32(255,187,88,245):IM_COL32(193,151,255,210);
  auto screen=[&](Fvector v){return ImVec2(W*.5f+v.x*.78f*H/v.z,H*.5f-v.y*.78f*H/v.z);};
  for(int j=0;j<8;++j)for(int bit=1;bit<=4;bit*=2)if(!(j&bit)){
   Fvector a=corners[j],b=corners[j|bit];
   if(a.z>b.z)std::swap(a,b);
   if(b.z<=.06f)continue;
   if(a.z<.06f){
    float t=(.06f-a.z)/(b.z-a.z);
    a.x+=t*(b.x-a.x);a.y+=t*(b.y-a.y);a.z=.06f;
   }
   dl->AddLine(screen(a),screen(b),color,selected?2.f:1.f);
  }
 }
 dl->PopClipRect();
}
