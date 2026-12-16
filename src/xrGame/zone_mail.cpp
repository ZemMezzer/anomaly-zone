#include "pch_script.h"
#include "Level.h"
#include "actor.h"
#include "xrServer.h"
#include "date_time.h"
#include "ai_space.h"
#include "level_graph.h"
#include "script_engine.h"
#include "zone_catalog.h"
#include "xrRazom/core/xrr_buf.h"
#include <deque>
#include <map>
#include <set>

namespace zone_mail
{
using std::string;
using zone_catalog::valid_id;
using zone_catalog::valid_name;

namespace
{
constexpr unsigned GeneralLimit = 100;
constexpr unsigned PageBytes = 12000;
constexpr char General[] = "general";
using Names = std::map<string,string>;
using Seen = std::map<string,u32>;

string readString(XrrReader& r, size_t limit)
{
    auto s = r.r_str();
    if (!r.ok || s.len > limit || memchr(s.ptr, 0, s.len)) { r.ok=false; return {}; }
    return string(s.ptr,s.len);
}
bool complete(const XrrReader& r) { return r.ok && r.cursor==r.end; }
bool story(const string& channel) { return channel.size()>4 && channel.compare(0,4,"npc:")==0; }
bool validChannel(const string& key) { return key==General || valid_id(key) || story(key); }

struct Message
{
    u32 id=0;
    u64 token=0;
    string participant, channel, time, body, caption, icon;
    // Player: sender and destination. NPC: recipient and story thread.
    bool npc() const { return story(channel) || participant.empty(); }
    string other(const string& viewer) const
    {
        if (channel==General || participant==viewer) return channel;
        return channel==viewer ? participant : string();
    }
    bool mine(const string& viewer) const { return !npc() && participant==viewer; }
    void write(XrrWriter& w) const
    {
        w.w_u32(id);
        w.w_u64(token);
        for (auto s : {&participant,&channel,&time,&body,&caption,&icon}) w.w_str(s->c_str());
    }
    bool read(XrrReader& r)
    {
        id=r.r_u32();
        token=r.r_u64();
        participant=readString(r,40);
        channel=readString(r,180);
        time=readString(r,5);
        body=readString(r,3700);
        caption=readString(r,3700);
        icon=readString(r,3700);
        return r.ok && id && token && validChannel(channel) && time.size()==5 &&
            !body.empty() && body.size()+caption.size()+icon.size()<=3700 &&
            (valid_id(participant) || (participant.empty() && channel==General)) &&
            participant!=channel && (npc() || (body.size()<=84 && caption.empty() && icon.empty()));
    }
};

struct Store
{
    Names names;
    std::map<string,Seen> seen;
    std::map<u32,Message> rows;
    std::deque<u32> general;

