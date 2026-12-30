// The browser owns presentation. Commands carry IDs and world coordinates,
// never filenames, Lua expressions or console commands.
bool webActive=false,webOff=false,webLabels=true,webDock=true,webWorld=false,webClick=false;
xr_string webBuffer;
xr_set<int> webHidden;
bool webModal=false;
bool visible(int id)const{return !webActive||!webHidden.count(id);}
int webDistance=0,webShot=0;
float sentX=-1,sentY=-1;
ID3D11ShaderResourceView* webTexture=nullptr;
ID3D11Texture2D* webSource=nullptr;
bool webTest()const{return strstr(Core.Params,"-editor_web_test")!=nullptr;}
void webStop(){
 _RELEASE(webTexture);webSource=nullptr;editorui::shutdown();webActive=false;
}
void webMouse(int action,int delta=0){editorui::send(int(mx),int(my),action,delta);}
void webPress(int b){
 webMouse(webui::Move);
 if(b==0){heldLeft=true;webClick=webWorld;webMouse(webui::Down);return;}
 if(b==1||b==2){webDistance=0;held=b;right=true;nav=b==2?Pan:Fly;}
}
void webRelease(int b){
 if(!b){heldLeft=false;webMouse(webui::Up);}
 if(b==held){
  if(b==1&&webDistance<5){webMouse(webui::RightDown);webMouse(webui::RightUp);}
  held=-1;nav=Free;right=false;
 }
}
// DirectInput updates the polled state for the whole batch before dispatch.
int webCtrl=0;
void IR_OnDeactivate()override{
 webCtrl=0;
 IInputReceiver::IR_OnDeactivate();
}
void webKey(int k,bool up){
 int bit=k==DIK_LCONTROL?1:k==DIK_RCONTROL?2:0;
 if(up)webCtrl&=~bit;else webCtrl|=bit;
 if(right&&!up)return;
 UINT scan=(k&127)|((k&128)?0xe000:0);
 UINT vk=k==DIK_DELETE?VK_DELETE:MapVirtualKeyW(scan,MAPVK_VSC_TO_VK_EX);
 if(!vk)return;
 int mods=(down(DIK_LSHIFT)||down(DIK_RSHIFT)?2:0)|(webCtrl?4:0)|(down(DIK_LMENU)||down(DIK_RMENU)?8:0);
 int native=1|((k&127)<<16)|((k&128)?1<<24:0)|(up?0xc0000000:0);
 editorui::send(vk,native,up?webui::KeyUp:webui::KeyDown,mods);
 if(!up&&!(mods&12)){
  BYTE state[256]={};GetKeyboardState(state);state[VK_SHIFT]=(mods&2)?128:0;
  wchar_t out[8]={};int n=ToUnicode(vk,scan,state,out,8,0);
  for(int i=0;i<n;i++)if(out[i]>=32||out[i]==13)editorui::send(out[i],native,webui::Character,mods);
 }
}
int webMesh(int kind,int index){
 static const char* meshes[]={
 "actors\\stalker_neutral\\stalker_neutral_2.ogf","actors\\stalker_neutral\\stalker_neutral_3_face_1.ogf",
 "actors\\stalker_neutral\\stalker_neutral_2_gp5.ogf","actors\\stalker_bandit\\stalker_bandit_3_face_1.ogf",
 "actors\\stalker_soldier\\stalker_soldier_3.ogf","monsters\\dog\\dog.ogf","monsters\\snork\\snork.ogf",
 "monsters\\krovosos\\krovosos.ogf","monsters\\mutant_boar\\mutant_boar.ogf","monsters\\flesh\\flesh.ogf"};
 if(index<0||index>4||kind<2||kind>3)return -1;
 const char* mesh=meshes[(kind-2)*5+index];
 auto it=std::find(names.begin(),names.end(),xr_string(mesh));
 if(it==names.end()||!model(int(it-names.begin()))->vb){Msg("[editor-web] missing %s",mesh);return -1;}
 return int(it-names.begin());
}
Fvector webRay(float a,float b){
 float u=(2*a-W)/H/1.56f,v=(H-2*b)/H/1.56f;
 Fvector r;r.set(sn*(cp-sp*v)+cs*u,sp+v*cp,cs*(cp-sp*v)-sn*u);r.normalize();return r;
}
xr_string webHit(float a,float b,bool terrainOnly){
 Fvector old=ray;ray=webRay(a,b);
 float d=hit();int id=0;
 if(!terrainOnly){
  for(int i=0;i<int(items.size());i++){
   auto& q=items[i];if(!visible(q.uid)||(q.id<0&&!q.trigger)||insideTrigger(q,eye))continue;
   float t=boxHit(q);if(t<d){d=t;id=q.uid;}
  }
  for(int i=0;i<int(npcs.size());i++)if(!excluded(i)&&visible(-1-i)){
   float t=npcHit(i);if(t<d){d=t;id=-1-i;}
  }
 }
 Fvector p;p.mad(eye,ray,d);ray=old;
 char r[160];sprintf(r,"%d\t%.4f\t%.4f\t%.4f\t%d",id,p.x,p.y,p.z,int(d>0&&d<349.99f));
 return r;
}
xr_string webState(){
 xr_string result;
 auto line=[&](const char* format,auto... args){
  char buf[2048];int n=snprintf(buf,sizeof(buf),format,args...);
  if(n>0&&n<int(sizeof(buf)))result+=buf;
 };
 line("S\t%d\t%d\t%d\t%d\t%d\t%d\t%d\t%d\t%d\t%d\t%d\t%d\t%s\t%d\t%d\n",int(page),current,location,int(dirty),int(!past.empty()),int(!future.empty()),scroll,int(shown.size()),rows(),tool,int(webTest()?(strstr(Core.Params,"-play_probe")?2:1):0),int(previewProcess!=nullptr),spawnMap.c_str(),int(grid),int(localAxes));
 for(auto& q:scenarios)line("P\t%s\n",q.name.c_str());
 for(auto& q:locations)line("L\t%s\t%s\n",q.id.c_str(),q.name.c_str());
 if(page==Editing&&current>=0){
  if(!spawnMap.empty())line("A\t%.4f\t%.4f\t%.4f\n",spawnPos.x,spawnPos.y,spawnPos.z);
  for(auto& q:items){
   line("I\t%d\t%d\t%s\t%.5f\t%.5f\t%.5f\t%.5f\t%.5f\t%.5f\t%.5f\t%.5f\t%.5f\t%d\t%d\t%d\t%d\t%d\t%s\t%d\t%d\t%s\t%s\n",
    q.uid,q.kind,display(q).c_str(),q.x,q.y,q.z,q.rx,q.a,q.rz,q.sx,q.sy,q.sz,q.profile,q.behavior,q.condition,q.effect,q.once,q.payload.c_str(),q.solid,q.parent,q.tag.c_str(),q.layer.c_str());
  }
  for(int i=0;i<int(npcs.size());i++){
   auto& q=npcs[i];line("N\t%d\t%s\t%.3f\t%.3f\t%.3f\t%d\t%s\t%d\n",-i-1,q.pose.label.c_str(),q.pose.x,q.pose.y,q.pose.z,int(excluded(i)),q.source->faction,int(q.source->random));
  }
  for(int j=0;j<rows()&&scroll+j<int(shown.size());j++){
   int id=shown[scroll+j];line("C\t%d\t%s\n",id,names[id].c_str());
  }
 }
 if(!notice.empty())line("M\t%s\n",notice.c_str());
 if(!msg.empty())line("M\t%s\n",msg.c_str());
 return result;
}
void webCommand(webui::Channel* c){
 c->error=0;c->reply[0]=0;c->request[webui::maxRequest-1]=0;
 char* v[32]={};int n=1;v[0]=c->request;
 for(char* s=v[0];*s;s++){
  if(*s=='\t'&&n<32){*s=0;v[n++]=s+1;}
  else if((unsigned char)*s<32)*s=' ';
 }
 auto is=[&](const char* op){return !strcmp(v[0],op);};
 auto num=[&](int i){return i<n?atoi(v[i]):0;};
 auto real=[&](int i){return i<n?float(atof(v[i])):0.f;};
 auto reply=[&](const xr_string& s){
  if(s.size()>=sizeof(c->reply)){c->error=1;strcpy_s(c->reply,"Response too large");}
  else strcpy_s(c->reply,s.c_str());
 };
 auto fail=[&](const char* why){c->error=1;reply(why);};
 int a=num(1),b=num(2);
 if(is("state"))webBuffer=webState();
 if(is("state")||is("more")){
  const size_t cap=sizeof(c->reply)-4;
  if(webBuffer.size()>cap){
   auto cut=webBuffer.rfind('\n',cap);
   if(cut==xr_string::npos)return fail("Invalid scene row");
   reply(xr_string("+\n")+webBuffer.substr(0,cut+1).c_str());webBuffer.erase(0,cut+1);
  }else{reply(webBuffer);webBuffer.clear();}
  return;
 }
 if(is("dialog")){webModal=a!=0;return;}
 if(is("visibility")){
  if(b)webHidden.erase(a);else webHidden.insert(a);
  if(!b)clearPick();return;
 }
 if(is("world")){webWorld=a!=0;return;}
 if(is("qa")&&webTest()&&n>1){
  Msg("[editor-web] %s",v[1]);
  if(a==3){mx=W*.45f;my=H*.62f;webMouse(webui::Move);webPress(1);webRelease(1);}
  if(a==4){mx=real(2);my=real(3);webPress(0);webRelease(0);}
  if(a==5){webKey(DIK_A,false);webKey(DIK_A,true);}
  if(a>=7&&a<=9){
   int key=a==7?DIK_DELETE:a==8?DIK_Z:DIK_Y;
   if(a!=7)IR_OnKeyboardPress(DIK_LCONTROL);
   IR_OnKeyboardPress(key);IR_OnKeyboardRelease(key);
   if(a!=7)IR_OnKeyboardRelease(DIK_LCONTROL);
  }
  if(a==6)for(int k=2;k<4;k++)for(int j=0;j<5;j++)if(webMesh(k,j)<0)fail("missing template");
  if(a==1)webShot=8;else if(a==2)quit=true;return;
 }
 if(is("quit")){quit=true;return;}
 if(is("new")&&n==2&&strlen(v[1])<=120){notice.clear();entry=v[1];createScenario();}
 else if(is("open")&&a>=0&&a<int(scenarios.size())&&b>=0&&b<int(locations.size())){
  notice.clear();requestScene(a,b);
 }
 else if(is("switch")&&page==ConfirmSwitch){
  if(a==0){page=Editing;return;}
  if(a==1){save();if(dirty)return fail("Save failed");}
  if(wanted<0)createScenario(true);else pending=true;
 }
 else if(is("projects")){page=Projects;notice.clear();msg.clear();}
 else if(is("back")&&current>=0){page=Editing;notice.clear();}
 else if(page!=Editing||current<0||!level)return fail("Open a scene first");
 else{
  int i=indexOf(a);int npc=a<0&&a>=-int(npcs.size())?-1-a:-1;
  msg.clear();notice.clear();
  if(is("hit")){reply(webHit(real(1),real(2),num(3)!=0));return;}
  if(is("move")&&i>=0&&n==5){
   pick(i);mark();Item& p=items[i];Item old=p;
   p.x=real(2);p.y=real(3)+(p.trigger?p.sy*.5f:0.f);p.z=real(4);
   inheritTransform(i,old);return;
  }
  if(is("pick")||is("focus")){
   if(!a&&is("focus")&&!spawnMap.empty()&&spawnMap==locations[location].id){
    clearPick();x=spawnPos.x;y=spawnPos.y+1;z=spawnPos.z;pitch=-.25f;radius=5;advance(-radius);return;
   }
   if(npc>=0)selectNpc(npc,is("focus"));
   else {pick(i);if(i>=0&&is("focus"))focusObject();}
   return;
  }
  if(is("catalog")&&n==4){
   sub=clampCategory(a);group=0;search=v[3];filter();
   scroll=b;clamp(scroll,0,_max(0,int(shown.size())-rows()));return;
  }
  if(is("zoom")){
   auto r=webRay(real(2),real(3));float t=radius*(a>0?.16f:-.19f);
   x+=r.x*t;y+=r.y*t;z+=r.z*t;radius-=t;clamp(radius,.45f,160.f);return;
  }
  if(is("labels")){webLabels=a!=0;return;}
  if(is("dock")){webDock=a!=0;return;}
  if(is("home")){home();return;}
  if(is("tool")){if(a>=0&&a<=2)tool=a;else if(a==3)grid=!grid;else if(a==4)localAxes=!localAxes;return;}
  if(is("play")){playScenario();return;}
  if(is("save")){save();if(dirty||blockSave)fail("Save failed");return;}
  if(is("undo")){undo(a!=0);return;}
  if(blockSave)return fail("Invalid layout");
  if(is("remove")){
   if(npc>=0){selectNpc(npc,false);toggleNpc();}
   else if(i>=0){pick(i);eraseSelection();}
   else if(!a&&spawnMap==locations[location].id){
    mark();spawnMap.clear();spawnChanged=true;
   }
   return;
  }
  if(is("spawn")&&n==4){
   Fvector p;p.set(real(1),real(2),real(3));
   if(fabsf(p.x)<10000&&fabsf(p.y)<10000&&fabsf(p.z)<10000)setSpawn(p);else fail("Invalid position");return;
  }
  if(is("prop")&&n==5&&a>=0&&a<int(names.size())&&category(names[a].c_str())<10){
   if(!model(a)->vb)return fail("Unsupported model");
   Item q;q.id=a;q.uid=nextUid++;q.x=real(2);q.y=real(3);q.z=real(4);
   mark();items.push_back(q);pick(int(items.size())-1);reply(std::to_string(q.uid).c_str());return;
  }
  if(is("paste")&&i>=0&&n==5){
   Item q=items[i];q.parent=0;q.uid=nextUid++;q.x=real(2);q.y=real(3);q.z=real(4);
   mark();items.push_back(q);pick(int(items.size())-1);return;
  }
  if(is("item")&&n==22&&b>=0&&b<=3&&((a>0&&i>=0&&items[i].kind==b)||(!a&&b))){
   Item q=a?items[i]:Item();q.kind=b;q.trigger=b==1;
   if(!*v[3]||strlen(v[3])>125||strlen(v[18])>156||strlen(v[20])>125||strlen(v[21])>125)return fail("Invalid text length");
   q.label=v[3];q.payload=v[18];q.solid=num(19)!=0;q.tag=v[20];q.layer=v[21];
   for(int j=0;j<9;j++){
    float f=real(j+4);
    if(!(fabsf(f)<10000.f)||(j>=6&&(f<.01f||f>100)))return fail("Invalid transform");
    val(q,j)=f;
   }
   q.profile=num(13);q.behavior=num(14);q.condition=num(15);q.effect=num(16);q.once=num(17)!=0;
   if(q.profile<0||q.profile>4||q.behavior<0||q.behavior>3||q.condition<0||q.condition>2||q.effect<0||q.effect>2)return fail("Invalid settings");
   if(b>=2){q.id=webMesh(b,q.profile);if(q.id<0)return fail("Model unavailable");}
   mark();
   if(a){Item old=items[i];items[i]=q;inheritTransform(i,old);}
   else{q.uid=nextUid++;i=int(items.size());items.push_back(q);}
   pick(i);reply(std::to_string(q.uid).c_str());return;
  }
  fail("Invalid editor command");return;
 }
 if(pending){applyScene();webHidden.clear();}
}
int clampCategory(int k){return k>=0&&k<=5?k:0;}

