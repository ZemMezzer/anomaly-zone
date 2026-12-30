// User data lives outside the updater's managed files. Only generated IDs become paths.
struct Scenario { xr_string name,folder; };
struct Location { xr_string name,id; };
EditorLevel* level=nullptr;
int mapRow=0;
bool loadLevel(int index){
 const auto& id=locations[index].id;
 FS.get_path("$level$")->_set((id+"\\").c_str());
 auto candidate=xr_new<EditorLevel>();
 if(!candidate->load(id.c_str())){
  xr_delete(candidate);
  if(level)FS.get_path("$level$")->_set((locations[location].id+"\\").c_str());
  notice="Cannot load "+id;return false;
 }
 xr_delete(level);level=candidate;return true;
}
enum Page { Editing, Projects, NewProject, Locations, ConfirmSwitch };
Page page=Projects;
xr_vector<Scenario> scenarios;
xr_vector<Location> locations;
xr_string scenarioRoot,notice;
int current=-1,location=0,wanted=-1,wantedMap=0,firstRow=0;
bool pending=false;
bool scenarioTest()const{return strstr(Core.Params,"-scenario_test")&&strstr(Core.Params,"-ring_test");}
void initProjects(){
 const char* levels[][2]={
  {"l01_escape","Cordon"},{"labx8","Lab X8"},{"l02_garbage","Garbage"},{"l03_agroprom","Agroprom"},
  {"l03u_agr_underground","Agroprom Underground"},{"l04_darkvalley","Dark Valley"},{"l04u_labx18","Lab X18"},
  {"l05_bar","Rostok Bar"},{"l06_rostok","Wild Territory"},{"l07_military","Army Warehouses"},{"l08_yantar","Yantar"},
  {"l08u_brainlab","Lab X16"},{"l09_deadcity","Dead City"},{"l10_radar","Radar"},{"l10_red_forest","Red Forest"},
  {"l10u_bunker","Brain Scorcher"},{"l10_limansk","Limansk"},{"l11_hospital","Hospital"},{"l11_pripyat","Pripyat"},
  {"l12_stancia","CNPP South"},{"l12_stancia_2","CNPP North"},{"l12u_sarcofag","Sarcophagus"},
  {"l12u_control_monolith","Monolith Control"},{"l13_generators","Generators"},{"l13u_warlab","War Lab"},
  {"k00_marsh","Great Swamps"},{"k01_darkscape","Darkscape"},{"k02_trucks_cemetery","Truck Cemetery"},
  {"y04_pole","Meadow"},{"zaton","Zaton"},{"jupiter","Jupiter"},{"jupiter_underground","Jupiter Underground"},{"pripyat","Outskirts"}
 };
 for(auto& pair:levels){
  xr_string path=xr_string(pair[0])+"\\";
  if(FS.exist("$game_levels$",(path+"level").c_str())&&FS.exist("$game_levels$",(path+"level.geom").c_str())&&
     FS.exist("$game_levels$",(path+"level.cform").c_str()))locations.push_back({pair[1],pair[0]});
 }
 string_path root;
 FS.update_path(root,"$app_data_root$",(scenarioTest()||webTest())?"editor_tests":"scenarios");
 scenarioRoot=root;
 CreateDirectoryA(root,nullptr);
 WIN32_FIND_DATAA fd;
 HANDLE it=FindFirstFileA((scenarioRoot+"\\s_*").c_str(),&fd);
 if(it!=INVALID_HANDLE_VALUE){
  do{
   if(!(fd.dwFileAttributes&FILE_ATTRIBUTE_DIRECTORY)||(fd.dwFileAttributes&FILE_ATTRIBUTE_REPARSE_POINT))continue;
   xr_string folder=scenarioRoot+"\\"+fd.cFileName;
   FILE* f=fopen((folder+"\\scenario.txt").c_str(),"rb");
   if(!f)continue;
   char name[128]={};fgets(name,sizeof(name),f);fclose(f);
   name[strcspn(name,"\r\n")]=0;
   if(*name)scenarios.push_back({name,folder});
  }while(FindNextFileA(it,&fd));
  FindClose(it);
 }
 if(strstr(Core.Params,"-yard_test")){
  page=Editing;FS.update_path(path,"$game_data$","EditorTest.tsv");readLayout();
 }else SetWindowTextA(Device.m_hWnd,"Nomads.Editor");
 if(locations.empty())notice="No locations available. Update Nomads first.";
 Msg("[scenario] projects=%u locations=%u",u32(scenarios.size()),u32(locations.size()));
}
void home(){
 radius=9;flySpeed=10;pitch=-.08f;yaw=0;
 if(level){x=level->start.x;y=level->start.y;z=level->start.z;}
}
void requestScene(int project,int map){
 if(locations.empty()){notice="No locations available. Update Nomads first.";return;}
 if(project==current&&map==location){page=Editing;return;}
 wanted=project;wantedMap=map;
 if(dirty)page=ConfirmSwitch;
 else pending=true;
}
void createScenario(bool discardConfirmed=false){
 if(locations.empty()){notice="No locations available. Update Nomads first.";return;}
 const auto begin=entry.find_first_not_of(" ");
 if(begin==xr_string::npos){notice="Enter a scenario name.";return;}
 xr_string name=entry.substr(begin,entry.find_last_not_of(" ")-begin+1).c_str();
 for(const auto& s:scenarios)if(!stricmp(s.name.c_str(),name.c_str())){notice="This name is already in use.";return;}
 if(dirty&&!discardConfirmed){wanted=-1;page=ConfirmSwitch;return;}
 FILETIME now;GetSystemTimeAsFileTime(&now);
 char id[64];sprintf(id,"\\s_%08x%08x",now.dwHighDateTime,now.dwLowDateTime);
 xr_string folder=scenarioRoot+id;
 if(!CreateDirectoryA(folder.c_str(),nullptr)){notice="Cannot create scenario folder.";return;}
 xr_string file=folder+"\\scenario.txt";
 FILE* f=fopen(file.c_str(),"wb");
 bool ok=f&&fwrite(name.c_str(),1,name.size(),f)==name.size();
 if(f&&fclose(f))ok=false;
 if(!ok){DeleteFileA(file.c_str());RemoveDirectoryA(folder.c_str());notice="Cannot write scenario file.";return;}
 scenarios.push_back({name,folder});
 wanted=int(scenarios.size())-1;wantedMap=0;pending=true;
}
void applyScene(){
 pending=false;
 const auto& project=scenarios[wanted];
 const auto& loc=locations[wantedMap];
 xr_string next=project.folder+"\\"+loc.id+".tsv";
 if(next.size()>=sizeof(path)){notice="Scenario path is too long.";return;}
 if(GetFileAttributesA(next.c_str())!=INVALID_FILE_ATTRIBUTES){
  FILE* f=fopen(next.c_str(),"rb");
  if(!f){notice="Cannot read location.";return;}
  fclose(f);
 }
 if((!level||location!=wantedMap)&&!loadLevel(wantedMap))return;
 current=wanted;location=wantedMap;readSpawn();
 cancel();clearPick();items.clear();past.clear();future.clear();dragBase.clear();clipItems.clear();
 folded.clear();nextUid=1;treeTop=0;pressRow=-1;drag=-1;
 treeDrag=menu=requestMenu=dirty=blockSave=typing=reveal=false;
 msg.clear();notice.clear();entry.clear();home();
 removed.clear();strcpy(path,next.c_str());readLayout();loadNpcs(loc.id.c_str());
 page=Editing;
 xr_string caption=project.name+"  /  "+loc.name+" - Nomads.Editor";
 wchar_t title[512]={};
 MultiByteToWideChar(CP_UTF8,0,caption.c_str(),-1,title,512);SetWindowTextW(Device.m_hWnd,title);
 Msg("[scenario] location=%s items=%u",loc.id.c_str(),u32(items.size()));
}
void modalKey(int k){
 if(pending)return;
 if(k==DIK_ESCAPE){
  notice.clear();
  if(page==NewProject)page=Projects;
  else if(current>=0)page=Editing;
  else quit=true;
 }else if(page==NewProject){
  if(k==DIK_RETURN||k==DIK_NUMPADENTER)createScenario();
  else if(k!=DIK_TAB){field=9;input(k,down(DIK_LCONTROL)||down(DIK_RCONTROL));field=-1;}
 }
}
void scenarioDialog(){
 auto dl=ImGui::GetForegroundDrawList();
 const auto gold=IM_COL32(246,184,99,255),white=IM_COL32(233,237,238,255),muted=IM_COL32(155,171,179,255);
 const float w=_min(W-30,page==Locations?870.f:520.f),h=_min(H-20,page==Locations?650.f:440.f),a=(W-w)/2,b=(H-h)/2;
 auto text=[&](float px,float py,const char* t,ImU32 col,float size=16.f){
  dl->AddText(ImGui::GetFont(),size,{a+px,b+py},col,t);
 };
 auto button=[&](float px,float py,float width,const char* t,bool active=false){
  float l=a+px,y0=b+py;
  bool hot=mx>=l&&mx<l+width&&my>=y0&&my<y0+36;
  dl->AddRectFilled({l,y0},{l+width,y0+36},active?IM_COL32(105,71,37,255):hot?IM_COL32(58,68,76,255):IM_COL32(39,46,51,255),5);
  dl->PushClipRect({l,y0},{l+width-6,y0+36},true);
  text(px+12,py+9,t,active||hot?gold:white);dl->PopClipRect();
  return hot&&left&&!pending;
 };
 dl->AddRectFilled({0,0},{W,H},IM_COL32(11,15,18,210));
 dl->AddRectFilled({a,b},{a+w,b+h},IM_COL32(23,28,32,255),9);
 text(24,20,"NOMADS   /   EDITOR",gold,14);
 text(24,48,page==Projects?"Open scenario":page==NewProject?"Create scenario":page==Locations?"Locations":"Unsaved changes",white,25);
 if(page==Projects||page==Locations){
  bool maps=page==Locations;
  int count=maps?int(locations.size()):int(scenarios.size()),rows=_max(1,int((h-192)/41));
  int columns=maps?3:1;
  int& first=maps?mapRow:firstRow;
  first-=wheel;clamp(first,0,_max(0,(count+columns-1)/columns-rows));
  int begin=first*columns;
  if(!count)text(24,115,"Create your first scenario to start editing.",muted);
  for(int i=begin;i<count&&i<begin+rows*columns;++i){
   xr_string label=maps?locations[i].name:scenarios[i].name;
   if(maps&&locations[i].id==spawnMap)label+="   [Start]";
   const char* name=label.c_str();
   float width=(w-48-(columns-1)*7)/columns;
   if(button(24+((i-begin)%columns)*(width+7),94+41*((i-begin)/columns),width,name,i==(maps?location:current)))
    requestScene(maps?current:i,maps?i:0);
  }
  if(count>rows*columns){
   char label[48];sprintf(label,"%d - %d / %d   Scroll",begin+1,_min(count,begin+rows*columns),count);text(w-180,25,label,muted,13);
  }
  if(button(24,h-60,w-180,maps?"Scenarios":"+  New scenario",true)){
   notice.clear();entry.clear();replaceText=false;page=maps?Projects:NewProject;
  }
  if(button(w-146,h-60,122,current<0?"Exit":"Cancel")){if(current<0)quit=true;else page=Editing;}
 }else if(page==NewProject){
  text(24,107,"Scenario name",muted);
  button(24,134,w-48,(entry+"|").c_str(),true);
  text(24,190,"Each location has its own saved layout.",muted);
  if(button(24,h-60,w-180,"Create",true))createScenario();
  if(button(w-146,h-60,122,"Back")){notice.clear();page=Projects;}
 }else{
  text(24,109,"Save the current location before switching?",muted);
  bool saveFirst=button(24,h-60,140,"Save",true);
  if(saveFirst||button(174,h-60,140,"Discard")){
   if(saveFirst)save();
   if(saveFirst&&dirty)notice=msg;
   else if(wanted<0){page=NewProject;createScenario(true);}
   else pending=true;
  }
  if(button(324,h-60,w-348,"Cancel")){notice.clear();page=Editing;}
 }
 if(!notice.empty())text(24,h-91,notice.c_str(),gold);
 dl->AddTriangleFilled({mx,my},{mx+4,my+20},{mx+15,my+14},gold);
 wheel=0;left=false;
}