    u32 last() const { return rows.empty() ? 0 : rows.rbegin()->first; }
    bool accepts(u32 cursor,u64 token,const string& id) const
    {
        auto it=rows.find(cursor);
        return it!=rows.end() && it->second.token==token && !it->second.other(id).empty();
    }
    bool add(Message m)
    {
        if (m.id<=last()) return false;
        if (m.channel==General)
        {
            general.push_back(m.id);
            if (general.size()>GeneralLimit) { rows.erase(general.front()); general.pop_front(); }
        }
        const auto id=m.id;
        rows.emplace(id,std::move(m));
        return true;
    }
    bool mark(const string& viewer,const string& key,u32 id)
    {
        auto it=rows.find(id);
        if (it==rows.end() || it->second.other(viewer)!=key || seen[viewer][key]>=id) return false;
        seen[viewer][key]=id;
        return true;
    }
    string encode() const
    {
        XrrWriter w;
        w.w_u32(u32(names.size()));
        for (const auto& p : names)
        {
            w.w_str(p.first.c_str());
            w.w_str(p.second.c_str());
            const auto it=seen.find(p.first);
            w.w_u32(it==seen.end()?0:u32(it->second.size()));
            if (it!=seen.end()) for (const auto& s : it->second)
            {
                w.w_str(s.first.c_str());
                w.w_u32(s.second);
            }
        }
        w.w_u32(u32(rows.size()));
        for (const auto& p : rows) p.second.write(w);
        return string(reinterpret_cast<const char*>(w.buf.data()),w.buf.size());
    }
    bool decode(const string& bytes,const string& viewer={})
    {
        XrrReader r(reinterpret_cast<const u8*>(bytes.data()),bytes.size());
        for (u32 n=r.r_u32(); n; --n)
        {
            auto id=readString(r,40);
            auto name=readString(r,32);
            if (!valid_id(id) || !valid_name(name) || !names.emplace(id,name).second) return false;
            for (u32 k=r.r_u32(); k; --k)
            {
                auto key=readString(r,180);
                const u32 pos=r.r_u32();
                if (!validChannel(key) || (!viewer.empty() && viewer!=id)) return false;
                if (pos) seen[id][key]=pos; // Zero means this thread was never opened.
            }
        }
        for (u32 n=r.r_u32(); n; --n)
        {
            Message m;
            if (!m.read(r) || (!viewer.empty() && m.other(viewer).empty()) ||
                (!m.participant.empty() && !names.count(m.participant)) ||
                (valid_id(m.channel) && !names.count(m.channel)) || !add(std::move(m))) return false;
        }
        return complete(r);
    }
};

// State belongs to the loaded expedition. Staging a different menu entry
// must not overwrite a live session before the previous exit commit.
Store staged;
struct State
{
    Store data;
    string world,owner;
    bool guest=false,ready=false,syncing=false,cacheDirty=false;
    u32 retry=0,flushAt=0;
    std::map<string,u64> routes;
    std::set<string> online;
    std::deque<Message> alerts;
    std::map<string,unsigned> unread;
    void recount()
    {
        unread.clear();
        const auto& seen=data.seen[owner];
        for (auto& p : data.rows)
        {
            auto key=p.second.other(owner);
            if (!key.empty() && !p.second.mine(owner) && (!seen.count(key) || p.first>seen.at(key))) ++unread[key];
        }
    }
};
State live;
u32 revision=0;
string localName()
{
    zone_catalog::Record record;
    const auto& st=zone_catalog::CharacterStorage;
    return record.load(st.path(live.owner),st.tag,live.owner) ? record.h.name : "";
}

auto cachePath()
{
    string_path dir;
    FS.update_path(dir,"$app_data_root$","mail_cache");
    return zone_catalog::fs::path(dir)/live.world/(live.owner+".cache");
}
void flushCache()
{
    if (!live.guest || !live.ready || !live.cacheDirty || !valid_id(live.world)) return;
    auto bytes=live.world+"\n"+live.owner+"\n"+live.data.encode();
    const u32 sum=crc32(bytes.data(),u32(bytes.size()));
    bytes.append(reinterpret_cast<const char*>(&sum),sizeof(sum));
    live.cacheDirty=!zone_catalog::write_atomic(cachePath(),bytes);
    if (live.cacheDirty) Msg("! [ZoneMail] cache write failed");
}
void restoreCache()
{
    live.data={};
    string bytes;
    const string prefix=live.world+"\n"+live.owner+"\n";
    if (!zone_catalog::read_file(cachePath(),bytes,zone_catalog::Record::limit) ||
        bytes.size()<=prefix.size()+4 || bytes.compare(0,prefix.size(),prefix)!=0) return;
    u32 sum;
    memcpy(&sum,bytes.data()+bytes.size()-4,4);
    if (crc32(bytes.data(),u32(bytes.size()-4))!=sum) return;
    Store tmp;
    if (tmp.decode(bytes.substr(prefix.size(),bytes.size()-prefix.size()-4),live.owner))
        live.data=std::move(tmp);
}

// The wire cursor is the last visible message plus its random branch token.
// A stale checkpoint or a trimmed cursor forces a clean snapshot.
enum Op : u8 { Hello, Identify, Resume, Begin, Contact, Watermark, Page, Done, Post, Mark, NewRow };
struct Packet : XrrWriter
{
    explicit Packet(Op op) { w_u8(op); }
    void str(const string& text) { w_str(text.c_str()); }
    bool send(u64 route=0,const string& recipient={}) const { return transmit(route,recipient,*this); }
};

void sendContact(const string& id,const string& recipient={})
{
    Packet p(Contact);
    p.str(id);
    p.str(live.data.names.at(id));
    p.w_bool(id==live.owner || live.routes.count(id));
    for (const auto& dest : live.routes)
        if (recipient.empty() || dest.first==recipient) p.send(dest.second,dest.first);
}

void synchronize(const string& id,u64 route,u32 cursor,u64 token)
{
    const auto& db=live.data;
    if (!db.accepts(cursor,token,id)) cursor=0;
    Packet begin(Begin);
    begin.w_u32(cursor);
    if (!begin.send(route,id)) return;
    for (const auto& p : db.names) sendContact(p.first,id);
    const auto seen=db.seen.find(id);
    if (seen!=db.seen.end()) for (const auto& p : seen->second)
    {
        Packet mark(Watermark);
        mark.str(p.first);
        mark.w_u32(p.second);
        if (!mark.send(route,id)) return;
    }
    Packet page(Page);
    u32 count=0;
    for (auto it=db.rows.upper_bound(cursor); it!=db.rows.end(); ++it)
    {
        if (it->second.other(id).empty()) continue;
        if (page.buf.size()>PageBytes)
        {
            if (!page.send(route,id)) return;
            page=Packet(Page);
        }
        it->second.write(page);
        ++count;
    }
    if (page.buf.size()>1 && !page.send(route,id)) return;
    Packet done(Done);
    done.w_u32(count);
    done.send(route,id);
    Msg("[ZoneMail] sync cursor=%u sent=%u",cursor,count);
}

void notify(const Message& m)
{
    const auto key=m.other(live.owner);
    if (key.empty()) return;
    if (!m.mine(live.owner))
    {
        live.alerts.push_back(m);
        ++live.unread[key];
    }
    ++revision;
}
bool post(Message m)
{
    if (live.guest || !live.ready || live.data.last()==UINT32_MAX || m.body.empty() ||
        m.body.size()+m.caption.size()+m.icon.size()>3700 || m.channel.size()>180 ||
        !validChannel(m.channel) || m.channel==m.participant ||
        (!m.participant.empty() && !live.data.names.count(m.participant)) ||
        (valid_id(m.channel) && !live.data.names.count(m.channel)) || (!m.npc() && m.body.size()>84)) return false;
    m.id=live.data.last()+1;
    static std::mt19937_64 randomToken(std::random_device{}());
    do m.token=randomToken(); while (!m.token);
    u32 y,mo,d,h,min,sec,ms;
    split_time(Level().GetGameTime(),y,mo,d,h,min,sec,ms);
    char stamp[16];
    xr_sprintf(stamp,"%02u:%02u",h,min);
    m.time=stamp;
    const bool trim=m.channel==General && live.data.general.size()==GeneralLimit;
    live.data.add(m);
    notify(m);
    if (trim) live.recount();
    Packet p(NewRow);
    m.write(p);
    for (const auto& dest : live.routes)
        if (!m.other(dest.first).empty()) p.send(dest.second,dest.first);
    return true;
}

void server(u64 sender,Op op,XrrReader& r)
{
    string id,name;
    if (!live.ready || !resolve(sender,id,name) || !valid_id(id) || id==live.owner) return;
    if (op==Hello)
    {
        auto claimed=readString(r,40);
        auto display=readString(r,32);
        if (!complete(r) || claimed!=id) return;
        if (valid_name(display) && !_stricmp(name.c_str(),display.c_str())) name=display;
        if (!valid_name(name)) return;
        live.data.names[id]=name;
        Packet p(Identify);
        p.str(live.world);
        p.str(id);
        p.send(sender,id);
        return;
    }
    if (op==Resume)
    {
        auto world=readString(r,40);
        auto character=readString(r,40);
        auto cursor=r.r_u32();
        auto token=r.r_u64();
        if (!complete(r) || live.world!=world || character!=id || !live.data.names.count(id)) return;
        live.routes[id]=sender;
        live.online.insert(id);
        ++revision;
        sendContact(id);
        synchronize(id,sender,cursor,token);
        return;
    }
    auto route=live.routes.find(id);
    if (route==live.routes.end() || route->second!=sender) return;
    if (op==Post)
    {
        Message m;
        m.participant=id;
        m.channel=readString(r,40);
        m.body=readString(r,84);
        if (complete(r) && (m.channel==General || valid_id(m.channel)) &&
            m.body.find_first_of("\r\n\t")==string::npos && m.body.find("%c[")==string::npos)
            post(std::move(m));
    }
    if (op==Mark)
    {
        auto key=readString(r,180);
        const auto n=r.r_u32();
        if (complete(r)) live.data.mark(id,key,n);
    }
}

u32 received=0;
void client(Op op,XrrReader& r)
{
    if (op==Identify)
    {
        auto world=readString(r,40);
        auto id=readString(r,40);
        if (!complete(r) || !valid_id(world) || live.owner!=id) return;
        live.world=world;
        restoreCache();
        Packet p(Resume);
        p.str(world);
        p.str(id);
        p.w_u32(live.data.last());
        p.w_u64(live.data.rows.empty()?0:live.data.rows.rbegin()->second.token);
        p.send();
        return;
    }
    if (op==Begin)
    {
        auto cursor=r.r_u32();
        if (!complete(r) || (cursor && cursor!=live.data.last())) return;
        if (!cursor) live.data={};
        live.ready=false;
        live.online.clear();
        live.data.names.clear();
        live.data.seen.clear();
        live.syncing=true;
        received=0;
        return;
    }
    if (!live.syncing && !live.ready) return;
    if (op==Contact)
    {
        auto id=readString(r,40);
        auto name=readString(r,32);
        bool online=r.r_bool();
        if (!complete(r) || !valid_id(id) || !valid_name(name)) return;
        live.data.names[id]=name;
        if (online) live.online.insert(id); else live.online.erase(id);
        if (live.ready) { ++revision; live.cacheDirty=true; }
    }
    else if (op==Watermark && live.syncing)
    {
        auto key=readString(r,180);
        u32 n=r.r_u32();
        if (complete(r) && validChannel(key)) live.data.seen[live.owner][key]=n;
    }
    else if ((op==Page && live.syncing) || (op==NewRow && live.ready))
    {
        while (r.cursor<r.end)
        {
            Message m;
            if (!m.read(r) || m.other(live.owner).empty()) return;
            if (!live.data.add(m)) continue;
            if (live.syncing) ++received;
            else
            {
                notify(m);
                live.cacheDirty=true;
                if (m.channel==General) live.recount();
            }
        }
    }
    else if (op==Done && live.syncing)
    {
        const auto expected=r.r_u32();
        live.syncing=false;
        if (!complete(r) || expected!=received || !live.data.names.count(live.owner)) return;
        live.ready=true;
        live.recount();
        ++revision;
        live.cacheDirty=true;
        flushCache();
        Msg("[ZoneMail] ready received=%u general=%u",received,u32(live.data.general.size()));
    }
}

void tick()
{
    u32 now=Device.dwTimeGlobal;
    if (live.guest && !live.ready && now>=live.retry)
    {
        live.retry=now+7000;
        Packet hello(Hello);
        hello.str(live.owner);
        hello.str(localName());
        hello.send();
    }
    if (!live.guest && live.ready && now>=live.retry)
    {
        live.retry=now+750;
        for (auto it=live.routes.begin();it!=live.routes.end();)
        {
            string id,name;
            if (resolve(it->second,id,name) && id==it->first) { ++it; continue; }
            const auto old=it->first;
            it=live.routes.erase(it);
            live.online.erase(old);
            sendContact(old);
            ++revision;
        }
    }
    if (live.cacheDirty && now>=live.flushAt)
    {
        live.flushAt=now+2000;
        flushCache();
    }
}
} // namespace

void receive(u64 sender,XrrReader& r)
{
    if (live.owner.empty() || !r.good()) return;
    const Op op=Op(r.r_u8());
    if (sender && !live.guest) server(sender,op,r);
    else if (!sender && live.guest) client(op,r);
}

bool stage(const string& bytes)
{
    Store tmp;
    if (!bytes.empty() && !tmp.decode(bytes)) return false;
    staged=std::move(tmp);
    return true;
}

bool save(const string& world,string& bytes)
{
    if (live.world!=world || live.guest || !live.ready) return false;
    bytes=live.data.encode();
    return true;
}

void select(const string& mode,const string& world,const string& character)
{
    if (mode=="active") return;
    flushCache();
    live={};
    ++revision;
    if (mode!="local" && mode!="create" && mode!="guest") return;
    live.owner=character;
    live.guest=mode=="guest";
    if (live.guest) return;
    live.world=world;
    if (mode=="local") live.data=std::move(staged);
    auto name=localName();
    if (!valid_name(name)) { Msg("! [ZoneMail] cannot resolve selected character"); return; }
    live.data.names[character]=name;
    live.online.insert(character);
    live.ready=true;
    live.recount();
}

namespace
{
void field(lua_State* L,const char* key,const string& s)
{
    lua_pushlstring(L,s.data(),s.size());
    lua_setfield(L,-2,key);
}
void number(lua_State* L,const char* key,u32 n)
{
    lua_pushnumber(L,n);
    lua_setfield(L,-2,key);
}
void flag(lua_State* L,const char* key,bool value)
{
    lua_pushboolean(L,value);
    lua_setfield(L,-2,key);
}
void row(lua_State* L,const Message& m)
{
    lua_createtable(L,0,7);
    number(L,"id",m.id);
    field(L,"author",m.npc()?"npc":m.participant);
    field(L,"body",m.body);
    field(L,"caption",m.caption);
    field(L,"time",m.time);
    field(L,"icon",m.icon);
    const auto name=live.data.names.find(m.participant);
    if (!m.npc() && name!=live.data.names.end()) field(L,"name",name->second);
}
int poll(lua_State* L)
{
    tick();
    lua_pushnumber(L,revision);
    lua_newtable(L);
    int n=0;
    while (!live.alerts.empty())
    {
        row(L,live.alerts.front());
        live.alerts.pop_front();
        lua_rawseti(L,-2,++n);
    }
    return 2;
}
int unread(lua_State* L)
{
    u32 n=0;
    if (live.ready) for (const auto& p : live.unread) n+=p.second;
    lua_pushnumber(L,n);
    return 1;
}
int view(lua_State* L)
{
    const string selected=luaL_optstring(L,1,"");
    lua_newtable(L);
    lua_pushstring(L,live.owner.c_str());
    if (!live.ready) return 2;
    std::map<string,const Message*> latest;
    latest[General]=nullptr;
    for (const auto& p : live.data.names) if (p.first!=live.owner) latest[p.first]=nullptr;
    for (const auto& p : live.data.rows)
    {
        auto key=p.second.other(live.owner);
        if (!key.empty()) latest[key]=&p.second;
    }
    int index=0;
    for (const auto& p : latest)
    {
        const auto& key=p.first;
        lua_createtable(L,0,7);
        field(L,"key",key);
        number(L,"count",live.unread[key]);
        const auto name=live.data.names.find(key);
        if (name!=live.data.names.end())
        {
            field(L,"title",name->second);
            flag(L,"player",true);
            flag(L,"online",live.online.count(key)!=0);
        }
        if (p.second) { row(L,*p.second); lua_setfield(L,-2,"last"); }
        if (selected==key)
        {
            lua_newtable(L);
            int i=0;
            for (const auto& item : live.data.rows)
                if (item.second.other(live.owner)==key)
                {
                    row(L,item.second);
                    lua_rawseti(L,-2,++i);
                }
            lua_setfield(L,-2,"list");
        }
        lua_rawseti(L,-3,++index);
    }
    return 2;
}
int send(lua_State* L)
{
    const string key=luaL_checkstring(L,1);
    const string body=luaL_checkstring(L,2);
    if (!live.ready) { lua_pushliteral(L,"mail_sync"); return 1; }
    if (key!=General && (!live.data.names.count(key) || key==live.owner))
    { lua_pushliteral(L,"peer_left"); return 1; }
    if (body.empty() || body.size()>84) { lua_pushliteral(L,"invalid_msg"); return 1; }
    if (live.guest)
    {
        Packet p(Post);
        p.str(key);
        p.str(body);
        if (p.send()) return 0;
    }
    else
    {
        Message m;
        m.participant=live.owner;
        m.channel=key;
        m.body=body;
        if (post(std::move(m))) return 0;
    }
    lua_pushliteral(L,"send_failed");
    return 1;
}
int letter(lua_State* L)
{
    if (!live.ready || live.guest) return 0;
    Message m;
    if (lua_isnoneornil(L,2)) m.channel=General;
    else
    {
        m.participant=luaL_optstring(L,1,live.owner.c_str());
        m.channel=string("npc:")+luaL_checkstring(L,2);
    }
    m.caption=luaL_checkstring(L,3);
    m.body=luaL_checkstring(L,4);
    m.icon=luaL_optstring(L,5,"");
    const bool here=!m.other(live.owner).empty();
    if (!post(std::move(m))) return 0;
    lua_pushboolean(L,1);
    if (!here) return 1;
    row(L,live.alerts.back());
    live.alerts.pop_back();
    return 2;
}
int mark(lua_State* L)
{
    if (!live.ready) return 0;
    const string key=luaL_checkstring(L,1);
    u32 n=u32(luaL_checkinteger(L,2));
    const auto& seen=live.data.seen[live.owner];
    if (!n || (seen.count(key) && seen.at(key)>=n)) return 0;
    if (live.guest)
    {
        Packet p(Mark);
        p.str(key);
        p.w_u32(n);
        if (!p.send()) return 0;
        live.cacheDirty=true;
    }
    if (live.data.mark(live.owner,key,n)) { live.recount(); ++revision; }
    return 0;
}
int reset(lua_State*)
{
    flushCache();
    if (live.guest)
    {
        live.ready=false;
        live.syncing=false;
        live.retry=0;
    }
    else
    {
        live.routes.clear();
        live.online.clear();
        live.online.insert(live.owner);
    }
    live.alerts.clear();
    ++revision;
    return 0;
}
} // namespace

void bind(lua_State* L)
{
    lua_getglobal(L,"game");
    const luaL_Reg methods[]={
        {"zone_mail_view",view},{"zone_mail_poll",poll},{"zone_mail_unread",unread},
        {"zone_mail_send",send},{"zone_mail_read",mark},{"zone_mail_letter",letter},
        {"zone_mail_reset",reset},{nullptr,nullptr}};
    luaL_register(L,nullptr,methods);
    lua_pop(L,1);
}
} // namespace zone_mail
