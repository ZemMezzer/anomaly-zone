#include "yard_inspector.inl"
 void draw(const Item& p,float focus){
  if(p.id<0)return;
  auto m=model(p.id);if(!m->vb)return;
  for(auto& b:m->batches){
   RCache.set_Shader(b.material);RCache.set_Geometry(m->geom);RCache.set_CullMode(CULL_NONE);
   RCache.set_c("ring_eye",x,y,z,H/W);RCache.set_c("ring_dir",sn,cs,sp,cp);
   RCache.set_c("stretch",p.sx,p.sy,p.sz,m->h*.5f);
   RCache.set_c("tilt",p.rx,p.rz,half(p),0.f);
   RCache.set_c("pose",p.x,p.y,p.z,p.a);RCache.set_c("highlight",focus,0.f,0.f,0.f);
   RCache.Render(D3DPT_TRIANGLELIST,b.first,b.count/3);
  }
 }
 ID3D11Texture2D* atlas=nullptr;
 ID3D11ShaderResourceView* view=nullptr;
 int readyScroll=-1;
 int aw=0,ah=0,hover=-1;
 float angle=0;
 void releaseAtlas(){_RELEASE(view);_RELEASE(atlas);}
 int rows(){return _max(1,_min(20,int((W-96)/117)));}
 float tileW(){return (W-96)/rows();}
 float tileY(){return dock()+(W>=1170?45:78);}
 int tileIndex(){return mx>=48&&mx<W-48&&my>=tileY()&&my<H-18?int((mx-48)/tileW()):-1;}
 void preview(int id,float cx,float cy,float r,float a){
  auto m=model(id);if(!m->vb)return;
  float scale=1.94f/sqrtf(m->w*m->w+m->h*m->h+m->d*m->d);
  for(auto& b:m->batches){
   RCache.set_Shader(b.material);RCache.set_Geometry(m->geom);RCache.set_CullMode(CULL_NONE);
   RCache.set_c("ring_eye",0.f,m->h*.5f,0.f,-scale);
   RCache.set_c("ring_dir",2*cx/W-1,1-2*cy/H,2*r/W,2*r/H);
   RCache.set_c("pose",0.f,0.f,0.f,a);RCache.set_c("highlight",0.f,1.f,0.f,0.f);
   RCache.Render(D3DPT_TRIANGLELIST,b.first,b.count/3);
  }
 }
 void thumbs(){
  if(!webActive&&my>=dock()&&!exitAsk&&drag<0)scroll-=wheel*2;
  clamp(scroll,0,_max(0,int(shown.size())-rows()));
  int j=webActive?-1:tileIndex();
  int id=(!right&&!exitAsk&&j>=0&&j<rows()&&scroll+j<int(shown.size()))?shown[scroll+j]:-1;
  if(id!=hover)angle=-.48f;
  hover=id;angle+=.69f*_min(.06f,Device.fTimeDelta);
  if(cache.size()>36+items.size()){
   xr_set<int> keep;
   for(auto& p:items)keep.insert(p.id);
   for(auto& npc:npcs)keep.insert(npc.pose.id);
   if(placing)keep.insert(ghost.id);
   for(int i=0;i<rows()&&scroll+i<int(shown.size());i++)keep.insert(shown[scroll+i]);
   for(auto it=cache.begin();it!=cache.end();)
    if(keep.count(it->first))++it;else{xr_delete(it->second);it=cache.erase(it);}
  }
  if(shown.empty()||(hover<0&&view&&aw==int(W)&&ah==int(H)&&readyScroll==scroll))return;
  readyScroll=-1;
  ID3D11Resource* back=nullptr;HW.pBaseRT->GetResource(&back);
  if(!atlas||aw!=int(W)||ah!=int(H)){
   releaseAtlas();aw=int(W);ah=int(H);
   D3D11_TEXTURE2D_DESC desc={};static_cast<ID3D11Texture2D*>(back)->GetDesc(&desc);
   desc.BindFlags=D3D11_BIND_SHADER_RESOURCE;desc.MiscFlags=0;
   if(desc.SampleDesc.Count!=1||FAILED(HW.pDevice->CreateTexture2D(&desc,nullptr,&atlas))||
     FAILED(HW.pDevice->CreateShaderResourceView(atlas,nullptr,&view))){releaseAtlas();back->Release();return;}
  }
  float bg[4]={.147f,.178f,.195f,1};
  HW.pContext->ClearRenderTargetView(HW.pBaseRT,bg);
  HW.pContext->ClearDepthStencilView(HW.pBaseZB,D3D11_CLEAR_DEPTH,1.f,0);
  bool complete=true;
  bool loaded=hover>=0&&!cache.count(hover);
  if(hover>=0)preview(hover,W-160,160,154,angle);
  for(int i=0;i<rows()&&scroll+i<int(shown.size());i++){
   int k=shown[scroll+i];
   if(!cache.count(k)){if(loaded){complete=false;continue;}loaded=true;}
   preview(k,48.f+96*(i%4),48.f+96*(i/4),46.f,-.55f);
  }
  if(complete)readyScroll=scroll;
  HW.pContext->CopyResource(atlas,back);back->Release();
 }
 void tick(){
  pollPreview();
  GetUICursor().Hide();
  if(!capture){IR_Capture();capture=true;mx=Device.dwWidth*.5f;my=Device.dwHeight*.5f;}
  if(quit){Console->Execute("quit");quit=false;return;}
  W=float(Device.dwWidth);H=float(Device.dwHeight);
  if(page!=Editing){
   for(int k:keys){modalKey(k);if(page==Editing||pending)break;}
   keys.clear();if(page!=Editing)return;
  }
  for(int k:keys)key(k);keys.clear();
  bool shift=down(DIK_LSHIFT),ctrl=down(DIK_LCONTROL)||down(DIK_RCONTROL);
  sn=sinf(yaw);cs=cosf(yaw);sp=sinf(pitch);cp=cosf(pitch);
  if(nav==Fly&&!ctrl&&!exitAsk){
   float speed=_min(Device.fTimeDelta,.06f)*flySpeed*(shift?3.5f:1.f);
   float f=speed*(down(DIK_W)-down(DIK_S)),s=speed*(down(DIK_D)-down(DIK_A));
   advance(f);x+=cs*s;z-=sn*s;y+=speed*(down(DIK_E)-down(DIK_Q));
  }
  eye.set(x,y,z);
  float u=(2*mx-W)/H/1.56f,v=(H-2*my)/H/1.56f;
  ray.set(sn*(cp-sp*v)+cs*u,sp+v*cp,cs*(cp-sp*v)-sn*u);
  ray.normalize();
 }
 void frame(){
  bool shift=down(DIK_LSHIFT),ctrl=down(DIK_LCONTROL)||down(DIK_RCONTROL);
  if(strstr(Core.Params,"-yard_test")){
   static int step=0;++step;
   if(step==2&&!items.empty())Msg("[trigger] restored=%d",int(items.back().trigger));
   if(step==8){clearPick();items.clear();search="box_wood_01.ogf";filter();if(shown.size())start(shown.front());}
   if(step==9){mx=W*.54f;my=H*.63f;left=true;}
   if(step==10&&sel>=0){wheel=2;}
   if(step==2){mx=70;my=239;}
   if(step==12&&!items.empty()){
    sel=0;tool=0;mx=W*.55f;my=H*.55f;
    focusObject();float a=x,b=y,c=z;
    IR_OnMousePress(1);IR_OnMouseMove(40,15);IR_OnMouseWheel(1);IR_OnMouseRelease(1);
    IR_OnMousePress(2);IR_OnMouseMove(30,-12);IR_OnMouseRelease(2);
    advance(radius);float ox=x,oy=y,oz=z;advance(-radius);
    nav=Orbit;right=true;held=0;IR_OnMouseMove(100,-24);IR_OnMouseRelease(0);
    advance(radius);float drift=fabsf(ox-x)+fabsf(oy-y)+fabsf(oz-z);advance(-radius);
    Msg("[editor] orbit drift=%.6f",drift);
    Msg("[editor] cursor=%d speed=%.2f moved=%d released=%d",int(GetUICursor().IsVisible()),flySpeed,int(x!=a||y!=b||z!=c),int(!right));
   }
   if(step==13&&sel>=0){
    field=9;entry="Tes";input(DIK_T,false);finish();field=10;entry="Crate";finish();
    field=11;entry="Props";finish();field=6;entry="1.75";finish();
    field=3;entry="24";finish();field=5;entry="-16";finish();
    save();tool=1;
   }
   if(step>=16&&step<=19){
    if(step>16)Msg("[toolbar] tool=%d sel=%d items=%u placing=%d",tool,sel,u32(items.size()),int(placing));
    if(step<19){mx=toolLeft()+(step-16+.5f)*toolWidth();my=33;left=true;}
   }
   if(step==21&&sel>=0){
    Item original=items[sel];float err=0,axisErr=0;tool=1;
    for(int mode=0;mode<4;++mode){
     localAxes=mode&1;pivot=mode&2;auto q=original;auto fixed=anchor(q);
     for(int i=0;i<90;++i){
      int idx=i%3;Fvector axis=handles(q).axis[idx];rotateAxis(q,idx,.31f);pin(q,fixed);
      err=_max(err,anchor(q).distance_to(fixed));axisErr=_max(axisErr,axis.distance_to(handles(q).axis[idx]));
     }
    }
    pivot=localAxes=false;clipboardKey(DIK_C);clipboardKey(DIK_D);clipboardKey(DIK_V);
    Msg("[pivot] drift=%.7f axis=%.7f copies=%u tag=%s",err,axisErr,u32(items.size()),items[sel].tag.c_str());
    undo(false);undo(false);sel=0;
   }
   if(step==24&&sel>=0){
    yaw=pitch=sn=sp=0;cs=cp=1;focusObject();ray.set(0,0,1);
    auto dl=ImGui::GetForegroundDrawList();
    Item original=items[sel];
    Msg("[editor] hit=%.4f",boxHit(original));
    for(tool=0;tool<3;++tool){
     auto& q=items[sel];q=original;q.rx=q.rz=q.a=0;focusObject();
     mx=W*.5f+(tool==0?65:tool==1?56:0);my=H*.5f-(tool==1?56:0);eye.set(x,y,z);ray.set(mx-W*.5f,H*.5f-my,.78f*H);ray.normalize();
     left=heldLeft=true;gizmo(dl,true);
     int handle=drag;left=heldLeft=false;mx+=32;ray.set(mx-W*.5f,H*.5f-my,.78f*H);ray.normalize();gizmo(dl,true);
     Msg("[editor] tool=%d axis=%d x=%.3f rz=%.3f sx=%.3f",tool,handle,q.x,q.rz,q.sx);
    }
    items[sel]=original;tool=2;
   }
   if(step==14||step==31||step==48||step==65){search.clear();group=1;sub=10+(step-14)/17;filter();mx=50;my=239;Msg("[editor] category=%d found=%u",sub,u32(shown.size()));}
   if(step==30&&!items.empty()){
    clearPick();pick(0);clipboardKey(DIK_D);items[1].x+=3;pick(0,true);groupItems(false);
    beginRename();entry="Workshop";finish();save();clearPick();
   }
   if(step==32){mx=78;my=94;left=true;}
   if(step==33&&sel>=0){
    Item old=items[sel];float a=items[0].x,b=items[1].x;
    items[sel].x+=2;inheritTransform(sel,old);
    Msg("[tree] parent=%s dx=%.2f %.2f",items[sel].label.c_str(),items[0].x-a,items[1].x-b);
    createEmpty(true);entry="Socket";finish();
    auto& box=items[sel];box.trigger=true;box.sx=6;box.sy=2;box.sz=3;box.a=1.5707963f;
    Fvector test;test.set(box.x,box.y,box.z+2);
    bool inside=insideTrigger(box,test);test.set(box.x+2,box.y,box.z);
    Msg("[trigger] inside=%d outside=%d",int(inside),int(!insideTrigger(box,test)));
    save();clearPick();
   }
   if(step==34){mx=72;my=120;left=heldLeft=true;}
   if(step==35){my=172;heldLeft=false;}
   if(step==36){
    Msg("[tree] child=%d socket=%d",items.back().parent,items[2].uid);
    undo(false);Msg("[tree] undo parent=%d",items[0].parent);
   }
   if(step==37){mx=58;my=tileY()+16;}
   if(step==38){left=true;}
   if(step==39){Msg("[tree] catalog=%d placing=%d",hover,int(placing));cancel();}
   if(step==11){undo(false);undo(true);save();}
  }
  auto dl=ImGui::GetForegroundDrawList();
  const ImU32 amber=IM_COL32(248,182,91,255),white=IM_COL32(242,241,230,255),muted=IM_COL32(160,177,181,255);
  auto text=[&](float a,float b,const char* str,ImU32 col,float size=16.f){dl->AddText(ImGui::GetFont(),size,{a,b},col,str);};
  auto rect=[&](float a,float b,float w,float h,ImU32 col){dl->AddRectFilled({a,b},{a+w,b+h},col,4.f);};
  auto btn=[&](float a,float b,float w,const char* str,bool on=false){
   bool hot=mx>=a&&mx<a+w&&my>=b&&my<b+29;
   rect(a,b,w,29,on?IM_COL32(110,74,38,255):hot?IM_COL32(62,72,76,255):IM_COL32(36,42,45,255));
   text(a+8,b+6,str,hot||on?amber:white,15);return hot&&left;
  };
  char buf[512];
  drawTriggers(dl);
  #include "HierarchyPanel.inl"
  if(sel>=0&&!placing){
   auto& p=items[sel];float a=W-314;
   rect(a,10,304,390,IM_COL32(17,21,23,248));
   text(a+14,22,"Inspector",amber,19);
   sprintf(buf,"#%03d",sel+1);text(a+236,24,buf,muted);
   xr_string name=p.id<0?(p.trigger?"Trigger Box  /  Size in metres":"Empty"):names[p.id].c_str();name=name.substr(name.find_last_of('\\')+1);
   text(a+14,49,name.substr(0,32).c_str(),muted,14);
   auto edit=[&](int i,float px,float py,float w){
    bool active=field==i&&!inlineName;
    xr_string value=active?entry:format(p,i);
    if(value.empty()&&!active)value=i==9?name:i==10?"Untagged":"Default";
    if(active)value+=replaceText?"  *":"|";
    dl->PushClipRect({px,py},{px+w,py+29},true);
    if(btn(px,py,w,value.c_str(),active)&&!exitAsk){field=i;entry=format(p,i);replaceText=true;typing=false;}
    dl->PopClipRect();
   };
   for(int i=0;i<3;i++){
    text(a+14,81+i*34,i==0?"Name":i==1?"Tag":"Layer",muted,15);
    edit(9+i,a+69,74+i*34,221);
   }
   text(a+14,188,"Transform",white,16);
   for(int i=0;i<3;i++){
    text(a+113+i*72,214,i==0?"X":i==1?"Y":"Z",i==0?0xff5151ff:i==1?0xff69ec78:0xffffaa57,13);
    text(a+14,239+i*34,i==0?"Position":i==1?"Rotation":p.trigger?"Size":"Scale",muted,14);
    for(int j=0;j<3;j++)edit(3*i+j,a+79+j*72,232+i*34,69);
   }
   if(p.id<0&&btn(a+14,349,131,"Trigger Box",p.trigger)&&click){mark();p.trigger=!p.trigger;}
   if(p.trigger)text(a+14,380,insideTrigger(p,eye)?"Preview   /   Camera inside":"Preview   /   Camera outside",amber,13);
   if(p.id>=0&&btn(a+14,349,131,p.solid?"Collision on":"Collision off",p.solid!=0)&&!exitAsk){mark();p.solid=!p.solid;}
   if(btn(a+150,349,140,"Reset R / S")&&!exitAsk){mark();Item old=p;auto pt=anchor(p);p.a=p.rx=p.rz=0;p.sx=p.sy=p.sz=1;pin(p,pt);inheritTransform(sel,old);}
  }
  if(overTools()&&left&&!exitAsk&&!right&&drag<0&&my>=15&&my<51){
   left=false;
   float u0=mx-toolLeft()-3*toolWidth();
   if(u0>=6&&u0<76)pivot=!pivot;
   if(u0>=80&&u0<150&&tool!=2)localAxes=!localAxes;
   for(int i=0;i<3;i++){
    float u=mx-toolLeft()-i*toolWidth();
    if(u>=1&&u<toolWidth()-1)tool=i;
   }
  }
  bool world=!menu&&!treeDrag&&mx>270&&my<dock()&&!panel&&!right&&!exitAsk&&!overTools();
  if(placingSpawn&&world&&left){
   float d=hit();
   if(d<349.f){Fvector point;point.mad(eye,ray,d);setSpawn(point);}
   else msg="Click the ground on the map";
   world=false;left=false;
  }
  if(!placingSpawn&&gizmo(dl,world))world=false;
  if(world&&wheel&&!placing&&(!ctrl||sel<0)&&!shift){
   float t=radius*(1.f-powf(.84f,float(wheel)));
   x+=ray.x*t;y+=ray.y*t;z+=ray.z*t;
   radius-=t;clamp(radius,.45f,160.f);
  }else if(world&&wheel&&extra.empty()&&(placing||sel>=0)){
   if(!placing)mark();Item& t=placing?ghost:items[sel];
   Item old=t;
   if(ctrl){if(placing)dy+=wheel*(shift?.01f:.1f);else t.y+=wheel*(shift?.01f:.1f);}
   else {auto pt=anchor(t);t.a+=wheel*(shift?.017453293f:.26179939f);if(!placing)pin(t,pt);}
   if(!placing)inheritTransform(sel,old);
  }
  bool visible=false;
  if(world&&(placing||left)){
   float dist=hit();int index=-1;
   for(int i=0;i<(int)items.size();++i)if(i!=moveId&&!(items[i].trigger&&(placing||insideTrigger(items[i],eye)))){
    float t=boxHit(items[i]);if(t<dist){dist=t;index=i;}
   }
   if(placing&&dist<349){
    visible=true;ghost.x=x+ray.x*dist;ghost.z=z+ray.z*dist;ghost.y=y+ray.y*dist+dy;
    if(index>=0)ghost.y=items[index].y+2*half(items[index])+dy;
    if(grid){ghost.x=roundf(ghost.x*4)/4;ghost.z=roundf(ghost.z*4)/4;}
    if(left){
     mark();
     if(moveId>=0){Item old=items[moveId];items[moveId]=ghost;sel=moveId;inheritTransform(sel,old);}
     else{ghost.uid=nextUid++;items.push_back(ghost);sel=int(items.size())-1;}
     if(!shift||moveId>=0){cancel();reveal=true;}else sel=-1;
     visible=false;
    }
   }else if(left&&!placing){
    int nearest=-1;
    for(int i=0;i<int(npcs.size());++i)if(!excluded(i)){
     float t=npcHit(i);if(t<dist){nearest=i;dist=t;}
    }
    if(nearest>=0)selectNpc(nearest,false);
    else{pick(index,ctrl);reveal=true;}
   }
  }
  for(int i=0;i<(int)items.size();++i)if(i!=moveId||!visible)draw(items[i],affected(i)?1.f:0.f);
  drawNpcs(dl);drawSpawn(dl);
  if(visible)draw(ghost,2);
  float tw=toolWidth(),bar=toolLeft();
  rect(bar-5,10,3*tw+160,46,IM_COL32(17,21,23,252));
  float edge=bar+3*tw;
  btn(edge+6,18,70,pivot?"Pivot":"Center",pivot);
  btn(edge+80,18,70,tool==2||localAxes?"Local":"Global",localAxes&&tool!=2);
  for(int i=0;i<3;++i){
   float px=bar+i*tw+1,cx=px+(tw<60?tw*.5f-1:18),cy=33;
   bool hot=overTools()&&mx>=px&&mx<px+tw-2&&my>=15&&my<51&&!right&&!exitAsk&&drag<0;
   bool on=tool==i;
   ImU32 ink=on?IM_COL32(28,28,24,255):hot?amber:white;
   rect(px,15,tw-2,36,on?amber:hot?IM_COL32(62,72,76,255):IM_COL32(36,42,45,255));
   if(i==0){
    dl->AddLine({cx-8,cy},{cx+8,cy},ink,2);
    dl->AddLine({cx,cy-8},{cx,cy+8},ink,2);
    for(float d:{-1.f,1.f}){
     dl->AddTriangleFilled({cx+d*11,cy},{cx+d*6,cy-4},{cx+d*6,cy+4},ink);
     dl->AddTriangleFilled({cx,cy+d*11},{cx-4,cy+d*6},{cx+4,cy+d*6},ink);
    }
   }else if(i==1){
    dl->PathArcTo({cx,cy},8.f,-1.45f,3.72f,24);
    dl->PathStroke(ink,0,2.f);
    dl->AddTriangleFilled({cx+5,cy-8},{cx-1,cy-12},{cx-1,cy-4},ink);
   }else{
    dl->AddLine({cx-6,cy+6},{cx+6,cy-6},ink,2);
    dl->AddRectFilled({cx-10,cy+3},{cx-3,cy+10},ink);
    dl->AddRectFilled({cx+2,cy-11},{cx+11,cy-2},ink);
   }
  }
  if(exitAsk){
   float a=W*.5f-160,c=H*.5f-47;rect(a,c,366,95,IM_COL32(15,20,22,255));
   text(a+15,c+13,dirty?"Unsaved changes":"Close editor?",amber);
   if(btn(a+12,c+50,98,"Cancel"))exitAsk=false;
   if(btn(a+116,c+50,120,"Save")){save();if(!dirty)quit=true;}
   if(btn(a+242,c+50,109,"Exit"))quit=true;
  }
  if(treeDrag&&sel>=0){
   rect(mx+13,my+12,184,28,IM_COL32(16,20,24,244));
   text(mx+21,my+18,display(items[sel]).substr(0,20).c_str(),amber,14);
  }
  if(menu){
   const char* actions[]={"Create Empty","Create Empty Child","Rename","Duplicate","Delete","Unparent","Expand All","Collapse All","Undo","Redo","Save"};
   int action=-1;
   rect(menuX,menuY,196,296,IM_COL32(14,17,20,255));
   for(int i=0;i<11;i++){
    float b=menuY+5+26*i;
    bool active=!(i>=1&&i<=5&&sel<0)&&!(i==2&&!extra.empty());
    bool hot=mx>=menuX&&mx<menuX+196&&my>=b&&my<b+26;
    if(hot&&active){rect(menuX+4,b,188,26,IM_COL32(85,63,42,255));if(menuClick)action=i;}
    text(menuX+13,b+5,actions[i],active?white:0xff626262,15);
   }
   if(menuClick){
    menu=false;
    if(action==0||action==1)createEmpty(action==1);
    if(action==2)beginRename();
    if(action==3)clipboardKey(DIK_D);
    if(action==4)eraseSelection();
    if(action==5)reparent(-1,0);
    if(action==6)folded.clear();
    if(action==7){for(auto& p:items)folded.insert(p.uid);folded.erase(0);}
    if(action==8||action==9)undo(action==9);
    if(action==10)save();
   }
  }
  if(!right){dl->AddTriangleFilled({mx,my},{mx+4,my+20},{mx+15,my+14},amber);dl->AddTriangle({mx,my},{mx+4,my+20},{mx+15,my+14},0xff141414);}
  wheel=0;left=false;
 }
};
void runRing(){

 static YardEditor walk;
 static u32 frame=0;
 if(walk.scenarioTest())walk.testScenarios();
 if(walk.pending)walk.applyScene();
 walk.tick();
 if(walk.webFrame())return;
 if(walk.page!=YardEditor::Editing){
  // RCache normally binds the back buffer on the first scene draw.
  // Dialog-only frames go straight to ImGui, which uses the current target.
  HW.pContext->OMSetRenderTargets(1,&HW.pBaseRT,HW.pBaseZB);
  float clear[4]={.14f,.17f,.19f,1.f};HW.pContext->ClearRenderTargetView(HW.pBaseRT,clear);
  if(ImGui::GetCurrentContext()&&ImGui::GetFrameCount()>1)walk.scenarioDialog();
  return;
 }
 if(!walk.level){
  if(walk.locations.empty()||!walk.loadLevel(0)){walk.page=YardEditor::Projects;return;}
  walk.home();
 }
 walk.thumbs();
 if((frame==6||frame==42)&&strstr(Core.Params,"-yard_test"))RImplementation.Screenshot();
 float bg[4]={.57f,.68f,.78f,1.f};
 HW.pContext->ClearRenderTargetView(HW.pBaseRT,bg);
 HW.pContext->ClearDepthStencilView(HW.pBaseZB,D3D11_CLEAR_DEPTH,1.f,0);
 walk.level->draw(walk.eye,walk.sn,walk.cs,walk.sp,walk.cp,float(Device.dwHeight)/Device.dwWidth);
 RCache.set_CullMode(CULL_CCW);
 if(ImGui::GetCurrentContext()&&ImGui::GetFrameCount()>1)walk.frame();
 ++frame;
 if(frame==20)Msg("[ring] interactive");
 if(frame==55&&strstr(Core.Params,"-ring_test")&&!strstr(Core.Params,"-npc_test")){RImplementation.Screenshot();}
 if(frame==95&&strstr(Core.Params,"-ring_test")&&!walk.scenarioTest())Console->Execute("quit");
}
