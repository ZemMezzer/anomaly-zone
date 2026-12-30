// One player start per project. A playtest always gets its own new ALife world.
xr_string spawnMap;
Fvector spawnPos{};
bool spawnChanged=false;
bool placingSpawn=false;
HANDLE previewProcess=nullptr;
static bool writePreviewFile(const xr_string& name,const xr_string& data){
 xr_string tmp=name+".tmp";
 FILE* f=fopen(tmp.c_str(),"wb");
 if(!f)return false;
 bool ok=fwrite(data.c_str(),1,data.size(),f)==data.size();
 return !fclose(f)&&ok&&MoveFileExA(tmp.c_str(),name.c_str(),MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH);
}
xr_string startLine(const xr_string& map,const Fvector& point){
 char line[256];
 sprintf(line,"%s %.4f %.4f %.4f\n",map.c_str(),point.x,point.y,point.z);
 return line;
}
void readSpawn(){
 spawnChanged=false;
 spawnMap.clear();
 FILE* f=fopen((scenarios[current].folder+"\\spawn.tsv").c_str(),"rb");
 if(!f)return;
 char map[96];
 if(fscanf(f,"%95s %f %f %f",map,&spawnPos.x,&spawnPos.y,&spawnPos.z)==4&&
    fabsf(spawnPos.x)<10000&&fabsf(spawnPos.y)<10000&&fabsf(spawnPos.z)<10000)
  for(const auto& loc:locations)if(loc.id==map)spawnMap=map;
 fclose(f);
}
bool saveSpawn(){
 if(!spawnChanged)return true;
 xr_string file=scenarios[current].folder+"\\spawn.tsv";
 if(spawnMap.empty()){
  if(!DeleteFileA(file.c_str())&&GetLastError()!=ERROR_FILE_NOT_FOUND)return false;
 }else if(!writePreviewFile(file,startLine(spawnMap,spawnPos)))return false;
 spawnChanged=false;return true;
}
void setSpawn(const Fvector& pos){
 const auto& map=locations[location].id;
 if(webActive){mark();spawnMap=map;spawnPos=pos;spawnChanged=true;return;}
 if(!writePreviewFile(scenarios[current].folder+"\\spawn.tsv",startLine(map,pos))){
  msg="Cannot save player start";return;
 }
 spawnMap=map;spawnPos=pos;placingSpawn=false;msg="Player start saved";
}
void drawSpawn(ImDrawList* dl){
 if(spawnMap.empty()||locations[location].id!=spawnMap)return;
 Fvector v;v.sub(spawnPos,eye);
 float forward=v.x*sn+v.z*cs,depth=forward*cp+v.y*sp;
 if(depth<.05f)return;
 float u=W*.5f+(v.x*cs-v.z*sn)*.78f*H/depth;
 float b=H*.5f-(v.y*cp-forward*sp)*.78f*H/depth;
 const auto green=IM_COL32(94,238,177,255);
 dl->PushClipRect({267,58},{W-8,dock()},true);
 dl->AddCircleFilled({u,b},5,green);
 dl->AddLine({u,b},{u,b-26},green,2);
 dl->AddRectFilled({u-48,b-47},{u+48,b-24},IM_COL32(18,35,32,240),4);
 dl->AddText(ImGui::GetFont(),15,{u-39,b-44},green,"Player start");
 dl->PopClipRect();
}
bool collectLayout(Exclusions& all,xr_string& plan){
 for(const auto& loc:locations){
  xr_string file=scenarios[current].folder+"\\"+loc.id+".tsv";
  FILE* f=fopen(file.c_str(),"rb");
  if(!f){if(errno==ENOENT)continue;return false;}
  char line[4096];
  xr_string logic;int node=0;
  while(fgets(line,sizeof(line),f)){
   line[strcspn(line,"\r\n")]=0;
   if(!strncmp(line,"#logic\t",7)){logic=line+7;continue;}
   if(!strncmp(line,"#node\t",6)){node=atoi(line+6);continue;}
   if(!logic.empty()&&node>0&&(line[0]!='#'||!strncmp(line,"#empty\t",7))){
    const char* data=line[0]=='#'?line+7:line;
    float a,b,c,yaw0,rx,rz,sx,sy,sz;
    if(sscanf(data,"%f%f%f%f %*s%f%f%f%f%f",&a,&b,&c,&yaw0,&rx,&rz,&sx,&sy,&sz)!=9){fclose(f);return false;}
    char row[512];
    sprintf(row,"!%s\t%d\t%.5f\t%.5f\t%.5f\t%.5f\t%.5f\t%.5f\t%.5f\t%.5f\t%.5f\t",loc.id.c_str(),node,a,b,c,yaw0,rx,rz,sx,sy,sz);
    plan+=row;
    // The game UI uses Windows-1251. Scenario files and the browser stay UTF-8.
    wchar_t wide[2048];char encoded[2048];
    if(!MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,logic.c_str(),-1,wide,2048)||
       !WideCharToMultiByte(1251,0,wide,-1,encoded,2048,nullptr,nullptr)){fclose(f);return false;}
    plan+=encoded;plan+="\n";logic.clear();node=0;
   }
   if(strncmp(line,"#exclude_npc\t",13))continue;
   if(!line[13]||strlen(line+13)>240||strchr(line+13,'\t')){fclose(f);return false;}
   all.insert(line+13);
  }
  bool bad=ferror(f)!=0;fclose(f);if(bad)return false;
 }
 return true;
}
bool preparePreview(){
 const xr_string dir=webTest()?"appdata\\webqa\\":"appdata\\editor_preview\\";
 Exclusions all;
 xr_string plan=startLine(spawnMap,spawnPos);
 if(!collectLayout(all,plan))return false;
 for(const auto& key:all)plan+=key+"\n";
 // Keep the installed archive layout. Redirect saves, settings and logs together.
 FILE* f=fopen("fsgame.ltx","rb");if(!f)return false;
 char line[4096];xr_string config;int roots=0;
 while(fgets(line,sizeof(line),f)){
  if(!strncmp(line,"$app_data_root$",15)){
   ++roots;config+="$app_data_root$ = true | false | $fs_root$ | ";config+=dir;config+="\r\n";
  }else config+=line;
 }
 bool bad=ferror(f)!=0;fclose(f);
 if(bad||roots!=1||!writePreviewFile(webTest()?"webqa.ltx":"editor_preview.ltx",config))return false;

 if(!CreateDirectoryA(dir.c_str(),nullptr)&&GetLastError()!=ERROR_ALREADY_EXISTS)return false;
 if(GetFileAttributesA(dir.c_str())&FILE_ATTRIBUTE_REPARSE_POINT)return false;
 CopyFileA("appdata\\user.ltx",(dir+"user.ltx").c_str(),TRUE);
 return writePreviewFile(dir+"preview.tsv",plan)&&writePreviewFile(dir+"axr_options.ltx",
 R"options([character_creation]
new_game_faction = stalker
new_game_character_name = Editor
new_game_loadout = device_pda_1,wpn_pm,medkit,bolt,device_torch
new_game_difficulty = 1
new_game_economy = 1
new_game_money = 5000
new_game_opened_routes = true
[temp]
rspec_default = true
)options");
}
HANDLE previewWait=nullptr;
static VOID CALLBACK restoreEditor(PVOID window,BOOLEAN){
 PostMessageW((HWND)window,WM_SYSCOMMAND,SC_RESTORE,0);
}
void releasePreview(){
 if(previewWait)UnregisterWaitEx(previewWait,INVALID_HANDLE_VALUE);
 if(previewProcess)CloseHandle(previewProcess);
 previewProcess=previewWait=nullptr;
}
void pollPreview(){
 if(!previewProcess||WaitForSingleObject(previewProcess,0)!=WAIT_OBJECT_0)return;
 DWORD result=0;GetExitCodeProcess(previewProcess,&result);
 releasePreview();
 msg=result?"Playtest failed. Check preview logs":"Playtest finished";
 if(!scenarioTest()&&!webTest()){ShowWindow(Device.m_hWnd,SW_RESTORE);SetForegroundWindow(Device.m_hWnd);}
 Msg("[preview] returned to editor, exit=%u",result);
}
void playScenario(){
 if(page!=Editing||current<0||!level||right||exitAsk||drag>=0)return;
 if(previewProcess){msg="Playtest already running";return;}
 if(spawnMap.empty()){msg="Set a player start with Spawn";return;}
 if(blockSave){msg="Invalid layout. Cannot play";return;}
 if(dirty){save();if(dirty)return;}
 if(!FS.exist("$game_scripts$","zone_editor_preview.script")){msg="Update game scripts to play";return;}
 if(!preparePreview()){msg="Cannot prepare playtest";return;}
 bool probe=(scenarioTest()||webTest())&&strstr(Core.Params,"-play_probe");
 wchar_t command[512];
 swprintf_s(command,L"\"bin\\NomadsDX11AVX.exe\" -fsltx %ls -nosplash -nointro -scenario_preview %ls-start server(all/single/alife/new) client(localhost)",
  webTest()?L"webqa.ltx":L"editor_preview.ltx",probe?L"-scenario_probe -silent_error_mode ":L"");
 STARTUPINFOW si={sizeof(si)};PROCESS_INFORMATION proc={};
 if(probe){si.dwFlags=STARTF_USESHOWWINDOW;si.wShowWindow=SW_HIDE;}
 if(!CreateProcessW(L"bin\\NomadsDX11AVX.exe",command,nullptr,nullptr,FALSE,0,nullptr,nullptr,&si,&proc)){
  Msg("[preview] CreateProcess failed: %u",GetLastError());msg="Cannot start Nomads";return;
 }
 CloseHandle(proc.hThread);previewProcess=proc.hProcess;
 Msg("[preview] launched %s pid=%u",spawnMap.c_str(),proc.dwProcessId);
 cancel();msg="Playtest running";
 if(!probe){
  ShowWindow(Device.m_hWnd,SW_MINIMIZE);
  if(!RegisterWaitForSingleObject(&previewWait,previewProcess,restoreEditor,Device.m_hWnd,INFINITE,WT_EXECUTEONLYONCE))
   ShowWindow(Device.m_hWnd,SW_RESTORE);
 }
}
