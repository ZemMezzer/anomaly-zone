#include "../zone_news.h"
#include "../xrRazom/bridge/xrr_bridge_player.h"
#include "../game_news.h"
#include "../alife_registry_wrappers.h"
#include "../map_manager.h"
#include "../GametaskManager.h"
#include "../GameTask.h"
#include "../map_marks.h"
#include "../map_location.h"
#include "../../WebUI/Channel.h"
#include "pch_script.h"
namespace webui {
bool render();
void hide();
void send(int,int,int,int);
Channel* connection();
static CUIStatic* panel;
static bool active;
static ULONGLONG openedAt;
static bool warming;
static ULONGLONG warmStart, readyAt;
static int surface; // 0 native, 1 desktop, 2 toolbar over the original app
// Only Lua-resolved textures from the game map registry are accepted.
static void readTerrain(Channel* c,const char* name)
{
    c->mapBytes=0;
    if (!*name || strstr(name,"..") || strchr(name,':') || *name=='\\' || *name=='/') return;
    string_path asset,path;
    sprintf_s(asset,"%s.dds",name);
    FS.update_path(path,"$game_textures$",asset);
    if (!FS.exist(path)) return;
    auto* reader=FS.r_open(path);
    if (!reader) return;
    if (reader->length()>=128 && reader->length()<=sizeof(c->terrain)) {
        c->mapBytes=reader->length();
        reader->r(c->terrain,c->mapBytes);
        c->error=0;
        if (strstr(Core.Params,"-zoneos_smoke")) Msg("* ZoneOS: terrain %s %d",name,c->mapBytes);
    }
    FS.r_close(reader);
}
static void gameRows(Channel* c)
{
    xr_string rows;
    auto field=[&](const char* s) {
        static const char digits[]="0123456789ABCDEF";
        for (;s && *s && rows.size()<maxReply-16;++s) {
            unsigned char x=*s;
            if (x<32 || x>=127 || x=='%' || x=='|') {
                rows+='%'; rows+=digits[x>>4]; rows+=digits[x&15];
            } else rows+=*s;
        }
    };
    if (!strcmp(c->request,"news")) {
        const auto& news=Actor()->game_news_registry->registry().objects();
        for (auto it=news.rbegin();it!=news.rend() && rows.size()<maxReply-64;++it) {
            if (it->m_type!=GAME_NEWS_DATA::eNews) continue;
            field(zone_news_value(it->news_caption,false).c_str()); rows+='|'; field(zone_news_value(it->news_text,false).c_str()); rows+='\n';
        }
    } else {
        for (const auto& key:Level().MapManager().Locations()) {
            auto* spot=key.location;
            if (!key.actual || !spot || !spot->SpotEnabled() || !spot->LevelMapSpot() ||
                !spot->GetLevelName().size() || rows.size()>maxReply-512) continue;
            if (auto* rel=smart_cast<CRelationMapLocation*>(spot))
                if (!rel->VisibleOnLevelMap()) continue;
            if (auto* point=smart_cast<CPointMapLocation*>(spot))
                if (point->PointKind()==CPointMapLocation::eMark) continue;
            const shared_str map = c->request[7]==':' ? shared_str(c->request+8) : Level().name();
            if (strcmp(spot->GetLevelName().c_str(),map.c_str())) continue;
            auto pos=spot->GetPosition();
            char coords[120];
            sprintf_s(coords,"|%.2f|%.2f|%d|%u|",pos.x,pos.y,spot->PointerEnabled()?1:0,key.object_id);
            field(spot->GetLevelName().c_str()); rows+=coords; field(spot->CurrentSpotType()); rows+='|';
            field(spot->GetHint()); rows+='|';
            if (auto* task=Level().GameTaskManager().HasGameTask(spot,true)) field(task->GetID_script());
            rows+='\n';
        }
    }
    if (rows.size()<maxReply) {
        memcpy(c->reply,rows.c_str(),rows.size()+1);
        c->error=0;
    }
}

// Resolve the target again on every click. The web page supplies no action text.
static void mapSpot(Channel* c,lua_State* L)
{
    unsigned id,choice;
    char map[96],kind[128];
    if (sscanf_s(c->request,"spot:%u:%95[^:]:%127[^:]:%u",&id,map,(unsigned)sizeof(map),kind,(unsigned)sizeof(kind),&choice)!=4 || id>=65535) return;
    for (const auto& key:Level().MapManager().Locations()) {
        auto* spot=key.location;
        if (key.object_id!=id || !key.actual || !spot || !spot->SpotEnabled() || !spot->LevelMapSpot() ||
            !spot->GetLevelName().size() || strcmp(map,spot->GetLevelName().c_str()) ||
            strcmp(kind,spot->CurrentSpotType()) || smart_cast<CPointMapLocation*>(spot)) continue;
        if (auto* rel=smart_cast<CRelationMapLocation*>(spot))
            if (!rel->VisibleOnLevelMap()) continue;
        if (choice==0) {
            if (auto* task=Level().GameTaskManager().HasGameTask(spot,true)) {
                Level().GameTaskManager().SetActiveTask(task);
                MapMarks().select(0);
            } else if (CMapMarkManager::followable(u16(id))) MapMarks().select_object(u16(id));
            luabind::functor<void> selected;
            if (ai().script_engine().functor("pda.map_spot_selected",selected))
                selected(u16(id),spot->GetLevelName().c_str(),spot->CurrentSpotType());
            c->error=0;
            strcpy_s(c->reply,"ok");
            return;
        }
        if (choice==1) {
            Fvector pos;
            auto p=spot->GetPosition();
            pos.set(p.x,Actor()->Position().y,p.y);
            xrr_tag_place_from_map(map,pos,u16(id));
            c->error=0;
            strcpy_s(c->reply,"ok");
            return;
        }
        const int top=lua_gettop(L);
        lua_getglobal(L,"nomads_webui");
        if (lua_istable(L,-1)) {
            lua_getfield(L,-1,"spot_menu");
            lua_pushinteger(L,id); lua_pushstring(L,map); lua_pushstring(L,spot->GetHint()); lua_pushinteger(L,choice-2);
            if (lua_pcall(L,4,1,0)==0) {
                size_t size=0;
                const char* result=lua_tolstring(L,-1,&size);
                if (result && size<maxReply) {
                    memcpy(c->reply,result,size+1);
                    c->error=0;
                }
            } else Msg("! WebUI map: %s",lua_tostring(L,-1));
        }
        lua_settop(L,top);
        return;
    }
}

void tick()
{
    Channel* c=connection();
    if (!strstr(Core.Params,"-nomads_webui")) return;
    lua_State* L=ai().script_engine().lua();
    if (!L) return;
    lua_pushliteral(L,"zoneos_surface");
    lua_rawget(L,LUA_GLOBALSINDEX);
    const bool initialized=lua_isnumber(L,-1);
    surface=(int)lua_tointeger(L,-1);
    lua_pop(L,1);
    // First actor update has installed the desktop and restored its settings.
    // Drain shared frames until Chromium has painted the populated shell.
    if (!c && initialized && !openedAt) {
        warming=true;
        warmStart=GetTickCount64();
        readyAt=0;
    }
    if (warming) {
        const bool frame=render();
        c=connection();
        const auto elapsed=GetTickCount64()-warmStart;
        if (c && frame && c->shellReady && !readyAt) {
            readyAt=GetTickCount64();
            Msg("* WebUI: desktop ready in %llu ms",elapsed);
        }
        if (!c || elapsed>8000 || (readyAt && GetTickCount64()-readyAt>160)) {
            warming=false;
            if (!openedAt) hide();
        }
    }
    if (!c || !c->visible) return;
    lua_pushboolean(L,c->shellReady);
    lua_setglobal(L,"zoneos_available");
    lua_pushboolean(L,active && surface==1);
    lua_setglobal(L,"zoneos_web_input");
    if (c->rpc!=1) return;
    c->request[maxRequest-1]=0;
    c->error=1;
    strcpy_s(c->reply,"Unsupported request");
    // Never use a page-supplied name as a script function.
    if (active && surface==1 && !strncmp(c->request,"spot:",5)) mapSpot(c,L);
    else if (active && surface==1 && !strncmp(c->request,"ping:",5)) {
        int x,z;
        if (sscanf_s(c->request+5,"%7d,%7d",&x,&z)==2 && x>=-100000 && x<=100000 && z>=-100000 && z<=100000) {
            Fvector pos,anchor;
            pos.set(x/10.f,Actor()->Position().y,z/10.f);
            GameGraph::_GRAPH_ID graph;
            u32 vertex;
            if (nearest_game_vertex_point(Level().name(),pos,graph,anchor,vertex)) {
                pos.y=anchor.y;
                xrr_tag_place_from_map(Level().name().c_str(),pos,u16(-1));
                c->error=0;
                strcpy_s(c->reply,"ok");
            }
        }
    }
    else if (active && surface && (!strcmp(c->request,"markers") || !strncmp(c->request,"markers:",8) || !strcmp(c->request,"news"))) {
        gameRows(c);
    }
    else if (!strcmp(c->request,"desktop") || !strcmp(c->request,"status") ||
        !strncmp(c->request,"echo:",5) || (active && surface && c->visible &&
        (!strncmp(c->request,"open:",5) || !strncmp(c->request,"app:",4) || (!strcmp(c->request,"terrain") || !strncmp(c->request,"terrain:",8)) || !strncmp(c->request,"pin:",4) || !strncmp(c->request,"unpin:",6))))
    {

        int top=lua_gettop(L);
        lua_getglobal(L,"nomads_webui");
        if (lua_istable(L,-1))
        {
            lua_getfield(L,-1,"request");
            lua_pushstring(L,c->request);
            if (lua_pcall(L,1,1,0)==0)
            {
                size_t size=0;
                const char* answer=lua_tolstring(L,-1,&size);
                if ((!strcmp(c->request,"terrain") || !strncmp(c->request,"terrain:",8)) && answer && size<200) {
                    readTerrain(c,answer);
                }
                else if (answer && size<maxReply && !memchr(answer,0,size))
                {
                    memcpy(c->reply,answer,size+1);
                    c->error=0;
                    if (strstr(Core.Params,"-zoneos_smoke") && !strncmp(c->request,"open:",5))
                        Msg("* ZoneOS: %s -> %.40s",c->request,c->reply);
                }
            }
            else
            {
                Msg("! WebUI Lua error: %s",lua_tostring(L,-1));
                strcpy_s(c->reply,"Game data unavailable");
            }
        }
        lua_settop(L,top);
    }
    InterlockedExchange(&c->rpc,2);
}
static bool key(int dik, bool press)
{
    Channel* c=connection();
    const bool navigation = dik==DIK_UP || dik==DIK_DOWN || dik==DIK_LEFT || dik==DIK_RIGHT ||
        dik==DIK_ADD || dik==DIK_SUBTRACT;
    if (!c || (!c->focused && !(navigation && surface==1)) || dik<0 || dik>255 || dik==1) return false;
    UINT scan=(dik & 0x80) ? 0xe000 | (dik & 127) : dik;
    HKL layout=GetKeyboardLayout(0);
    UINT vk=MapVirtualKeyExW(scan,MAPVK_VSC_TO_VK,layout);
    if (!vk) return true;
    BYTE keys[256]={};
    GetKeyboardState(keys);
    keys[vk]=press?128:0;
    int mods=(keys[VK_SHIFT]&128?2:0)|(keys[VK_CONTROL]&128?4:0)|(keys[VK_MENU]&128?8:0);
    int native=1|((dik&127)<<16)|((dik&128)?1<<24:0);
    send(vk,press?native:native|0xc0000000,press?KeyDown:KeyUp,mods);
    if (press && (!(mods & 12) || (mods & 12)==12))
    {
        WCHAR chars[8];
        int n=ToUnicodeEx(vk,scan,keys,chars,8,4,layout);
        for (int i=0;i<n;++i)
            if (chars[i]>=32 || chars[i]==13) send(chars[i],native,Character,mods);
    }
    return true;
}
bool typing() { return active && connection() && connection()->focused; }
bool textKey(int dik, bool press) { return typing() && key(dik,press); }
static constexpr float w=764.f, h=652.f;
static Frect bounds(CUIPdaWnd* pda)
{
    Frect r;
    if (auto* bar=pda->FindChild("zos_mobile_bar"))
        bar->GetAbsoluteRect(r);
    else
    {
        pda->GetAbsoluteRect(r);
        r.left+=18.f;
        r.top+=20.f;
    }
    return r;
}
static bool prepare()
{
    active=false;
    if (!strstr(Core.Params,"-nomads_webui")) return false;
    const bool frame=render();
    Channel* c=connection();
    active=frame && c && c->shellReady && surface!=0;
    // Suppress the native tabs during the first actor update and cold start.
    // Never cover a looted PDA. Retain native fallback on a failed launch.
    if (!active && c && openedAt && Actor() && Actor()->inventory().GetActiveSlot()!=14 &&
        GetTickCount64()-openedAt < (surface==1 ? 3000u : 180u)) return true;
    return active && surface==1;
}
static void draw(CUIPdaWnd* pda)
{
    if (!active) return;
    if (!panel)
    {
        panel = xr_new<CUIStatic>();
        panel->InitTextureEx("$user$nomads_web", "hud\\default");
        panel->SetStretchTexture(true);
    }
    const Frect r=bounds(pda);
    panel->SetWndPos(Fvector2().set(r.left,r.top));
    const float clip=surface==2 ? 38.f : h;
    panel->SetWndSize(Fvector2().set(w,clip));
    panel->SetTextureRect(Frect().set(0,0,width,surface==2 ? 42.f : (float)height));
    panel->Draw();
    if (strstr(Core.Params,"-zoneos_smoke"))
    {

        static ULONGLONG start=GetTickCount64();
        static int step=0;
        // Real input through the PDA transform. The QA script hides and reopens it.
        static const int points[][2]={{65,58},{68,174},{66,287},{484,149},{66,405},{66,520},{30,688},{30,688},{68,58},{152,686}};
        if (step<10 && GetTickCount64()-start>1800+step*2100)
        {
            float x=r.left+points[step][0]*w/width;
            float y=r.top+points[step][1]*h/height;
            Msg("* ZoneOS: step %d surface %d",step,surface);
            ++step;
            pda->OnMouseAction(x,y,WINDOW_MOUSE_MOVE);
            pda->OnMouseAction(x,y,WINDOW_LBUTTON_DOWN);
            pda->OnMouseAction(x,y,WINDOW_LBUTTON_UP);
        }
    }
}
static bool mouse(CUIPdaWnd* pda, float x, float y, EUIMessages action)
{
    if (!active) return false;
    const Frect r=bounds(pda);
    int u = (int)floorf((x-r.left)*width/w);
    int v = (int)floorf((y-r.top)*height/h);
    bool outside = u<0 || u>=width || v<0 || v>=height;
    if (surface==2 && (outside || v>=42)) { if (action==WINDOW_MOUSE_MOVE) send(u,v,Leave,0); return false; }
    switch (action)
    {
    case WINDOW_MOUSE_MOVE: send(u,v,outside?Leave:Move,0); break;
    case WINDOW_LBUTTON_DOWN: send(!outside,0,Focus,0); if (!outside) send(u,v,Down,0); break;
    case WINDOW_RBUTTON_DOWN: if (!outside) send(u,v,RightDown,0); break;
    case WINDOW_RBUTTON_UP: send(u,v,RightUp,0); break;
    case WINDOW_LBUTTON_UP: send(u,v,Up,0); break;
    case WINDOW_MOUSE_WHEEL_UP: case WINDOW_MOUSE_WHEEL_DOWN:
        if (!outside) send(u,v,Scroll,action==WINDOW_MOUSE_WHEEL_UP?120:-120);
        break;
    default: break;
    }
    return true;
}
}
