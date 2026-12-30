 xr_set<int> extra,folded;
 List clipItems;
 int treeTop=0,nextUid=1,pressRow=-1,dropRow=-1,dropMode=0;
 bool reveal=false,menu=false,requestMenu=false,treeDrag=false,inlineName=false;
 float menuX=0,menuY=0,pressX=0,pressY=0;
 float dock()const{if(webActive)return H-(webDock?200.f:78.f);return H-_min(206.f,_max(158.f,H*.24f));}
 bool chosen(int i)const{return i==sel||extra.count(i)!=0;}
 int indexOf(int id)const{
  if(id)for(int i=0;i<int(items.size());++i)if(items[i].uid==id)return i;return -1;
 }
 bool affected(int i)const{
  for(int n=0;i>=0&&n<=int(items.size());++n){
   if(chosen(i))return true;
   i=indexOf(items[i].parent);
  }return false;
 }
 bool rootPick(int i)const{return chosen(i)&&!affected(indexOf(items[i].parent));}
 void clearPick(){npcPick=-1;sel=-1;extra.clear();field=-1;inlineName=false;}
 void pick(int i,bool toggle=false){
  npcPick=-1;if(i>=0)npcTab=false;
  if(!toggle)clearPick();
  if(i<0)return;
  if(toggle&&chosen(i)){
   if(sel==i){sel=-1;if(!extra.empty()){sel=*extra.begin();extra.erase(sel);}}
   else extra.erase(i);
  }else{if(sel>=0)extra.insert(sel);sel=i;}
 }
 xr_string display(const Item& p){
  if(!p.label.empty())return p.label;
  if(p.id<0)return "GameObject";
  auto& path=names[p.id];auto first=path.find_last_of('\\')+1;
  return path.substr(first,path.size()-first-4).c_str();
 }
 void beginRename(){
  if(sel<0||!extra.empty())return;
  field=9;typing=false;replaceText=true;inlineName=true;reveal=true;
  entry=display(items[sel]);
 }
 int addEmpty(int par,Fvector pos,const char* name){
  Item q;q.uid=nextUid++;q.parent=par;q.label=name;q.solid=0;
  q.x=pos.x;q.y=pos.y;q.z=pos.z;items.push_back(q);return int(items.size())-1;
 }
 void createEmpty(bool child){
  cancel();typing=false;mark();Fvector pt;pt.set(x+sn*cp*radius,y+sp*radius,z+cs*cp*radius);
  int par=0;
  if(child&&sel>=0){pt=anchor(items[sel]);par=items[sel].uid;}
  pick(addEmpty(par,pt,"GameObject"));beginRename();
 }
 void validateTree(){
  xr_set<int> ids;
  for(auto& p:items){
   if(p.uid<=0||p.uid>=100000000||!ids.insert(p.uid).second)blockSave=true;
   else nextUid=_max(nextUid,p.uid+1);
  }
  for(auto& p:items){
   int id=p.parent;
   for(int depth=0;id;depth++){
    int j=indexOf(id);if(depth>=128||j<0||id==p.uid){blockSave=true;p.parent=0;break;}
    id=items[j].parent;
   }
  }
 }
 void groupItems(bool split){
  if(sel<0||placing||drag>=0)return;
  mark();
  if(split){
   if(extra.empty()&&items[sel].id<0){
    int par=items[sel].parent,id=items[sel].uid;
    items.erase(items.begin()+sel);clearPick();
    for(int i=0;i<int(items.size());++i)if(items[i].parent==id){items[i].parent=par;pick(i,true);}
   }else{
    auto old=items;
    for(int i=0;i<int(items.size());++i)if(chosen(i)){
     int j=indexOf(old[i].parent);items[i].parent=j<0?0:old[j].parent;
    }
   }
  }else{
   int par=items[sel].parent;
   xr_vector<int> roots;
   for(int i=0;i<int(items.size());++i)if(rootPick(i)){roots.push_back(i);if(items[i].parent!=par)par=0;}
   int node=addEmpty(par,groupPoint(),"Group");
   for(int i:roots)items[i].parent=items[node].uid;
   pick(node);
  }
  reveal=true;
 }
 void reparent(int target,int mode){
  if(sel<0||(target>=0&&affected(target)))return;
  int par=target<0?0:mode?items[target].parent:items[target].uid;
  int cut=target<0||!mode?int(items.size()):target+(mode>0);
  List moved,rest;int at=0;
  for(int i=0;i<int(items.size());i++){
   if(rootPick(i)){auto p=items[i];p.parent=par;moved.push_back(p);}
   else{if(i<cut)++at;rest.push_back(items[i]);}
  }
  if(moved.empty())return;
  mark();rest.insert(rest.begin()+at,moved.begin(),moved.end());items.swap(rest);
  clearPick();for(int i=0;i<int(moved.size());++i)pick(at+i,true);
  folded.erase(par);reveal=true;
 }
 void eraseSelection(){
  if(sel<0)return;mark();List rest;
  for(int i=0;i<int(items.size());++i)if(!affected(i))rest.push_back(items[i]);
  items.swap(rest);clearPick();
 }
 Fvector groupPoint(){
  Fvector v=anchor(items[sel]);if(pivot||extra.empty())return v;
  for(int i:extra)v.add(anchor(items[i]));v.mul(1.f/(extra.size()+1));return v;
 }
 Fvector startPoint;
 List dragBase;
 void applyMulti(float amount){
  Fvector dir=handles(before).axis[drag%3];
  float s=sinf(amount),c=cosf(amount);
  for(int i=0;i<int(items.size());++i)if(affected(i)){
   auto& q=items[i];q=dragBase[i];auto pos=anchor(q);pos.sub(startPoint);
   if(tool==0)pos.mad(dir,amount);
   if(tool==1){
    Fvector perp;perp.crossproduct(dir,pos);float k=dir.dotproduct(pos)*(1-c);
    pos.mul(c);pos.mad(dir,k);pos.mad(perp,s);rotateAround(q,dir,amount);
   }
   if(tool==2){
    float factor=_max(.01f,1+amount);
    if(drag==3)pos.mul(factor);else pos.mad(dir,pos.dotproduct(dir)*(factor-1));
    for(int j=0;j<3;j++)if(drag==3||drag==j){float& v=val(q,6+j);v*=factor;clamp(v,.01f,100.f);}
   }
   pos.add(startPoint);pin(q,pos);
  }
 }
 bool clipboardKey(int k){
  if(placing)return false;
  if(k==DIK_N&&(down(DIK_LSHIFT)||down(DIK_RSHIFT))){createEmpty(false);return true;}
  if(k==DIK_G){groupItems(down(DIK_LSHIFT)||down(DIK_RSHIFT));return true;}
  if(k!=DIK_C&&k!=DIK_D&&k!=DIK_V)return false;
  List copy;
  if(k==DIK_V)copy=clipItems;
  else{
   for(int i=0;i<int(items.size());++i)if(affected(i))copy.push_back(items[i]);
   if(k==DIK_C){clipItems=copy;return true;}
  }
  if(copy.empty())return true;
  mark();clearPick();xr_map<int,int> ids;
  for(auto& p:copy)ids[p.uid]=nextUid++;
  for(auto p:copy){
   bool root=!ids.count(p.parent);
   if(!root)p.parent=ids[p.parent];else if(indexOf(p.parent)<0)p.parent=0;
   p.uid=ids[p.uid];items.push_back(p);if(root)pick(int(items.size())-1,true);
  }
  reveal=true;return true;
 }

 void inheritTransform(int idx,const Item& old){
  auto& p=items[idx];YardAxes from(old.a,old.rx,old.rz),to(p.a,p.rx,p.rz);
  float scale[3]={p.sx/old.sx,p.sy/old.sy,p.sz/old.sz};
  auto mapVec=[&](Fvector v,bool size){
   Fvector dst;dst.set(0,0,0);
   for(int k=0;k<3;++k)dst.mad(to.axis[k],from.axis[k].dotproduct(v)*(size?scale[k]:1.f));
   return dst;
  };
  for(auto& q:items){
   int id=q.parent;while(id&&id!=p.uid){int j=indexOf(id);if(j<0)break;id=items[j].parent;}
   if(id!=p.uid)continue;
   auto pos=anchor(q);pos.sub(anchor(old));pos=mapVec(pos,true);pos.add(anchor(p));
   if(p.a!=old.a||p.rx!=old.rx||p.rz!=old.rz){
    YardAxes axes(q.a,q.rx,q.rz);for(auto& v:axes.axis)v=mapVec(v,false);setAngles(q,axes);
   }
   for(int k=0;k<3;k++){float& v=val(q,k+6);v*=scale[k];clamp(v,.01f,100.f);}
   pin(q,pos);
  }
 }
 void toggleBranch(int id,bool all){
  bool close=!folded.count(id);
  if(close)folded.insert(id);else folded.erase(id);
  if(all)for(auto& q:items){
   int par=q.parent;while(par&&par!=id){int j=indexOf(par);if(j<0)break;par=items[j].parent;}
   if(par==id){if(close)folded.insert(q.uid);else folded.erase(q.uid);}
  }
 }