int step=0;
bool dialogVisible=false;
void OnRender()override{
 if(webTest()){if(webShot&&!--webShot)RImplementation.Screenshot();return;}
 if(step!=10&&step!=20&&step!=25&&step!=30&&!(step==66&&strstr(Core.Params,"-npc_test")))return;
 if(strstr(Core.Params,"-scenario_capture")){Sleep(1020);RImplementation.Screenshot();}
 if(step!=10)return;
 // Check the actual back buffer for the bright heading, not just UI state.
 ID3D11Resource* back=nullptr;
 HW.pBaseRT->GetResource(&back);
 D3D11_TEXTURE2D_DESC d={};
 static_cast<ID3D11Texture2D*>(back)->GetDesc(&d);
 if(d.SampleDesc.Count==1&&d.Width>=520&&d.Height>=440){
  UINT x0=(d.Width-520)/2+24,y0=(d.Height-440)/2+48;
  D3D11_BOX box={x0,y0,0,x0+220,y0+32,1};
  d.Width=220;d.Height=32;d.Usage=D3D11_USAGE_STAGING;
  d.CPUAccessFlags=D3D11_CPU_ACCESS_READ;d.BindFlags=d.MiscFlags=0;
  ID3D11Texture2D* patch=nullptr;
  if(SUCCEEDED(HW.pDevice->CreateTexture2D(&d,nullptr,&patch))){
   HW.pContext->CopySubresourceRegion(patch,0,0,0,0,back,0,&box);
   D3D11_MAPPED_SUBRESOURCE data={};
   if(SUCCEEDED(HW.pContext->Map(patch,0,D3D11_MAP_READ,0,&data))){
    int bright=0;
    for(UINT row=0;row<d.Height;++row){
     auto px=static_cast<const BYTE*>(data.pData)+row*data.RowPitch;
     for(UINT col=0;col<d.Width;++col,px+=4)if(px[0]>160&&px[1]>160&&px[2]>160)++bright;
    }
    HW.pContext->Unmap(patch,0);
    Msg("[scenario-test] heading pixels=%d",bright);
    dialogVisible=bright>40;
   }
   _RELEASE(patch);
  }
 }
 _RELEASE(back);
}
void testScenarios(){
 static int project=-1;
 if(step==69&&previewProcess){Sleep(25);return;}
 ++step;
 auto fail=[&](){Msg("[scenario-test] FAILED step=%d",step);Console->Execute("quit");};
 if(step==12){
  if(!dialogVisible||page!=Projects||locations.size()<2){fail();return;}
  mx=W*.5f-50;my=H*.5f+_min(H-20,440.f)*.5f-42;left=true;
 }
 if(step==15){
  if(page!=NewProject){fail();return;}
  char id[64];sprintf(id,"Test %u %u",GetCurrentProcessId(),GetTickCount());
  entry=id;modalKey(DIK_RETURN);project=wanted;
 }
 if(step==23){
  if(current<0||current!=project||!items.empty()){fail();return;}
  Fvector down;down.set(0,-1,0);
  float floor=level->distance(level->start,down,100.f);
  Msg("[scenario-test] floor distance=%.3f",floor);
  if(!(floor>0&&floor<100)){fail();return;}
  mark();Fvector pt;pt.set(1,2,3);addEmpty(0,pt,"Marker");
  requestScene(project,1);
  if(page!=ConfirmSwitch){fail();return;}
  modalKey(DIK_ESCAPE);
  if(!dirty||page!=Editing){fail();return;}
  save();if(dirty){fail();return;}
  mx=165;my=24;left=true;
 }
 if(step==26){
  if(page!=Locations){fail();return;}
  mx=W*.5f;my=H*.5f-_min(H-20,650.f)*.5f+111;left=true;
 }
 if(step==32){
  if(location!=1||!items.empty()||!past.empty()){fail();return;}
  mark();Fvector pt;pt.set(4,5,6);addEmpty(0,pt,"Lab");
  save();if(dirty){fail();return;}
  requestScene(project,0);
 }
 if(step==49){
  if(location||items.size()!=1||items[0].label!="Marker"){fail();return;}
  requestScene(project,1);
 }
 if(step==60){
  if(location!=1||items.size()!=1||items[0].label!="Lab"){fail();return;}
  if(strstr(Core.Params,"-npc_test")){
   for(int i=0;i<int(locations.size());++i)if(locations[i].id=="zaton"){requestScene(project,i);return;}
   fail();return;
  }
  if(!strstr(Core.Params,"-level_sweep")){Msg("[scenario-test] PASS");Console->Execute("quit");}
 }
 if(step>60&&strstr(Core.Params,"-npc_test")){
  int beard=-1;
  for(int i=0;i<int(npcs.size());i++)if(!strcmp(npcs[i].source->section,"zat_a2_stalker_barmen"))beard=i;
  if(step==63){
   if(beard<0||excluded(beard)||!model(npcs[beard].pose.id)->vb){fail();return;}
   selectNpc(beard,true);
  }
  if(step==65){
   mx=W*.5f;my=H*.5f;left=true;
   clearPick();
  }
  if(step==69){
   if(beard<0||npcPick!=beard){fail();return;}
   key(DIK_DELETE);if(!excluded(beard)){fail();return;}
   undo(false);if(excluded(beard)){fail();return;}
   undo(true);if(!excluded(beard)){fail();return;}
   if(strstr(Core.Params,"-play_probe")){
    const auto* src=npcs[beard].source;Fvector pos;pos.set(src->x,src->y,src->z);
    setSpawn(pos);readSpawn();key(DIK_F5);
    if(!previewProcess){Msg("[preview] %s",msg.c_str());fail();return;}
   }else save();
   if(dirty){fail();return;}
  }
  if(step==70){
   if(strstr(Core.Params,"-play_probe")&&(msg!="Playtest finished"||current!=project||beard<0||!excluded(beard))){fail();return;}
   entry=scenarios[project].name+" other";createScenario();wantedMap=location;
  }
  if(step==73){
   if(current==project||beard<0||excluded(beard)||!spawnMap.empty()){fail();return;}
   requestScene(project,location);
  }
  if(step==77){
   if(current!=project||beard<0||!excluded(beard)||removed.size()!=1){fail();return;}
   if(strstr(Core.Params,"-play_probe")&&spawnMap!="zaton"){fail();return;}
   selectNpc(beard,false);toggleNpc();save();
   if(dirty||!removed.empty()){fail();return;}
   Msg("[scenario-test] PASS NPC isolation, save, undo, redo, restore");Console->Execute("quit");
  }
  return;
 }
 if(step>=60&&step%3==0&&strstr(Core.Params,"-level_sweep")){
  int next=2+(step-60)/3;
  if(location!=next-1||page!=Editing){fail();return;}
  if(next==int(locations.size())){Msg("[scenario-test] PASS");Console->Execute("quit");return;}
  requestScene(project,next);
 }
}
