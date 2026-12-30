requestMenu=false;
int count=_max(1,int((dockY-144)/29));
bool inside=mx>=13&&mx<258&&my>=115&&my<dockY-28;
if(inside&&!exitAsk)npcTop-=wheel*3;
clamp(npcTop,0,_max(0,int(npcs.size())-count));
if(npcs.empty())text(21,125,"No starting NPCs",muted,14);
for(int i=npcTop;i<int(npcs.size())&&i<npcTop+count;i++){
 float b=115+29*(i-npcTop);
 bool hot=inside&&my>=b&&my<b+29;
 bool off=excluded(i);
 const auto& npc=npcs[i];
 if(hot||i==npcPick)rect(13,b,244,28,i==npcPick?IM_COL32(98,68,39,255):IM_COL32(48,54,60,255));
 auto ink=off?muted:*npc.source->name?amber:white;
 if(off)dl->AddLine({20,b+14},{30,b+14},muted,2);
 else dl->AddCircleFilled({25,b+14},4,ink);
 dl->PushClipRect({35,b},{199,b+28},true);
 text(36,b+6,npc.pose.label.c_str(),ink,15);
 dl->PopClipRect();
 text(200,b+7,off?"Removed":npc.source->random?"Random":*npc.source->name?"Named":"Fixed",muted,12);
 if(click&&hot)selectNpc(i,true);
}
if(int(npcs.size())>count)rect(259,115+(count*29-20)*npcTop/float(npcs.size()-count),2,20,amber);
if(npcPick>=0){
 const auto& npc=npcs[npcPick];
 const auto& src=*npc.source;
 float a=W-314;
 bool off=excluded(npcPick);
 rect(a,10,304,217,IM_COL32(17,21,23,248));
 dl->PushClipRect({a+10,12},{W-19,222},true);
 text(a+14,22,npc.pose.label.c_str(),amber,19);
 sprintf(buf,"%s  /  %s",src.faction,src.random?"Random spawn slot":"Standard NPC");
 text(a+14,52,buf,white,15);
 text(a+14,76,src.section,muted,13);
 sprintf(buf,"X %.1f    Y %.1f    Z %.1f",src.x,src.y,src.z);
 text(a+14,101,buf,muted,14);
 text(a+14,127,off?"Removed from this scenario":"Present in this scenario",off?amber:white,15);
 if(btn(a+14,155,82,"Focus  F")&&click)focusNpc();
 if(btn(a+102,155,188,off?"Restore NPC":"Remove  /  Del",!off)&&click)toggleNpc();
 text(a+14,194,"Ctrl+S   Save scenario",muted,13);
 dl->PopClipRect();
}
