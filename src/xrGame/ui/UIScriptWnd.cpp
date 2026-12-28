#include "pch_script.h"
#include "UIScriptWnd.h"
#include "object_broker.h"
#include "../callback_info.h"


#include "../../WebUI/Channel.h"
namespace gameui {
void send(int,int,int,int);
bool submit(const char*,const xr_string&);
struct Document {
    xr_string screen, payload, input;
    size_t contentStart=0;
    unsigned id=0;
    int pending=0;
};
static xr_map<CUIWindow*,Document> documents;
static unsigned sequence=0;
void publish(CUIWindow* owner,LPCSTR screen,LPCSTR data)
{
    if (!owner || !screen || !data || strlen(screen)>40 || strspn(screen,"abcdefghijklmnopqrstuvwxyz_")!=strlen(screen)) return;
    if (!*screen) { documents.erase(owner); return; }
    if (strlen(data)>webui::maxReply-256) { Msg("! AmberUI: oversized document %s",screen); return; }
    auto& doc=documents[owner];
    if (doc.screen==screen && doc.contentStart && !strcmp(doc.payload.c_str()+doc.contentStart,data)) return;
    if (++sequence==0) ++sequence;
    doc.id=sequence;
    doc.screen=screen;
    doc.pending=0;
    char prefix[48];
    sprintf_s(prefix,"page\t%u\t",doc.id);
    doc.payload=prefix;
    doc.contentStart=doc.payload.size();
    doc.payload+=data;
}
bool document(CUIWindow* owner)
{
    auto it=documents.find(owner);
    if (it==documents.end()) return false;
    if (it->second.screen!="hidden") submit(it->second.screen.c_str(),it->second.payload);
    return true;
}
void pumpAction();
int consume(CUIWindow* owner)
{
    pumpAction();
    auto it=documents.find(owner);
    if (it==documents.end()) return 0;
    const int cmd=it->second.pending;
    it->second.pending=0;
    return cmd;
}
void forget(CUIWindow* owner) { documents.erase(owner); }
LPCSTR value(CUIWindow* owner)
{
    auto it=documents.find(owner);
    return it==documents.end()?"":it->second.input.c_str();
}
LPCSTR input(CUIDialogWndEx* owner){return value(owner);}
void publishScript(CUIDialogWndEx* owner,LPCSTR screen,LPCSTR data){
    if (!screen) return;
    if (strcmp(screen,"storage") && strcmp(screen,"preferences")) documents.erase(owner);
    publish(owner,screen,data);
}
webui::Channel* connection();
bool key(int dik,bool press)
{
    auto c=connection();
    if (!c || !c->focused || dik<=1 || dik>255) return false;
    UINT scan=(dik & 0x80) ? 0xe000 | (dik & 127) : dik;
    HKL layout=GetKeyboardLayout(0);
    UINT vk=MapVirtualKeyExW(scan,MAPVK_VSC_TO_VK,layout);
    if (!vk) return true;
    BYTE keys[256]={};
    GetKeyboardState(keys);
    keys[vk]=press?128:0;
    int mods=(keys[VK_SHIFT]&128?2:0)|(keys[VK_CONTROL]&128?4:0)|(keys[VK_MENU]&128?8:0);
    int native=1|((dik&127)<<16)|((dik&128)?1<<24:0);
    send(vk,press?native:native|0xc0000000,press?webui::KeyDown:webui::KeyUp,mods);
    if (press && (!(mods & 12) || (mods & 12)==12))
    {
        WCHAR chars[8];
        int n=ToUnicodeEx(vk,scan,keys,chars,8,4,layout);
        for (int i=0;i<n;++i)
            if (chars[i]>=32 || chars[i]==13) send(chars[i],native,webui::Character,mods);
    }
    return true;
}
void command(unsigned id,int action,const char* hex)
{
    if (action<=0 || action>65535) return;
    for (auto& entry:documents) if (entry.second.id==id && entry.first->IsShown()) {
        if (entry.second.pending) return;
        xr_string value;
        if (hex) {
            const size_t len=strlen(hex);
            if (len>240 || len%2 || strspn(hex,"0123456789abcdef")!=len) return;
            for (size_t i=0;i<len;i+=2) {
                char byte[3]={hex[i],hex[i+1],0};
                int code=int(strtoul(byte,nullptr,16));
                if (code<32 || code==127) return;
                value+=char(code);
            }
        }
        entry.second.input=value;
        entry.second.pending=action;
        return;
    }
}
}

CUIDialogWndEx::CUIDialogWndEx()
{
}

CUIDialogWndEx::~CUIDialogWndEx()
{
	gameui::documents.erase(this);
	delete_data(m_callbacks);
}

void CUIDialogWndEx::Register(CUIWindow* pChild)
{
	pChild->SetMessageTarget(this);
}

void CUIDialogWndEx::Register(CUIWindow* pChild, LPCSTR name)
{
	pChild->SetWindowName(name);
	pChild->SetMessageTarget(this);
}

