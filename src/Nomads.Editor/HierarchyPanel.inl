  if((left||requestMenu)&&field>=0)finish();
  if(left||requestMenu)typing=false;
  float dockY=dock();
  bool menuClick=menu&&left;
  if(menuClick)left=false;
  bool click=left&&!exitAsk&&!right&&drag<0&&!menu;
  rect(8,8,256,dockY-16,IM_COL32(22,25,28,251));
  if(current>=0&&btn(13,13,66,"Play F5",true)&&click&&pressRow<0){playScenario();left=click=false;}
  if(current>=0&&btn(82,13,58,"Spawn",placingSpawn)&&click&&pressRow<0){
   bool set=!placingSpawn;cancel();clearPick();placingSpawn=set;
   msg=set?"Click ground to start here. Esc cancels":"";left=click=false;
  }
  if(current>=0&&btn(142,13,109,"Locations")&&click&&pressRow<0){
   cancel();page=Locations;notice.clear();left=click=false;
  }
  rect(13,49,246,29,IM_COL32(40,46,51,255));
  sprintf(buf,"%s%s",locations[location].name.c_str(),dirty?" *":"");
  text(41,55,buf,amber,16);
  if(npcPick<0&&sel>=0)npcTab=false;
  sprintf(buf,"NPCs  %u",u32(npcs.size()));
  if(btn(13,81,119,"Objects",!npcTab)&&click&&pressRow<0){npcTab=false;clearPick();left=click=false;}
  if(btn(136,81,121,buf,npcTab)&&click&&pressRow<0){npcTab=true;cancel();clearPick();left=click=false;}
  if(npcTab){
   #include "NpcPanel.inl"
  }else{
  bool alt=down(DIK_LMENU)||down(DIK_RMENU);
  struct Row{int idx,depth;};xr_vector<Row> tree;
  xr_map<int,xr_vector<int>> children;
  for(int i=0;i<int(items.size());i++)children[items[i].parent].push_back(i);
  if(reveal&&sel>=0){
   int id=items[sel].parent;folded.erase(0);
   while(id){folded.erase(id);int j=indexOf(id);if(j<0)break;id=items[j].parent;}
  }
  auto arrow=[&](float a,float b,int id){
   if(folded.count(id))dl->AddTriangleFilled({a,b+7},{a+7,b+12},{a,b+17},muted);
   else dl->AddTriangleFilled({a,b+9},{a+10,b+9},{a+5,b+16},muted);
  };
  arrow(22,51,0);
  auto append=[&](auto& self,int root,int depth)->void{
   if(folded.count(root)||depth>128)return;
   for(int i:children[root]){tree.push_back(Row{i,depth});self(self,items[i].uid,depth+1);}
  };
  append(append,0,0);
  int count=_max(1,int((dockY-144)/26));
  if(reveal){
   for(int j=0;j<int(tree.size());++j)if(tree[j].idx==sel&&(j<treeTop||j>=treeTop+count))treeTop=j-count/2;
   reveal=false;
  }
  bool inTree=mx>=8&&mx<264&&my>=8&&my<dockY-8;
  if(inTree&&!exitAsk&&!menu)treeTop-=wheel*3;
  if(pressRow>=0&&(fabsf(mx-pressX)>4||fabsf(my-pressY)>4))treeDrag=true;
  if(treeDrag&&inTree&&heldLeft&&Device.dwFrame%5==0)treeTop+=(my>dockY-35)-(my<86);
  clamp(treeTop,0,_max(0,int(tree.size())-count));
  int hotRow=-1;dropMode=0;
  for(int j=treeTop;j<treeTop+count&&j<int(tree.size());j++){
   int i=tree[j].idx;auto& p=items[i];int id=p.uid;
   float a=20+_min(8,tree[j].depth)*14,b=115+(j-treeTop)*26;
   bool hot=inTree&&my>=b&&my<b+26&&!menu;
   bool selected=chosen(i),branch=!children[id].empty();
   if(hot){hotRow=i;dropMode=my<b+6?-1:my>b+20?1:0;}
   if(selected||hot)rect(13,b,244,25,selected?IM_COL32(103,69,36,255):IM_COL32(48,54,60,255));
   if(treeDrag&&hot&&!affected(i)){
    if(dropMode)rect(14,b+(dropMode>0?24:0),240,2,amber);
    else dl->AddRect({13,b},{256,b+25},amber);
   }
   dl->PushClipRect({14,b},{255,b+25},true);
   if(branch)arrow(a,b,id);
   if(p.trigger)dl->AddRect({a+15,b+7},{a+25,b+17},IM_COL32(90,200,237,255));
   else if(p.id<0)dl->AddCircle({a+20,b+12},5,muted);
   else dl->AddRect({a+16,b+8},{a+25,b+17},selected?amber:muted,1.f);
   if(inlineName&&field==9&&i==sel){
    rect(a+30,b+1,222-a,23,replaceText?IM_COL32(52,86,117,255):IM_COL32(18,21,24,255));
    text(a+33,b+5,(entry+"|").c_str(),white,14);
   }else text(a+32,b+5,display(p).c_str(),white,14);
   if(hot&&click){
    cancel();
    if(branch&&mx<a+15)toggleBranch(id,alt);
    else if(shift&&sel>=0){
     int from=j;for(int k=0;k<int(tree.size());k++)if(tree[k].idx==sel)from=k;
     if(!ctrl)clearPick();
     for(int k=_min(from,j);k<=_max(from,j);++k)if(!chosen(tree[k].idx))pick(tree[k].idx,true);
    }else{
     if(ctrl||!chosen(i))pick(i,ctrl);
     if(!ctrl){pressRow=i;pressX=mx;pressY=my;}
    }
   }
   dl->PopClipRect();
  }
  if(click&&inTree&&hotRow<0){
   if(my>=49&&my<78&&mx<40)toggleBranch(0,alt);
   else{cancel();clearPick();}
  }
  if(requestMenu){
   cancel();menu=true;requestMenu=false;
   if(hotRow<0||!chosen(hotRow))pick(hotRow);
   menuX=_min(mx,236.f);menuY=_min(my,H-306);
  }
  if(pressRow>=0&&!heldLeft){
   if(treeDrag){if(inTree)reparent(hotRow,dropMode);}
   else if(pressRow<int(items.size()))pick(pressRow);
   pressRow=-1;treeDrag=false;
  }
  if(int(tree.size())>count)rect(259,115+(count*26-20)*treeTop/float(tree.size()-count),2,20,amber);
  }
  if(!msg.empty())text(20,dockY-29,msg.c_str(),muted,13);


  rect(8,dockY,W-16,H-dockY-8,IM_COL32(20,24,27,253));
  text(22,dockY+14,"Project",white,17);
  int oldGroup=group,oldSub=sub;
  if(btn(104,dockY+8,66,"Props",group==0)&&click)group=0;
  if(btn(174,dockY+8,78,"Entities",group==1)&&click)group=1;
  if(btn(256,dockY+8,80,"All OGF",group==2)&&click)group=2;
  if(group!=oldGroup){sub=0;search.clear();}
  const char* props[]={"All","Decor","Vehicles","Gear","Artifacts","Weapons"};
  const char* entities[]={"All","Anomalies","NPC","Mutants","Bodies"};
  bool wide=W>=1170;
  if(group!=2)for(int i=0;i<(group?5:6);i++){
   int cat=group&&i?9+i:i;
   if(btn((wide?354:18)+86*i,dockY+(wide?8:42),83,group?entities[i]:props[i],sub==cat)&&click)sub=cat;
  }
  if(btn(W-285,dockY+8,224,search.empty()&&!typing?"Search":(search+(typing?"|":"")).c_str(),typing)&&click)typing=true;
  bool reset=btn(W-56,dockY+8,36,"X")&&click;
  if(reset)search.clear();
  int oldScroll=scroll;
  if(btn(14,tileY()+12,27,"<")&&click)scroll-=rows();
  if(btn(W-41,tileY()+12,27,">")&&click)scroll+=rows();
  clamp(scroll,0,_max(0,int(shown.size())-rows()));
  bool changed=reset||oldGroup!=group||oldSub!=sub;
  if(changed)filter();
  changed=changed||scroll!=oldScroll;
  if(changed)hover=-1;
  auto image=[&](float a,float b,float size,float u,float v,float len){
   if(view&&!changed)dl->AddImage((ImTextureID)(uintptr_t)view,{a,b},{a+size,b+size},{u/W,v/H},{(u+len)/W,(v+len)/H});
  };
  if(shown.empty())text(60,tileY()+18,"No results",muted);
  for(int j=0;j<rows()&&scroll+j<int(shown.size());j++){
   int id=shown[scroll+j];auto& name=names[id];auto n=name.substr(name.find_last_of('\\')+1);
   float a=48+j*tileW(),ty=tileY(),size=_min(tileW()-10,H-ty-39);
   bool active=(placing&&ghost.id==id)||(sel>=0&&items[sel].id==id);
   rect(a,ty,tileW()-5,H-ty-18,active?IM_COL32(95,66,38,255):hover==id?IM_COL32(58,67,71,255):IM_COL32(33,39,42,255));
   image(a+(tileW()-5-size)*.5f,ty+2,size,96*(j%4),96*(j/4),96);
   if(cache.count(id)&&!cache[id]->vb)text(a+tileW()*.45f,ty+10,"?",muted);
   dl->PushClipRect({a,H-39},{a+tileW()-6,H-17},true);
   text(a+5,H-36,n.substr(0,n.size()-4).c_str(),hover==id?amber:white,13);
   dl->PopClipRect();
   if(hover==id&&click&&tileIndex()==j)start(id);
  }
  if(int(shown.size())>rows())rect(48+(W-96)*scroll/shown.size(),H-14,(W-96)*rows()/shown.size(),3,amber);
  if(hover>=0&&view){
   float a=278,top=_max(6.f,dockY-399);auto m=model(hover);
   dl->PushClipRect({a,top},{a+336,dockY},true);
   rect(a,top,336,390,IM_COL32(17,21,23,255));
   image(a+8,top+8,320,W-320,0,320);
   auto& name=names[hover];
   text(a+12,top+336,name.substr(name.find_last_of('\\')+1).c_str(),white,16);
   sprintf(buf,"%.2f x %.2f x %.2f m",m->w,m->h,m->d);
   text(a+12,top+362,m->vb?buf:"Unsupported model",amber,15);
   dl->PopClipRect();
  }
  bool panel=(npcPick>=0||sel>=0)&&!placing&&mx>=W-318&&my<410;
  if(sel>=0&&!placing&&!extra.empty()){
   float a=W-314;
   rect(a,10,304,140,IM_COL32(17,21,23,248));
   text(a+14,22,"Inspector",amber,19);
   sprintf(buf,"%u selected",u32(extra.size()+1));text(a+14,54,buf,muted);
   panel=mx>=W-318&&my<150;
  }else
