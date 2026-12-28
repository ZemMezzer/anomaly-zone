#include "stdafx.h"

#include "UIMessageBox.h"
#include "UIMessageBoxEx.h"
#include "UICustomEdit.h"
#include "../UIDialogHolder.h"
#include <dinput.h>
#include "UI3tButton.h"
#include "UIEditBox.h"
#include "UICheckButton.h"
#include "AmberFields.h"
#include "../string_table.h"
namespace gameui {bool key(int,bool);}

CUIMessageBoxEx::CUIMessageBoxEx()
{
	m_pMessageBox = xr_new<CUIMessageBox>();
	m_pMessageBox->SetWindowName("msg_box");
	//	m_pMessageBox->SetAutoDelete(true);
	AttachChild(m_pMessageBox);
}

CUIMessageBoxEx::~CUIMessageBoxEx()
{
	gameui::forget(this);
    xr_delete(m_pMessageBox);
}

void CUIMessageBoxEx::InitMessageBox(LPCSTR xml_template)
{
	//CUIDialogWnd::SetWndRect(Frect().set(0.0f,0.0f,1024.0f,768.0f));
	gameui::forget(this);
    m_pMessageBox->InitMessageBox(xml_template);
    const char* title = strstr(xml_template,"change_level")?"level":
        strstr(xml_template,"direct_ip")?"direct":strstr(xml_template,"password")?"password":
        strstr(xml_template,"send_money")?"money":strstr(xml_template,"connecting")?"connection":
        strstr(xml_template,"error")?"error":m_pMessageBox->m_UIButtonNo?"confirm":"notice";
    xr_string id="nomads_box_";
    id+=title;
    amberTitle=CStringTable().translate(id.c_str());

	SetWndPos(m_pMessageBox->GetWndPos());
	SetWndSize(m_pMessageBox->GetWndSize());
	m_pMessageBox->SetWndPos(Fvector2().set(0, 0));

	AddCallback(m_pMessageBox, MESSAGE_BOX_YES_CLICKED,
	            CUIWndCallback::void_function(this, &CUIMessageBoxEx::OnOKClicked));
	CUIMessageBox::E_MESSAGEBOX_STYLE style = m_pMessageBox->GetBoxStyle();
	if (style == CUIMessageBox::MESSAGEBOX_YES_NO || style == CUIMessageBox::MESSAGEBOX_QUIT_WINDOWS || style ==
		CUIMessageBox::MESSAGEBOX_QUIT_GAME)
		AddCallback(m_pMessageBox, MESSAGE_BOX_NO_CLICKED,
		            CUIWndCallback::void_function(this, &CUIMessageBoxEx::OnNOClicked));
}

void CUIMessageBoxEx::OnOKClicked(CUIWindow* w, void* d)
{
	if (!func_on_ok.empty())
	{
		func_on_ok(w, d);
	}
}

void CUIMessageBoxEx::OnNOClicked(CUIWindow* w, void* d)
{
	if (!func_on_no.empty())
	{
		func_on_no(w, d);
	}
}

void CUIMessageBoxEx::SetText(LPCSTR text)
{
	m_pMessageBox->SetText(text);
}

LPCSTR CUIMessageBoxEx::GetText()
{
	return m_pMessageBox->GetText();
}

void CUIMessageBoxEx::SendMessage(CUIWindow* pWnd, s16 msg, void* pData /* = NULL */)
{
	CUIWndCallback::OnEvent(pWnd, msg, pData);
	if (pWnd == m_pMessageBox)
	{
		switch (msg)
		{
		case MESSAGE_BOX_OK_CLICKED:
		case MESSAGE_BOX_YES_CLICKED:
		case MESSAGE_BOX_NO_CLICKED:
		case MESSAGE_BOX_CANCEL_CLICKED:
		case MESSAGE_BOX_QUIT_WIN_CLICKED:
		case MESSAGE_BOX_QUIT_GAME_CLICKED:
			HideDialog();
		default:
			break;
		}

		if (GetMessageTarget())
			GetMessageTarget()->SendMessage(this, msg, pData);
	}
}

LPCSTR CUIMessageBoxEx::GetHost()
{
	return m_pMessageBox->GetHost();
}

void CUIMessageBoxEx::SetHost(LPCSTR text)
{
	m_pMessageBox->SetHost(text);
}

LPCSTR CUIMessageBoxEx::GetPassword()
{
	return m_pMessageBox->GetPassword();
}