void CUIDialogWndEx::SendMessage(CUIWindow* pWnd, s16 msg, void* pData)
{
	event_comparer ec(pWnd, msg);

	CALLBACK_IT it = std::find_if(m_callbacks.begin(), m_callbacks.end(), ec);
	if (it == m_callbacks.end())
		return inherited::SendMessage(pWnd, msg, pData);

	((*it)->m_callback)();

	//	if ( (*it)->m_cpp_callback )	
	//		(*it)->m_cpp_callback(pData);
}

bool CUIDialogWndEx::Load(LPCSTR xml_name)
{
	return true;
}

SCallbackInfo* CUIDialogWndEx::NewCallback()
{
	m_callbacks.push_back(xr_new<SCallbackInfo>());
	return m_callbacks.back();
}

void CUIDialogWndEx::AddCallback(LPCSTR control_id, s16 evt, const ::luabind::functor<void>& functor,
                                 const ::luabind::object& object)
{
	// Find existing callback for this control+event and replace it
	for (auto& cb : m_callbacks)
	{
		if (cb->m_control_name == control_id && cb->m_event == evt)
		{
			cb->m_callback.set(functor, object);
			return;
		}
	}
	// No existing callback, create new one
	SCallbackInfo* c = NewCallback();
	c->m_callback.set(functor, object);
	c->m_control_name = control_id;
	c->m_event = evt;
}


bool CUIDialogWndEx::OnKeyboardAction(int dik, EUIMessages keyboard_action)
{
	if (gameui::documents.find(this)!=gameui::documents.end() &&
        (keyboard_action==WINDOW_KEY_PRESSED || keyboard_action==WINDOW_KEY_RELEASED) &&
        gameui::key(dik,keyboard_action==WINDOW_KEY_PRESSED)) return true;
    return inherited::OnKeyboardAction(dik, keyboard_action);
}

namespace gameui {
bool mouse(CUIWindow* owner,float x,float y,EUIMessages mouse_action)
{
    auto it=documents.find(owner);
    if (it!=gameui::documents.end() && it->second.screen!="hidden") {
        int kind=webui::Move, delta=0;
        switch (mouse_action) {
        case WINDOW_LBUTTON_DOWN: case WINDOW_LBUTTON_DB_CLICK: kind=webui::Down; break;
        case WINDOW_LBUTTON_UP: kind=webui::Up; break;
        case WINDOW_MOUSE_MOVE: break;
        case WINDOW_MOUSE_WHEEL_UP: case WINDOW_MOUSE_WHEEL_DOWN:
            kind=webui::Scroll; delta=mouse_action==WINDOW_MOUSE_WHEEL_UP?120:-120; break;
        default: return false;
        }
        if (auto c=connection())
            gameui::send(int(x*c->pixelWidth()/1024.f),1+int(y*(c->pixelHeight()-1)/768.f),kind,delta);
        // Storage sends hover feedback to HTML, but native inventory controls own
        // clicks, scrolling and drag capture. Let the root continue hit testing.
        return it->second.screen!="storage";
    }
    return false;
}
}
bool CUIDialogWndEx::OnMouseAction(float x,float y,EUIMessages mouse_action)
{
    const auto it=gameui::documents.find(this);
    if (it!=gameui::documents.end() && it->second.screen!="storage" && gameui::mouse(this,x,y,mouse_action)) return true;
    return inherited::OnMouseAction(x,y,mouse_action);
}

void CUIDialogWndEx::Update()
{
	inherited::Update();
    const int action=gameui::consume(this);
    if (action && IsShown()) Dispatch(-7301,action);
}

#include "UIEditKeyBind.h"
#include "UIScrollView.h"
#include "AmberFields.h"
namespace gameui {
static CUIScrollView* keyList(CUIWindow* w)
{
    for (auto c:w->GetChildWndList()) {
        if (auto list=smart_cast<CUIScrollView*>(c)) return list;
        if (auto list=keyList(c)) return list;
    }
    return nullptr;
}
LPCSTR binding(CUIDialogWndEx* owner,CUIWindow* panel,int index,int dik)
{
    static xr_string result;
    result.clear();
    if (!panel || !panel->IsShown()) return "";
    auto list=keyList(panel);
    if (!list) return "";
    Fields data;
    int n=0;
    for(auto row:list->Items()) {
        auto st=row->ui_cast_static();
        if (!st) continue;
        data.add(st->TextItemControl()->GetText());
        int count=0;
        for(auto c:row->GetChildWndList()) if(auto k=smart_cast<CUIEditKeyBind*>(c)) {
            if (++n==index && dik>0 && dik<=MOUSE_3) {
                k->SetEditMode(true);
                if (dik>=MOUSE_1) k->OnMouseDown(dik);
                else k->OnKeyboardAction(dik,WINDOW_KEY_PRESSED);
                k->SetEditMode(false);
                return "";
            }
            data.add(k->AmberLabel());
            ++count;
        }
        while (count++<2) data.add("");
    }
    result=data.bytes;
    return result.c_str();
}
}
