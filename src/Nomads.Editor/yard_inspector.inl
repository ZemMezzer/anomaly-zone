#include "../../xrGame/UICursor.h"
#include "../../xrEngine/IInputReceiver.h"
#include "../../xrEngine/xr_input.h"
#include "../../xrEngine/xr_ioconsole.h"
#include "yard_axes.inl"
#include "Project.inl"
struct YardEditor : IInputReceiver, pureAppEnd, pureRender {
 struct Item {int id=-1,uid=0,parent=0;float x=0,y=0,z=0,a=0,rx=0,rz=0,sx=1,sy=1,sz=1;int solid=1;bool trigger=false;int kind=0,profile=0,behavior=0,condition=0,effect=0,once=0;xr_string payload;xr_string label,tag,layer;};
 float half(const Item& p){
  auto m=model(p.id);return YardAxes(p.a,p.rx,p.rz).half(m->w*p.sx,m->h*p.sy,m->d*p.sz);
 }
 bool blockSave=false,heldLeft=false;
 int tool=0,field=-1,drag=-1;
 xr_string entry;
 bool replaceText=false;
 Item before;
 float dx0=0,dy0=0,tx=0,ty=0,rate=0;

 using List=xr_vector<Item>;
 List items;
 using Exclusions=xr_set<xr_string>;
 Exclusions removed;
 struct Snapshot {List objects;Exclusions hidden;xr_string map;Fvector start;};
 xr_vector<Snapshot> past,future;
 xr_vector<xr_string> names;
 xr_vector<int> shown;
 xr_map<int,PropGPU*> cache;
 xr_string search,msg;
 string_path path;
 int sel=-1,moveId=-1,scroll=0,group=0;
 bool capture=false,placing=false,dirty=false,typing=false,left=false,right=false,grid=false,exitAsk=false,quit=false;
 float mx=600,my=380,x=0,y=5,z=-57,yaw=0,pitch=-.22f,dy=0;
 int wheel=0;
 Item ghost;
 float sn,cs,sp,cp,W,H;
 xr_vector<int> keys;
 PropGPU* model(int i){
  if(i<0){static PropGPU empty;return &empty;}
  auto& m=cache[i];if(!m){m=xr_new<PropGPU>();m->load(names[i]);}
  return m;
 }
 int sub=0;
 int category(const char* p){
  if(!strncmp(p,"actors\\",7))return 11;
  if(!strncmp(p,"monsters\\",9))return 12;
  if(strstr(p,"\\anomaly\\"))return 10;
  if(strstr(p,"\\dead_body\\"))return 13;
  if(strstr(p,"\\vehicles\\"))return 2;
  if(strstr(p,"\\artefacts\\"))return 4;
  if(strstr(p,"weapons\\")||strstr(p,"\\wpn_")||strstr(p,"nomads_mraa\\"))return 5;
  if(strstr(p,"\\outfit\\")||strstr(p,"equipments\\")||strstr(p,"\\devices\\")||strstr(p,"\\repair\\"))return 3;
  return 1;
 }
 void filter(){
  shown.clear();scroll=0;readyScroll=-1;
  for(int i=0;i<(int)names.size();++i){
   const char* p=names[i].c_str();
   int cat=category(p);
   if(group!=2&&((cat>=10)!=(group==1)||(sub&&cat!=sub)))continue;
   if(search.empty()||strstr(p,search.c_str()))shown.push_back(i);
  }
  if(group!=2&&!sub){
   auto rank=[&](int i){
    const char* p=names[i].c_str();
    int c=category(p);
    if(c==1&&(strncmp(p,"dynamics\\",9)||strstr(p,"\\prt\\")||strstr(p,"\\part\\")))return 6;
    return c;
   };
   std::stable_sort(shown.begin(),shown.end(),[&](int a,int b){return rank(a)<rank(b);});
  }
 }
 YardEditor(){
  Device.seqAppEnd.Add(this);
  if(scenarioTest()||webTest())Device.seqRender.Add(this,-10); // after ImGui (-5)
  FS_FileSet files;FS.file_list(files,"$game_meshes$",FS_ListFiles,"*.ogf");
  for(auto& f:files){xr_string n=f.name.c_str();if(n.size()<5||n.size()>200)continue;
   for(char& ch:n)if(ch>='A'&&ch<='Z')ch+=32;
   names.push_back(n);}
  filter();Msg("[editor] %u OGF, %u props",u32(names.size()),u32(shown.size()));
  initProjects();
 }
 void readLayout(){
  FILE* in=fopen(path,"rb");if(!in)return;
  char line[2048],n[256];Item p,logic;
  bool trigger=false;xr_string pending;int uid=0,par=0;xr_map<xr_string,int> legacy;
  while(fgets(line,sizeof(line),in)){
   if(!strncmp(line,"#exclude_npc\t",13)){
    line[strcspn(line,"\r\n")]=0;
    if(!line[13]||strlen(line+13)>240||strchr(line+13,'\t'))blockSave=true;
    else removed.insert(line+13);
    continue;
   }
   if(!strncmp(line,"#logic\t",7)){
    char arg[161]={};
    if(sscanf(line+7,"%d%d%d%d%d%d\t%160[^\r\n]",&logic.kind,&logic.profile,&logic.behavior,&logic.condition,&logic.effect,&logic.once,arg)!=7||
       *arg!='@'||logic.kind<1||logic.kind>3||logic.profile<0||logic.profile>4||logic.behavior<0||logic.behavior>3||
       logic.condition<0||logic.condition>2||logic.effect<0||logic.effect>2||logic.once<0||logic.once>1)blockSave=true;
    else logic.payload=arg+1;
    continue;
   }
   if(!strncmp(line,"#group\t",7)){line[strcspn(line,"\r\n")]=0;pending=line+7;if(pending.size()>240)blockSave=true;continue;}
   if(!strncmp(line,"#node\t",6)){char type[32]={},junk=0;
    int parts=sscanf(line+6,"%d%d%31s %c",&uid,&par,type,&junk);
    trigger=parts==3&&!strcmp(type,"box");
    if(parts!=2&&!trigger)blockSave=true;continue;}
   bool empty=!strncmp(line,"#empty\t",7);
   if(empty)memmove(line,line+7,strlen(line+7)+1);
   else if(line[0]=='#')continue;
   p=logic;logic=Item();p.trigger=trigger;
   if(p.trigger&&!p.kind)p.kind=1;
   if((p.kind==1)!=p.trigger||(p.kind>=2&&empty))blockSave=true;trigger=false;if(p.trigger&&!empty)blockSave=true;p.uid=uid?uid:nextUid++;p.parent=par;uid=par=0;
   if(!pending.empty()){
    size_t begin=0;
    while(begin<pending.size()){
     auto end=pending.find('/',begin);xr_string key=pending.substr(0,end).c_str();
     if(!legacy.count(key)){
      Fvector pt;pt.set(0,0,0);
      int idx=addEmpty(p.parent,pt,pending.substr(begin,end-begin).c_str());
      legacy[key]=items[idx].uid;
     }
     p.parent=legacy[key];if(end==xr_string::npos)break;begin=end+1;
    }
    pending.clear();
   }
   int offset=0;
   if(sscanf(line,"%f\t%f\t%f\t%f\t%255[^\t\r\n]%n",&p.x,&p.y,&p.z,&p.a,n,&offset)!=5){blockSave=true;continue;}
   if(line[offset]=='\t'){
    char label[128],tag[128],layer[128];
    if(sscanf(line+offset,"\t%f\t%f\t%f\t%f\t%f\t%d\t%127[^\t]\t%127[^\t]\t%127[^\r\n]",&p.rx,&p.rz,&p.sx,&p.sy,&p.sz,&p.solid,label,tag,layer)!=9||
       p.sx<=0||p.sy<=0||p.sz<=0){blockSave=true;continue;}
    p.label=label+1;p.tag=tag+1;p.layer=layer+1;
   }
   if(empty){p.solid=0;items.push_back(p);continue;}
   auto it=std::find(names.begin(),names.end(),xr_string(n));
   if(it!=names.end()){p.id=int(it-names.begin());items.push_back(p);}
   else blockSave=true;
  }
  if(uid||trigger||logic.kind)blockSave=true;
  fclose(in);validateTree();if(!items.empty())Msg("[hierarchy] restored %u parent=%d",u32(items.size()),items[0].parent);if(!items.empty())Msg("[editor] loaded %u first=%s sx=%.3f rx=%.3f",u32(items.size()),items[0].label.c_str(),items[0].sx,items[0].rx);if(blockSave)msg="Invalid layout. Saving disabled.";
 }
 void OnAppEnd()override{webStop();releasePreview();if(scenarioTest()||webTest())Device.seqRender.Remove(this);releaseAtlas();for(auto& t:cache)xr_delete(t.second);cache.clear();xr_delete(level);}
 void save(){
  if(blockSave){msg="Invalid layout. Saving disabled.";return;}
  xr_string tmp=xr_string(path)+".tmp",bak=xr_string(path)+".bak";
  FILE* out=fopen(tmp.c_str(),"wb");msg="Save failed";
  if(!out)return;
  fprintf(out,"# Nomads Yard 3 | x y z yaw mesh rx rz sx sy sz collision @name @tag @layer | bottom center\n");
  for(const auto& key:removed)fprintf(out,"#exclude_npc\t%s\n",key.c_str());
  for(auto& p:items){
   if(p.kind)fprintf(out,"#logic\t%d\t%d\t%d\t%d\t%d\t%d\t@%s\n",p.kind,p.profile,p.behavior,p.condition,p.effect,p.once,p.payload.c_str());
   fprintf(out,"#node\t%d\t%d%s\n",p.uid,p.parent,p.trigger?"\tbox":"");if(p.id<0)fprintf(out,"#empty\t");fprintf(out,"%.6f\t%.6f\t%.6f\t%.7f\t%s\t%.7f\t%.7f\t%.6f\t%.6f\t%.6f\t%d\t@%s\t@%s\t@%s\n",p.x,p.y,p.z,p.a,p.id<0?"-":names[p.id].c_str(),p.rx,p.rz,p.sx,p.sy,p.sz,p.solid,p.label.c_str(),p.tag.c_str(),p.layer.c_str());}
  bool bad=ferror(out)!=0;if(fclose(out)||bad)return;
  if(GetFileAttributesA(path)!=INVALID_FILE_ATTRIBUTES&&!CopyFileA(path,bak.c_str(),FALSE))return;
  if(!MoveFileExA(tmp.c_str(),path,MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH))return;
  if(!saveSpawn()){msg="Cannot save player start";return;}
  dirty=false;msg="Saved";Msg("[editor] saved %u",u32(items.size()));
 }
 void mark(){if(past.size()>=80)past.erase(past.begin());past.push_back({items,removed,spawnMap,spawnPos});future.clear();dirty=true;msg.clear();}
 void cancel(){placingSpawn=false;placing=false;moveId=-1;dy=0;}
 void undo(bool redo){
  auto& a=redo?future:past;auto& b=redo?past:future;
  cancel();if(a.empty())return;b.push_back({items,removed,spawnMap,spawnPos});
  if(webActive&&(spawnMap!=a.back().map||(!spawnMap.empty()&&!spawnPos.similar(a.back().start)))){
   spawnChanged=true;spawnMap=a.back().map;spawnPos=a.back().start;
  }
  items=a.back().objects;removed=a.back().hidden;a.pop_back();clearPick();dirty=true;msg.clear();
 }
 enum Mode { Free, Fly, Pan, Orbit, Dolly };
 Mode nav=Free;
 int held=-1;
 float radius=18.f,flySpeed=6.f;
 void advance(float t){
  x+=sinf(yaw)*cosf(pitch)*t;y+=sinf(pitch)*t;z+=cosf(yaw)*cosf(pitch)*t;
 }
 bool pivot=false,localAxes=false;
 #include "Hierarchy.inl"
 Fvector anchor(const Item& p){
  Fvector v;v.set(p.x,p.y+half(p),p.z);
  if(pivot){
   auto m=model(p.id);YardAxes r(p.a,p.rx,p.rz);
   v.mad(r.axis[0],p.sx*m->ox);v.mad(r.axis[1],p.sy*m->oy);v.mad(r.axis[2],p.sz*m->oz);
  }
  return v;
 }
 void pin(Item& p,Fvector desired){
  Fvector shift;shift.sub(desired,anchor(p));
  p.x+=shift.x;p.y+=shift.y;p.z+=shift.z;
 }
 YardAxes handles(const Item& p){
  return localAxes||tool==2?YardAxes(p.a,p.rx,p.rz):YardAxes(0,0,0);
 }
 void rotateAxis(Item& p,int i,float angle){
  if(angle==0)return;
  rotateAround(p,handles(p).axis[i],angle);
 }
 void rotateAround(Item& p,Fvector normal,float angle){
  YardAxes r(p.a,p.rx,p.rz);
  float s=sinf(angle),c=cosf(angle);
  for(auto& v:r.axis){
   Fvector perp;perp.crossproduct(normal,v);float k=normal.dotproduct(v)*(1-c);
   v.mul(c);v.mad(normal,k);v.mad(perp,s);
  }
  setAngles(p,r);
 }
 void setAngles(Item& p,const YardAxes& r){
  auto& a=r.axis[0];auto& b=r.axis[1];auto& d=r.axis[2];
  float h=sqrtf(a.x*a.x+a.z*a.z);
  p.rz=atan2f(a.y,h);
  p.rx=h>.000001f?atan2f(-d.y,b.y):0.f;
  p.a=h>.000001f?atan2f(a.z,a.x):atan2f(-d.x,d.z);
 }
 bool planeDrag=false;
 float prevAngle=0,totalAngle=0;
 bool planeAngle(float& out){
  Fvector c=startPoint;c.sub(eye);
  auto frame=handles(before);auto& n=frame.axis[drag];
  float div=n.dotproduct(ray);
  if(fabsf(div)<.006f||fabsf(n.dotproduct(c))<.14f*c.magnitude())return false;
  float t=n.dotproduct(c)/div;if(t<=0)return false;
  Fvector u;u.mul(ray,t);u.sub(c);
  if(u.square_magnitude()<.00000001f)return false;
  out=atan2f(u.dotproduct(frame.axis[(drag+2)%3]),u.dotproduct(frame.axis[(drag+1)%3]));return true;
 }
 void focusObject(){
  if(sel<0)return;
  auto& p=items[sel];auto m=model(p.id);
  radius=_max(.45f,1.1f*sqrtf(m->w*m->w*p.sx*p.sx+m->h*m->h*p.sy*p.sy+m->d*m->d*p.sz*p.sz));
  if(p.trigger)radius=1.2f*sqrtf(p.sx*p.sx+p.sy*p.sy+p.sz*p.sz);
  Fvector mid=groupPoint();
  for(int i:extra){auto& q=items[i];auto g=model(q.id);radius=_max(radius,2.f*anchor(q).distance_to(mid)+g->h*q.sy+g->w*q.sx+g->d*q.sz);}
  x=mid.x;y=mid.y;z=mid.z;advance(-radius);
 }
 void IR_OnMouseMove(int dx,int dz)override{
  if(webActive&&held==1){webDistance+=abs(dx)+abs(dz);if(webDistance<5)return;}
  if(nav==Pan){
   float t=2*radius/(1.56f*_max(H,1.f));
   x-=t*(dx*cosf(yaw)+dz*sinf(yaw)*sinf(pitch));
   y+=t*dz*cosf(pitch);
   z+=t*(dx*sinf(yaw)-dz*cosf(yaw)*sinf(pitch));
  }else if(nav==Dolly){
   float d=radius*expf(.009f*(dz-dx));clamp(d,.12f,400.f);
   advance(radius-d);radius=d;
  }else if(right){
   if(nav==Orbit)advance(radius);
   yaw+=dx*.0025f;pitch-=dz*.0025f;clamp(pitch,-1.565f,1.565f);
   if(nav==Orbit)advance(-radius);
  }else{mx+=dx;my+=dz;clamp(mx,0.f,float(Device.dwWidth-1));clamp(my,0.f,float(Device.dwHeight-1));}
 }
 float toolWidth() const {return W>=1010?44.f:34.f;}
 float toolLeft() const {return _max(344.f,(W+16.f-3*toolWidth()-150)*.5f);}
 bool overTools() const {return mx>=toolLeft()-5&&mx<toolLeft()+3*toolWidth()+155&&my>=10&&my<56;}
 void IR_OnMousePress(int b)override{
  if(webActive){webPress(b);return;}
  if(page!=Editing){if(!b)left=true;return;}
  if(b==1&&mx<270&&my<dock()&&!exitAsk&&drag<0&&!right){requestMenu=true;return;}
  if(menu){if(!b)left=true;return;}
  if(overTools()&&!right&&!exitAsk){if(!b&&drag<0)left=heldLeft=true;return;}
  if(right||b>2||drag>=0)return;
  if(!b)heldLeft=true;
  bool alt=down(DIK_LMENU)||down(DIK_RMENU);
  if(exitAsk||mx<=270||my>=dock()||(!b&&!alt)){if(!b)left=true;return;}
  finish();typing=false;left=false;held=b;right=true;
  nav=b==2?Pan:b==0?Orbit:alt?Dolly:Fly;
 }
 void IR_OnMouseRelease(int b)override{if(webActive){webRelease(b);return;}if(!b)heldLeft=false;if(b==held){right=false;nav=Free;held=-1;}}
 void IR_OnMouseWheel(int d)override{
  int dir=d>0?1:-1;
  if(webActive&&!right){webMouse(webui::Scroll,dir*120);return;}
  if(page!=Editing){wheel+=dir;return;}
  if(drag>=0||(!right&&overTools()))return;
  if(nav==Fly){flySpeed*=dir>0?1.25f:.8f;clamp(flySpeed,.25f,96.f);}
  else if(!right)wheel+=dir;
 }
 void IR_OnKeyboardPress(int k)override{if(webActive)webKey(k,false);else keys.push_back(k);}
 void IR_OnKeyboardRelease(int k)override{if(webActive)webKey(k,true);}
 bool down(int k){return IR_GetKeyState(k)!=0;}
 void start(int id,int idx=-1){
  cancel();typing=false;msg.clear();
  if(!model(id)->vb){msg="Unsupported model";return;}
  ghost=Item();ghost.id=id;moveId=idx;placing=true;clearPick();
 }
 void key(int k){
  bool ctrl=down(DIK_LCONTROL)||down(DIK_RCONTROL);
  if(menu){menu=false;return;}
  if(pressRow>=0){if(k==DIK_ESCAPE){pressRow=-1;treeDrag=false;}return;}
  if(exitAsk){if(k==DIK_ESCAPE)exitAsk=false;return;}
  if(drag>=0){if(k==DIK_ESCAPE){items=dragBase;drag=-1;}return;}
  if(k==DIK_F5){if(field>=0)finish();playScenario();return;}
  if(placingSpawn&&k==DIK_ESCAPE){cancel();msg.clear();return;}
  if(field>=0){if(ctrl&&k==DIK_S){finish();save();}else input(k,ctrl);return;}
  if(ctrl&&k==DIK_S){save();return;}
  if(ctrl&&k==DIK_N&&(down(DIK_LSHIFT)||down(DIK_RSHIFT))){createEmpty(false);return;}
  if(ctrl&&k==DIK_F){typing=true;return;}
  if(right)return;
  if(typing){
   if(k==DIK_ESCAPE||k==DIK_RETURN){typing=false;return;}
   if(k==DIK_BACK&&!search.empty())search.pop_back();
   else if(ctrl&&k==DIK_A)search.clear();
   else if(search.size()<28){
    if(k>=DIK_Q&&k<=DIK_P)search+="qwertyuiop"[k-DIK_Q];
    if(k>=DIK_A&&k<=DIK_L)search+="asdfghjkl"[k-DIK_A];
    if(k>=DIK_Z&&k<=DIK_M)search+="zxcvbnm"[k-DIK_Z];
    if(k>=DIK_1&&k<=DIK_0)search+="1234567890"[k-DIK_1];
    if(k==DIK_MINUS||k==DIK_SPACE)search+='_';
   }

   filter();return;
  }
  if(ctrl&&clipboardKey(k))return;
  if(k==DIK_ESCAPE){if(placing)cancel();else if(sel>=0||npcPick>=0)clearPick();else exitAsk=true;return;}
  if(ctrl&&k==DIK_Z)undo(false);
  if(ctrl&&k==DIK_Y)undo(true);
  if(!ctrl&&(k==DIK_W||k==DIK_E||k==DIK_R))tool=k==DIK_W?0:k==DIK_E?1:2;
  if(npcPick>=0){
   if(k==DIK_DELETE&&!excluded(npcPick))toggleNpc();
   if(k==DIK_F)focusNpc();
  }else if(k==DIK_F)focusObject();if(k==DIK_F2)beginRename();
  if(k==DIK_HOME)home();
  if(k==DIK_TAB)grid=!grid;
  if(sel>=0&&!placing){
   if(k==DIK_DELETE)eraseSelection();
   else if(k==DIK_G&&extra.empty()&&items[sel].id>=0){int i=sel;start(items[i].id,i);ghost=items[i];}
   else if(k==DIK_UP||k==DIK_DOWN||k==DIK_LEFT||k==DIK_RIGHT||k==DIK_PRIOR||k==DIK_NEXT){
    mark();float d=down(DIK_LSHIFT)?.01f:.1f;
    for(int i=0;i<int(items.size());++i)if(affected(i)){items[i].x+=d*((k==DIK_RIGHT)-(k==DIK_LEFT));items[i].z+=d*((k==DIK_UP)-(k==DIK_DOWN));items[i].y+=d*((k==DIK_PRIOR)-(k==DIK_NEXT));}}
  }
 }
 Fvector eye,ray;
 #include "TriggerBox.inl"
 #include "Scenarios.inl"
 #include "DefaultNpcs.inl"
 #include "Play.inl"
 #include "Chromium.inl"
 float boxHit(const Item& p){
  auto m=model(p.id);YardAxes axes(p.a,p.rx,p.rz);
  Fvector diff;diff.set(x-p.x,y-p.y-half(p),z-p.z);
  float a[3],v[3],r[3]={m->w*p.sx*.5f,m->h*p.sy*.5f,m->d*p.sz*.5f};
  if(p.trigger){r[0]=p.sx*.5f;r[1]=p.sy*.5f;r[2]=p.sz*.5f;}
  for(int i=0;i<3;i++){a[i]=diff.dotproduct(axes.axis[i]);v[i]=ray.dotproduct(axes.axis[i]);}
  float lo=.06f,hi=400;
  for(int j=0;j<3;j++){
   if(fabsf(v[j])<.00001f){if(fabsf(a[j])>r[j])return 500;continue;}
   float t=(-r[j]-a[j])/v[j],u=(r[j]-a[j])/v[j];
   lo=_max(lo,_min(t,u));hi=_min(hi,_max(t,u));
  }
  return lo<hi?lo:500;
 }
 float hit(){return level?level->distance(eye,ray,350.f):350.f;}
 float& val(Item& p,int i){
  float* a[]={&p.x,&p.y,&p.z,&p.rx,&p.a,&p.rz,&p.sx,&p.sy,&p.sz};return *a[i];
 }
 xr_string& meta(Item& p,int i){return i==9?p.label:i==10?p.tag:p.layer;}
 xr_string format(Item& p,int i){
  if(i>=9)return meta(p,i);
  Fvector pt=anchor(p);float n=i==0?pt.x:i==1?pt.y:i==2?pt.z:val(p,i);
  char s[48];sprintf(s,"%.3f",n*(i>=3&&i<6?57.2957795f:1.f));return s;
 }
 void finish(){
  int i=field;field=-1;if(i<0||sel<0)return;
  inlineName=false;
  auto& p=items[sel];if(format(p,i)==entry)return;
  if(i>=9){mark();meta(p,i)=entry;return;}
  char* end=nullptr;float v=strtof(entry.c_str(),&end);
  if(entry.empty()||*end||!(fabsf(v)<=10000.f)||(i>=6&&(v<.01f||v>100.f))){msg="Invalid value";return;}
  mark();Item old=p;auto pt=anchor(p);
  if(i==0)pt.x=v;else if(i==1)pt.y=v;else if(i==2)pt.z=v;else val(p,i)=v*(i<6?.01745329252f:1.f);
  pin(p,pt);inheritTransform(sel,old);
 }
 void input(int k,bool ctrl){
  if(k==DIK_ESCAPE){inlineName=false;field=-1;return;}
  if(k==DIK_RETURN||k==DIK_NUMPADENTER||k==DIK_TAB){
   if(inlineName){finish();return;}
   int n=(field+1)%12;finish();if(k==DIK_TAB){field=n;entry=format(items[sel],n);replaceText=true;}return;
  }
  if(ctrl&&k==DIK_A){replaceText=true;return;}
  if(k==DIK_BACK||k==DIK_DELETE){
   if(replaceText||k==DIK_DELETE)entry.clear();
   else if(!entry.empty()){size_t i=entry.size()-1;while(i&&(entry[i]&192)==128)--i;entry.resize(i);}
   replaceText=false;return;
  }
  if(ctrl)return;
  BYTE state[256]={};state[VK_SHIFT]=(down(DIK_LSHIFT)||down(DIK_RSHIFT))?128:0;
  wchar_t ch[4]={};int n=ToUnicode(MapVirtualKeyW(k,MAPVK_VSC_TO_VK),k,state,ch,4,0);
  if(n!=1||ch[0]<32)return;
  if(field<9){if(ch[0]==',')ch[0]='.';if(!wcschr(L"0123456789.-+",ch[0]))return;}
  char utf[8]={};int count=WideCharToMultiByte(CP_UTF8,0,ch,1,utf,7,nullptr,nullptr);
  if(count<=0)return;
  if(replaceText)entry.clear();replaceText=false;
  if(entry.size()+count<=(field>=9?72:12))entry+=utf;
 }
 bool gizmo(ImDrawList* dl,bool world){
  if(sel<0||placing||exitAsk||right)return false;
  Item& p=items[sel];
  bool busy=drag>=0;
  if(busy){
   float delta=(mx-dx0)*tx+(my-dy0)*ty;
   float amount=delta*rate*(down(DIK_LSHIFT)?.2f:1.f);
   if(tool==1&&planeDrag){
    float a;if(planeAngle(a)){float diff=a-prevAngle;totalAngle+=atan2f(sinf(diff),cosf(diff));prevAngle=a;}
    amount=totalAngle*(down(DIK_LSHIFT)?.2f:1.f);
   }
   if(grid||down(DIK_LCONTROL)){
    float step=tool==0?.25f:tool==1?.26179939f:.1f;
    amount=roundf(amount/step)*step;
   }
   if(!extra.empty())applyMulti(amount);else{
   for(int i=0;i<int(items.size());i++)if(i!=sel&&affected(i))items[i]=dragBase[i];
   p=before;
   if(tool==0){
    auto dir=handles(before).axis[drag];p.x+=dir.x*amount;p.y+=dir.y*amount;p.z+=dir.z*amount;
   }else if(tool==1)rotateAxis(p,drag,amount);
   else if(drag==3){
    float s=1+amount;clamp(s,.01f/_min(p.sx,_min(p.sy,p.sz)),100.f/_max(p.sx,_max(p.sy,p.sz)));
    p.sx*=s;p.sy*=s;p.sz*=s;
   }else{
    float& q=val(p,tool*3+drag);q+=amount;if(tool==2)clamp(q,.01f,100.f);
   }
   if(tool!=0)pin(p,anchor(before));inheritTransform(sel,before);
   }
   if(!heldLeft){drag=-1;dragBase.clear();}
  }
  Fvector center=groupPoint();center.sub(eye);
  float f=.78f*H,depth=(center.x*sn+center.z*cs)*cp+center.y*sp;
  if(depth<.1f)return busy;
  auto proj=[&](Fvector v){
   float z0=v.x*sn+v.z*cs;
   float k=f/_max(.01f,z0*cp+v.y*sp);
   return ImVec2(W*.5f+(v.x*cs-v.z*sn)*k,H*.5f-(v.y*cp-z0*sp)*k);
  };
  ImVec2 o=proj(center);float length=depth/f*96;
  auto frame=handles(p);
  ImU32 colors[]={IM_COL32(255,83,76,255),IM_COL32(118,234,110,255),IM_COL32(73,165,255,255)};
  const ImU32 gold=IM_COL32(255,211,82,255);
  float best=9.f,ux=0,uy=0,gain=0;
  int hot=-1;
  auto test=[&](int i,ImVec2 a,ImVec2 b,float factor){
   float dx=b.x-a.x,dy=b.y-a.y,d=sqrtf(dx*dx+dy*dy);if(d<.05f)return;
   dx/=d;dy/=d;float u=(mx-a.x)*dx+(my-a.y)*dy;clamp(u,0.f,d);
   float ex=mx-a.x-u*dx,ey=my-a.y-u*dy,r=sqrtf(ex*ex+ey*ey);
   if(r<best){best=r;hot=i;ux=dx;uy=dy;gain=tool==1?factor/_max(5.f,d):factor/d;}
  };
  dl->PushClipRect({270,0},{W-318,dock()},true);
  for(int pass=0;pass<2;++pass)for(int i=0;i<3;i++){
   ImU32 col=(drag==i||(drag<0&&hot==i&&world))?gold:colors[i];
   if(tool==1){
    auto& ring=frame;
    ImVec2 last;
    for(int j=0;j<=64;j++){
     float t=j*.09817477f;Fvector v=center;
     v.mad(ring.axis[(i+1)%3],length*.82f*cosf(t));v.mad(ring.axis[(i+2)%3],length*.82f*sinf(t));
     ImVec2 pt=proj(v);
     if(j){if(pass)dl->AddLine(last,pt,col,3.f);
      else test(i,last,pt,.09817477f);}
     last=pt;
    }
   }else{
    Fvector v=center;v.mad(frame.axis[i],length);ImVec2 e=proj(v);
    float dx=e.x-o.x,dy=e.y-o.y,d=sqrtf(dx*dx+dy*dy);if(d<4)continue;
    dx/=d;dy/=d;
    if(!pass){test(i,o,e,tool==0?length:1.f);continue;}
    dl->AddLine(o,e,0xcc12171b,6);dl->AddLine(o,e,col,3);
    if(tool==2)dl->AddRectFilled({e.x-6,e.y-6},{e.x+6,e.y+6},col);
    else dl->AddTriangleFilled({e.x+7*dx,e.y+7*dy},{e.x-9*dx-6*dy,e.y-9*dy+6*dx},{e.x-9*dx+6*dy,e.y-9*dy-6*dx},col);
    dl->AddText({e.x+dx*18-4,e.y+dy*18-8},col,i==0?"X":i==1?"Y":"Z");
   }
  }
  if(tool==2){
   if(fabsf(mx-o.x)<10&&fabsf(my-o.y)<10){hot=3;ux=.707f;uy=-.707f;gain=.01f;}
   dl->AddRectFilled({o.x-8,o.y-8},{o.x+8,o.y+8},hot==3||drag==3?gold:0xffeeeeee);
  }
  dl->PopClipRect();
  if(!busy&&world&&left&&hot>=0&&mx<W-318&&my<dock()){
   mark();dragBase=items;startPoint=groupPoint();before=p;drag=hot;dx0=mx;dy0=my;tx=ux;ty=uy;rate=gain;busy=true;totalAngle=0;planeDrag=tool==1&&planeAngle(prevAngle);
  }
  return busy;
 }