bool CUIMessageBoxEx::GetRemember()
{
	return m_pMessageBox->GetRemember();
}

void CUIMessageBoxEx::SetRemember(bool value)
{
	m_pMessageBox->SetRemember(value);
}

bool CUIMessageBoxEx::OnKeyboardAction(int dik, EUIMessages keyboard_action)
{
	if ((keyboard_action==WINDOW_KEY_PRESSED || keyboard_action==WINDOW_KEY_RELEASED) &&
        gameui::key(dik,keyboard_action==WINDOW_KEY_PRESSED)) return true;
    if (keyboard_action == WINDOW_KEY_PRESSED)
    {
		if (dik == DIK_ESCAPE && m_pMessageBox->Dismiss())
			return true;

		// Ahead of the focused host field, whose Esc would clear the prefilled text instead.
		if (dik == DIK_ESCAPE && m_pMessageBox->GetBoxStyle() == CUIMessageBox::MESSAGEBOX_DIRECT_IP)
		{
			SendMessage(m_pMessageBox, MESSAGE_BOX_NO_CLICKED);
			return true;
		}

		CUICustomEdit* edit = smart_cast<CUICustomEdit*>(GetKeyboardFocus());
		const bool typing = edit && edit->HasInputFocus();
		if (dik == DIK_NUMPADENTER || dik == DIK_RETURN || (dik == DIK_SPACE && !typing))
		{
			m_pMessageBox->OnYesOk();
			return true;
		}
	}
	return CUIDialogWnd::OnKeyboardAction(dik, keyboard_action);
}

void CUIMessageBoxEx::SetTextEditURL(LPCSTR text)
{
	m_pMessageBox->SetTextEditURL(text);
}

LPCSTR CUIMessageBoxEx::GetTextEditURL()
{
	return m_pMessageBox->GetTextEditURL();
}

void CUIMessageBoxEx::Draw()
{
    gameui::document(this);
}

void CUIMessageBoxEx::Update()
{
    CUIDialogWnd::Update();
    if (!IsShown()) return;
    auto b=m_pMessageBox;
    const int action=gameui::consume(this);
    CUI3tButton* buttons[]={b->m_UIButtonClose,b->m_UIButtonYesOk,b->m_UIButtonNo,b->m_UIButtonCancel,b->m_UIButtonCopy};
    if(action==2) {
        // Flush the focused input in the same command as confirmation.
        const char* value=gameui::value(this);
        CUIEditBox* edits[]={b->m_UIEditHost,b->m_UIEditPass,b->m_UIEditUserPass,b->m_UIEditURL};
        if(value && value[0]>='0' && value[0]<='3' && value[1]=='=' && edits[value[0]-'0'])
            edits[value[0]-'0']->SetText(value+2);
    }
    if(action>=1 && action<=5) {
        auto button=buttons[action-1];
        if (button && button->IsEnabled() && button->IsShown()) {
            b->SendMessage(button,BUTTON_CLICKED,nullptr);
            return;
        }
    }
    gameui::Fields data;
    data.add(amberTitle.c_str());
    data.add(b->m_UIStaticText?b->GetText():"");
    for(auto button:buttons) data.add(button && button->IsShown() && button->IsEnabled()?button->TextItemControl()->GetText():"");
    if (action==6 && b->m_UICheckRemember) SetRemember(!GetRemember());
    data.add(b->m_UICheckRemember && b->m_UIStaticRemember?b->m_UIStaticRemember->GetText():"");
    data.add(b->m_UICheckRemember && GetRemember()?"1":"0");
    CUIEditBox* fields[]={b->m_UIEditHost,b->m_UIEditPass,b->m_UIEditUserPass,b->m_UIEditURL};
    CUITextWnd* captions[]={b->m_UIStaticHost,b->m_UIStaticPass,b->m_UIStaticUserPass,nullptr};
    for (int i=0;i<4;++i) {
        auto field=fields[i];
        if(!field || !field->IsShown() || field->GetHeight()<=0) continue;
        if (action==10+i) {field->SetText(gameui::value(this));return;}
        data.add(i==0?"10":i==1?"11":i==2?"12":"13");
        data.add(captions[i]?captions[i]->GetText():"");
        data.add(i==1 || i==2?"":field->GetText());
    }
    gameui::publish(this,"notice",data.bytes.c_str());
}
