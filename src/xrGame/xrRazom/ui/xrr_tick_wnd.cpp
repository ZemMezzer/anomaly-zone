#include "stdafx.h"
#include "pch_script.h"

#include "ui/UIWindow.h"
#include "ui/UITextureMaster.h"
#include "../core/xrr_lua_call.h"
#include "../sync/xrr_voice.h"
#include "ai_space.h"

namespace gameui { bool submit(const char*, const xr_string&); }
#include "script_engine.h"

// XrrTickWnd: a HUD-render-list parent whose children update in C++ every frame
// and which calls one Lua function at most every period. A CUIScriptWnd subclass
// would pay a Lua Update call each frame instead (CWrapperBase, ui/uiscriptwnd_script.h).

namespace {

class CXrrTickWnd : public CUIWindow
{
    using inherited = CUIWindow;

    shared_str m_tick_fn;   // "module.function", resolved on each tick
    u32 m_period_ms;
    u32 m_next_ms = 0;

public:
    CXrrTickWnd(u32 period_ms, pcstr tick_fn) : m_tick_fn(tick_fn), m_period_ms(period_ms) {}

    // HUD data has no interactive controls or dialog token.
    xr_string hud;
    bool amber = false;

    void AmberPage(pcstr name, pcstr data)
    {
        amber = true;
        hud.clear();
        if (name && !strcmp(name, "hud") && data && strlen(data) < 32768)
        {
            hud = "page\t0\t";
            hud += data;
        }
    }

    pcstr IconRegion(pcstr name)
    {
        auto icon = CUITextureMaster::FindItem(name);
        if (!icon.file.size()) return "";
        const char* path = icon.file.c_str();
        const char* slash = strrchr(path, '\\');
        const auto& r = icon.rect;
        sprintf_s(region, "%s,%d,%d,%d,%d", slash ? slash + 1 : path, int(2*r.left), int(2*r.top),
            int(2*r.width()), int(2*r.height()));
        return region;
    }
    char region[320] = {};

    int VoiceState(pcstr peer)
    {
        return peer && *peer ? int(xrr_voice_talk_state(xrr_str_to_u64(peer))) : int(xrr_voice_mic_state());
    }

    void Draw() override
    {
        if (!amber) inherited::Draw();
        else if (!hud.empty()) gameui::submit("hud", hud);
    }

    void Update() override
    {
        inherited::Update();
        if (Device.dwTimeGlobal < m_next_ms) return;
        m_next_ms = Device.dwTimeGlobal + m_period_ms;

        ::luabind::functor<void> fn;
        if (ai().script_engine().functor(m_tick_fn.c_str(), fn))
            fn();
    }
};

} // namespace

void xrr_tick_wnd_script_register(lua_State* L)
{
    using namespace luabind;
    module(L)
    [
        class_<CXrrTickWnd, CUIWindow>("XrrTickWnd")
            .def(constructor<u32, pcstr>())
            .def("AmberPage", &CXrrTickWnd::AmberPage)
            .def("IconRegion", &CXrrTickWnd::IconRegion)
            .def("VoiceState", &CXrrTickWnd::VoiceState)
    ];
}
