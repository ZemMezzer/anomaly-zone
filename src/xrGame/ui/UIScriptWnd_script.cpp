#include "pch_script.h"

//UI-controls
#include "UIScriptWnd.h"
#include "UIButton.h"
#include "UIMessageBox.h"
#include "UIPropertiesBox.h"
#include "UICheckButton.h"
#include "UIRadioButton.h"
#include "UIStatic.h"
#include "UIEditBox.h"
#include "UIFrameWindow.h"
#include "UIFrameLineWnd.h"
#include "UIProgressBar.h"
#include "UITabControl.h"

#include "uiscriptwnd_script.h"

namespace gameui { LPCSTR icon(CUIDialogWndEx*,CUIStatic*); LPCSTR input(CUIDialogWndEx*); LPCSTR binding(CUIDialogWndEx*,CUIWindow*,int,int); void publishScript(CUIDialogWndEx*,LPCSTR,LPCSTR); }
using namespace luabind;

extern export_class script_register_ui_window1(export_class &&);
extern export_class script_register_ui_window2(export_class &&);

#pragma optimize("s",on)
void CUIDialogWndEx::script_register(lua_State* L)
{
	export_class instance("CUIScriptWnd");

	module(L)
	[
		script_register_ui_window2(
			script_register_ui_window1(
				std::move(instance)
			)
		)
		.def("AmberIcon",&gameui::icon)
        .def("AmberText", &gameui::input)
        .def("AmberPage", &gameui::publishScript)
        .def("AmberBindings",&gameui::binding)
        .def("Load", &BaseType::Load)
	];
}

export_class script_register_ui_window1(export_class &&instance)
{
	return std::move(instance)
		.def(constructor<>())

		.def("AddCallback",
		     (void(BaseType::*)(LPCSTR, s16, const ::luabind::functor<void>&, const ::luabind::object&))&BaseType::
		     AddCallback)

		.def("Register", (void (BaseType::*)(CUIWindow*, LPCSTR))&BaseType::Register);
}