// Project only marker IDs. Chromium already has the names from the scene snapshot.
xr_string lastMarkers;
void webMarkers(webui::Live* live){
 if(!live)return;
 xr_string rows;
 auto project=[&](int id,float a,float b,float c,float height){
  Fvector v;v.set(a-x,b+height-y,c-z);
  const float f=v.x*sn+v.z*cs,d=f*cp+v.y*sp;
  if(!visible(id)||d<.1f||d>130.f)return;
  const float u=W*.5f+(v.x*cs-v.z*sn)*.78f*H/d;
  const float t=H*.5f-(v.y*cp-f*sp)*.78f*H/d;
  if(u<200||u>W||t<52||t>dock()+60)return;
  float length=v.magnitude();
  if(length>1.f&&height>0){v.mul(1.f/length);if(level->distance(eye,v,length)<length-.15f)return;}
  char line[80];sprintf(line,"%d %d %d\n",id,int(u),int(t));rows+=line;
 };
 if(webLabels&&page==Editing&&level){
  if(spawnMap==locations[location].id)project(0,spawnPos.x,spawnPos.y,spawnPos.z,0);
  for(int i=0;i<int(items.size());i++){
   auto& p=items[i];if(!p.kind&&i!=sel)continue;
   project(p.uid,p.x,p.y,p.z,p.trigger?p.sy*.5f:2*half(p)+.15f);
  }
  for(int i=0;i<int(npcs.size());i++){
   auto& p=npcs[i].pose;
   if(!excluded(i)&&(i==npcPick||_sqr(p.x-x)+_sqr(p.z-z)<(npcs[i].source->random?64:784)))
    project(-1-i,p.x,p.y,p.z,2.14f);
  }
 }
 if((rows==lastMarkers&&live->revision)||rows.size()>=sizeof(live->page)||InterlockedCompareExchange(&live->writing,1,0))return;
 strcpy_s(live->page,rows.c_str());lastMarkers=rows;
 InterlockedIncrement(&live->revision);InterlockedExchange(&live->writing,0);
}
bool webFrame(){
 if(webOff||scenarioTest()||strstr(Core.Params,"-yard_test")||strstr(Core.Params,"-native_editor"))return false;
 bool painted=editorui::render();
 auto c=editorui::connection();
 if(!c){
  if(editorui::attempted){webStop();webOff=true;Msg("! Editor: Chromium unavailable, using native UI");}
  return false;
 }
 if(c->rpc==1){webCommand(c);InterlockedExchange(&c->rpc,2);}
 HW.pContext->OMSetRenderTargets(1,&HW.pBaseRT,HW.pBaseZB);
 if(!painted||!c->shellReady||!ImGui::GetCurrentContext()||ImGui::GetFrameCount()<2){
  float color[4]={.09f,.1f,.12f,1};HW.pContext->ClearRenderTargetView(HW.pBaseRT,color);
  if(GetTickCount64()-editorui::started>18000){webStop();webOff=true;Msg("! Editor: web startup timeout");}
  return true;
 }
 if(webSource!=editorui::gpu||!webTexture){
  _RELEASE(webTexture);webSource=editorui::gpu;
  if(FAILED(HW.pDevice->CreateShaderResourceView(webSource,nullptr,&webTexture))){webStop();webOff=true;return false;}
 }
 webActive=true;
 if(mx!=sentX||my!=sentY){webMouse(webui::Move);sentX=mx;sentY=my;}
 auto dl=ImGui::GetForegroundDrawList();
 bool editing=page==Editing&&level&&current>=0;
 if(editing&&webDock)thumbs();
 float bg[4]={.12f,.14f,.16f,1.f};
 HW.pContext->ClearRenderTargetView(HW.pBaseRT,bg);
 HW.pContext->ClearDepthStencilView(HW.pBaseZB,D3D11_CLEAR_DEPTH,1.f,0);
 if(editing){
  level->draw(eye,sn,cs,sp,cp,H/W);
  RCache.set_CullMode(CULL_CCW);
  for(int i=0;i<int(items.size());++i)if(visible(items[i].uid))draw(items[i],affected(i)?1.f:0.f);
  drawTriggers(dl);
  bool show=webLabels;webLabels=false;drawNpcs(dl);webLabels=show;
  left=webClick;bool busy=gizmo(dl,webWorld);left=false;webClick=false;
  if(busy&&drag<0)msg="Transform updated";
 }
 dl->AddImage((ImTextureID)(uintptr_t)webTexture,{0,0},{W,H},{0,0},{1,H/(H+1)});
 if(editing&&webDock&&!webModal&&view){
  float card=(W-96)/rows();
  for(int j=0;j<rows()&&scroll+j<int(shown.size());j++){
   float a=48+(j+.5f)*card-39,b=H-139,u=96.f*(j%4),v=96.f*(j/4);
   dl->AddImage((ImTextureID)(uintptr_t)view,{a,b},{a+78,b+78},{u/W,v/H},{(u+96)/W,(v+96)/H});
  }
 }
 if(!right){
  dl->AddTriangleFilled({mx,my},{mx+4,my+20},{mx+15,my+14},IM_COL32(255,193,98,255));
  dl->AddTriangle({mx,my},{mx+4,my+20},{mx+15,my+14},0xff141414);
 }
 webMarkers(c->live());
 return true;
}
