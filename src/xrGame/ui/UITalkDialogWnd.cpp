#include "stdafx.h"
#include "UITalkDialogWnd.h"
#include "../xrRazom/sync/xrr_news_i18n.h"

#include "xrUIXmlParser.h"
#include "UIXmlInit.h"
#include "UIScrollView.h"
#include "UI3tButton.h"
#include "UITalkWnd.h"
#include "UIInventoryUtilities.h"
#include "UIBtnHint.h"

#include "../game_news.h"
#include "../level.h"
#include "../actor.h"
#include "../alife_registry_wrappers.h"
#include "dinput.h"

#define				TALK_XML				"talk.xml"

CUITalkDialogWnd::CUITalkDialogWnd()
	: m_pNameTextFont(NULL)
{
	m_ClickedQuestionID = "";
	mechanic_mode = false;
}

CUITalkDialogWnd::~CUITalkDialogWnd()
{
	xr_delete(m_uiXml);
}

void CUITalkDialogWnd::InitTalkDialogWnd()
{
	m_uiXml = xr_new<CUIXml>();
	const bool amber = FS.exist("$game_config$", "ui\\ui_nomads_talk.xml");
	m_uiXml->Load(CONFIG_PATH, UI_PATH, amber ? "ui_nomads_talk.xml" : TALK_XML);

	CUIXmlInit::InitWindow(*m_uiXml, "main", 0, this);

	if (amber)
	{
		CUIXml controls;
		controls.Load(CONFIG_PATH, UI_PATH, "ui_nomads_amber.xml");
		UICharacterInfoRight.InitCharacterInfo(m_uiXml, "partner");
		AttachChild(&UICharacterInfoRight);

		auto* title = xr_new<CUITextWnd>();
		title->SetAutoDelete(true);
		CUIXmlInit::InitTextWnd(controls, "title", 0, title);
		CUIXmlInit::InitWindow(*m_uiXml, "title", 0, title);
		title->SetTextColor(color_argb(255, 241, 233, 216));
		title->SetTextST("nomads_talk_title");
		AttachChild(title);

		m_finishBackground = xr_new<CUIStatic>();
		m_finishBackground->SetAutoDelete(true);
		CUIXmlInit::InitStatic(controls, "fill", 0, m_finishBackground);
		CUIXmlInit::InitWindow(*m_uiXml, "finish", 0, m_finishBackground);
		m_finishBackground->SetTextureColor(color_argb(255, 224, 170, 97));
		AttachChild(m_finishBackground);

		auto exitButton = [&](LPCSTR style, LPCSTR rect, LPCSTR text)
		{
			auto* button = xr_new<CUI3tButton>();
			button->SetAutoDelete(true);
			CUIXmlInit::Init3tButton(controls, style, 0, button);
			CUIXmlInit::InitWindow(*m_uiXml, rect, 0, button);
			button->TextItemControl()->SetTextST(text);
			AttachChild(button);
			Register(button);
			AddCallback(button, BUTTON_CLICKED, CUIWndCallback::void_function(this, &CUITalkDialogWnd::OnExitClicked));
			return button;
		};
		m_finish = exitButton("primary", "finish", "nomads_talk_end");
		m_close = exitButton("arrow", "close", "x");
	}

	UIAnswersList = xr_new<CUIScrollView>();
	UIAnswersList->SetAutoDelete(true);

	AttachChild(UIAnswersList);
	CUIXmlInit::InitScrollView(*m_uiXml, "answers_list", 0, UIAnswersList);
	UIAnswersList->SetWindowName("---UIAnswersList");

	//Вопросы
	UIQuestionsList = xr_new<CUIScrollView>();
	UIQuestionsList->SetAutoDelete(true);

	AttachChild(UIQuestionsList);
	CUIXmlInit::InitScrollView(*m_uiXml, "questions_list", 0, UIQuestionsList);
	UIQuestionsList->SetWindowName("---UIQuestionsList");

	//кнопка перехода в режим торговли
	AttachChild(&UIToTradeButton);
	CUIXmlInit::Init3tButton(*m_uiXml, "button", 0, &UIToTradeButton);

	// шрифт для индикации имени персонажа в окне разговора
	CUIXmlInit::InitFont(*m_uiXml, "font", 0, m_iNameTextColor, m_pNameTextFont);

	CGameFont* pFont = NULL;
	CUIXmlInit::InitFont(*m_uiXml, "font", 1, m_uOurReplicsColor, pFont);

	SetWindowName("----CUITalkDialogWnd");

	Register(&UIToTradeButton);
	AddCallbackStr("question_item", LIST_ITEM_CLICKED,
	               CUIWndCallback::void_function(this, &CUITalkDialogWnd::OnQuestionClicked));
	AddCallback(&UIToTradeButton, BUTTON_CLICKED,
	            CUIWndCallback::void_function(this, &CUITalkDialogWnd::OnTradeClicked));

}

void CUITalkDialogWnd::Show()
{
	InventoryUtilities::SendInfoToActor("ui_talk_show");
	InventoryUtilities::SendInfoToLuaScripts("ui_talk_show");
	inherited::Show(true);
	inherited::Enable(true);

	ResetAll();
}

void CUITalkDialogWnd::Hide()
{
	InventoryUtilities::SendInfoToActor("ui_talk_hide");
	InventoryUtilities::SendInfoToLuaScripts("ui_talk_hide");
	inherited::Show(false);
	inherited::Enable(false);
	g_btnHint->Discard();
}

void CUITalkDialogWnd::OnQuestionClicked(CUIWindow* w, void*)
{
	m_ClickedQuestionID = ((CUIQuestionItem*)w)->m_s_value;
	GetMessageTarget()->SendMessage(this, TALK_DIALOG_QUESTION_CLICKED);
}

void CUITalkDialogWnd::OnExitClicked(CUIWindow* w, void*)
{
	if (!m_finish || !m_finish->IsShown()) return;
	if (m_farewell.size())
	{
		m_ClickedQuestionID = m_farewell;
		GetMessageTarget()->SendMessage(this, TALK_DIALOG_QUESTION_CLICKED);
	}
	else
		m_pParent->StopTalk();
}

void CUITalkDialogWnd::OnTradeClicked(CUIWindow* w, void*)
{
	if (mechanic_mode)
	{
		GetTop()->SendMessage(this, TALK_DIALOG_UPGRADE_BUTTON_CLICKED);
	}
	else
	{
		GetTop()->SendMessage(this, TALK_DIALOG_TRADE_BUTTON_CLICKED);
	}
}

void CUITalkDialogWnd::OnUpgradeClicked(CUIWindow* w, void*)
{
	GetTop()->SendMessage(this, TALK_DIALOG_UPGRADE_BUTTON_CLICKED);
}

void CUITalkDialogWnd::SetTradeMode()
{
	OnTradeClicked(&UIToTradeButton, 0);
}

//пересылаем сообщение родительскому окну для обработки
//и фильтруем если оно пришло от нашего дочернего окна
void CUITalkDialogWnd::SendMessage(CUIWindow* pWnd, s16 msg, void* pData)
{
	CUIWndCallback::OnEvent(pWnd, msg, pData);
}

void CUITalkDialogWnd::ClearAll()
{
	UIAnswersList->Clear();
	ClearQuestions();
}

void CUITalkDialogWnd::ClearQuestions()
{
	UIQuestionsList->Clear();
	m_farewell = nullptr;
	if (m_finish)
	{
		m_finish->SetAccelerator(0, 0);
		m_finish->SetAccelerator(-1, 2);
		m_finish->SetAccelerator(-1, 3);
	}
}

void CUITalkDialogWnd::AddQuestion(LPCSTR str, LPCSTR value, int number, bool b_finalizer)
{
	// Keep the actual dialogue action and its shortcuts, even when free exit is disabled.
	if (m_finish && !m_farewell.size() && (!xr_strcmp(value, "actor_break_dialog") ||
		!xr_strcmp(str, *CStringTable().translate("nomads_talk_end"))))
	{
		m_farewell = value;
		if (number >= 0 && number < 10) m_finish->SetAccelerator(DIK_ESCAPE + number + 1, 0);
		m_finish->SetAccelerator(kQUIT, 2);
		m_finish->SetAccelerator(kUSE, 3);
		return;
	}
	CUIQuestionItem* itm = xr_new<CUIQuestionItem>(m_uiXml, "question_item");
	itm->Init(value, str);
	++number; //zero-based index
	if (number <= 10)
	{
		string16 buff;
		xr_sprintf(buff, "%d.", (number == 10) ? 0 : number);
		itm->m_num_text->SetText(buff);
		itm->m_text->SetAccelerator(DIK_ESCAPE + number, 0);
	}
	if (b_finalizer)
	{
		itm->m_text->SetAccelerator(kQUIT, 2);
		itm->m_text->SetAccelerator(kUSE, 3);
	}

	itm->SetWindowName("question_item");
	UIQuestionsList->AddWindow(itm, true);
	Register(itm);
}

// Keep the save layout intact. Both sides carry the partner's identity so
// a player opening a conversation cannot end up in the previous thread.
static void record_talk(GAME_NEWS_DATA& entry, bool actorLine)
{
	auto* actor = Actor();
	if (auto* partner = actor->GetTalkPartner())
	{
		string64 prefix;
		xr_sprintf(prefix, "@az1:%u:%c:", unsigned(partner->object_id()), actorLine ? 'p' : 'n');
		xr_string caption(prefix);
		caption += XrrNewsI18n::name_key(partner->Name());
		caption += '\x1f';
		if (entry.news_caption.size())
			caption += actorLine ? entry.news_caption.c_str() : XrrNewsI18n::name_key(entry.news_caption.c_str());
		LPCSTR partnerIcon = partner->IconName();
		entry.news_caption = caption.c_str();
		if (partnerIcon && *partnerIcon)
			entry.texture_name = partnerIcon;
	}
	actor->game_news_registry->registry().objects().push_back(entry);
}

void CUITalkDialogWnd::AddAnswer(LPCSTR SpeakerName, LPCSTR str, bool bActor)
{
	CUIAnswerItem* itm = xr_new<CUIAnswerItem>(m_uiXml, bActor ? "actor_answer_item" : "other_answer_item");
	itm->Init(str, SpeakerName);
	UIAnswersList->AddWindow(itm, true);
	UIAnswersList->ScrollToEnd();

	GAME_NEWS_DATA news_data;
	news_data.news_caption = SpeakerName;

	news_data.news_text = XrrNewsI18n::text_key(str);

	news_data.m_type = GAME_NEWS_DATA::eTalk;
	CUICharacterInfo& ci = bActor ? UICharacterInfoLeft : UICharacterInfoRight;

	news_data.texture_name = ci.IconName();
	news_data.receive_time = Level().GetGameTime();

	record_talk(news_data, bActor);
}

void CUITalkDialogWnd::AddIconedAnswer(LPCSTR caption, LPCSTR text, LPCSTR texture_name, LPCSTR templ_name)
{
	CUIAnswerItemIconed* itm = xr_new<CUIAnswerItemIconed>(m_uiXml, templ_name);
	itm->Init(text, caption, texture_name);
	UIAnswersList->AddWindow(itm, true);
	UIAnswersList->ScrollToEnd();

	GAME_NEWS_DATA news_data;
	news_data.news_caption = caption;
	news_data.news_text._set(XrrNewsI18n::text_key(text));

	news_data.m_type = GAME_NEWS_DATA::eTalk;
	news_data.texture_name = texture_name;
	news_data.receive_time = Level().GetGameTime();

	record_talk(news_data, false);
}

void CUITalkDialogWnd::SetOsoznanieMode(bool b)
{
	//	UIOurIcon.Show		(!b);
	//	UIOthersIcon.Show	(!b);

	UIAnswersList->Show(!b);
	//	UIDialogFrameTop.Show (!b);

	UIToTradeButton.Show(!b);
	if (mechanic_mode)
	{
		UIToTradeButton.m_hint_text = "ui_st_upgrade_hint";
		UIToTradeButton.TextItemControl()->SetTextST("ui_st_upgrade");
	}
	else
	{
		UIToTradeButton.m_hint_text = "ui_st_trade_hint";
		UIToTradeButton.TextItemControl()->SetTextST("ui_st_trade");
	}
}

void CUITalkDialogWnd::UpdateButtonsLayout(bool b_disable_break, bool trade_enabled)
{
	UIToTradeButton.Show(trade_enabled);
	if (m_finish)
	{
		m_finish->Show(m_farewell.size() || !b_disable_break);
		m_close->Show(m_farewell.size() || !b_disable_break);
		m_finishBackground->Show(m_farewell.size() || !b_disable_break);
	}
}

void CUIQuestionItem::SendMessage(CUIWindow* pWnd, s16 msg, void* pData)
{
	CUIWndCallback::OnEvent(pWnd, msg, pData);
}

CUIQuestionItem::CUIQuestionItem(CUIXml* xml_doc, LPCSTR path)
{
	m_text = xr_new<CUI3tButton>();
	m_text->SetAutoDelete(true);

	string512 str;
	CUIXmlInit xml_init;

	xr_strcpy(str, path);
	xml_init.InitWindow(*xml_doc, str, 0, this);
	AttachChild(m_text);

	m_min_height = xml_doc->ReadAttribFlt(path, 0, "min_height", 15.0f);

	strconcat(sizeof(str), str, path, ":content_text");
	xml_init.Init3tButton(*xml_doc, str, 0, m_text);

	Register(m_text);
	AddCallback(m_text, BUTTON_CLICKED, CUIWndCallback::void_function(this, &CUIQuestionItem::OnTextClicked));

	m_num_text = xr_new<CUITextWnd>();
	m_num_text->SetAutoDelete(true);
	AttachChild(m_num_text);
	strconcat(sizeof(str), str, path, ":num_text");
	xml_init.InitTextWnd(*xml_doc, str, 0, m_num_text);
}

void CUIQuestionItem::Init(LPCSTR val, LPCSTR text)
{
	m_s_value = val;
	m_text->TextItemControl()->SetText(text);
	m_text->AdjustHeightToText();
	if (auto* bg = FindChild("auto_static_0"))
	{
		m_text->SetHeight(_max(m_min_height, m_text->GetHeight() + 12.f));
		bg->SetHeight(m_text->GetHeight());
		SetHeight(m_text->GetHeight() + 4.f);
	}
	else
		SetHeight(_max(m_min_height, m_text->GetWndPos().y + m_text->GetHeight()));
}

void CUIQuestionItem::OnTextClicked(CUIWindow* w, void*)
{
	GetMessageTarget()->SendMessage(this, LIST_ITEM_CLICKED, (void*)this);
}

CUIAnswerItem::CUIAnswerItem(CUIXml* xml_doc, LPCSTR path)
{
	m_text = xr_new<CUITextWnd>();
	m_text->SetAutoDelete(true);
	m_name = xr_new<CUITextWnd>();
	m_name->SetAutoDelete(true);

	AttachChild(m_name);

	string512 str;
	CUIXmlInit xml_init;

	xr_strcpy(str, path);
	xml_init.InitWindow(*xml_doc, str, 0, this);
	AttachChild(m_text);

	m_min_height = xml_doc->ReadAttribFlt(path, 0, "min_height", 15.0f);
	m_bottom_footer = xml_doc->ReadAttribFlt(path, 0, "bottom_footer", 0.0f);
	strconcat(sizeof(str), str, path, ":content_text");
	xml_init.InitTextWnd(*xml_doc, str, 0, m_text);

	strconcat(sizeof(str), str, path, ":name_caption");
	xml_init.InitTextWnd(*xml_doc, str, 0, m_name);
	SetAutoDelete(true);
}

void CUIAnswerItem::Init(LPCSTR text, LPCSTR name)
{
	m_name->SetText(name);
	m_text->SetText(text);
	m_text->AdjustHeightToText();
	float new_h = _max(m_min_height, m_text->GetWndPos().y + m_text->GetHeight());
	if (auto* stripe = FindChild("auto_static_0")) stripe->SetHeight(new_h);
	new_h += m_bottom_footer;
	SetHeight(new_h);
}

CUIAnswerItemIconed::CUIAnswerItemIconed(CUIXml* xml_doc, LPCSTR path)
	: CUIAnswerItem(xml_doc, path)
{
	m_icon = xr_new<CUIStatic>();
	m_icon->SetAutoDelete(true);
	AttachChild(m_icon);

	string512 str;
	CUIXmlInit xml_init;

	strconcat(sizeof(str), str, path, ":msg_icon");
	xml_init.InitStatic(*xml_doc, str, 0, m_icon);
}

void CUIAnswerItemIconed::Init(LPCSTR text, LPCSTR name, LPCSTR texture_name)
{
	xr_string res;
	res += name;
	res += "\\n %c[250,255,232,208]";
	res += text;

	inherited::Init(res.c_str(), "");
	m_icon->InitTexture(texture_name);
	m_icon->TextureOn();
	m_icon->SetStretchTexture(true);
}

#include "AmberFields.h"
void CUITalkDialogWnd::AmberConversation()
{
    if (!IsShown()) return;
    const int action=gameui::consume(m_pParent);
    if (action==1 && m_finish && m_finish->IsShown()) { OnExitClicked(nullptr,nullptr); return; }
    if (action==2 && UIToTradeButton.IsShown() && UIToTradeButton.IsEnabled()) { SetTradeMode(); return; }
    gameui::Fields data;
    data.add(*CStringTable().translate("nomads_talk_title"));
    data.add(UICharacterInfoRight.IconName().c_str());
    data.add(UICharacterInfoRight.UIName().TextItemControl()->GetText());
    data.add(UICharacterInfoRight.UICommunity().TextItemControl()->GetText());
    data.add(m_finish && m_finish->IsShown()?m_finish->TextItemControl()->GetText():"");
    data.add(UIToTradeButton.IsShown() && UIToTradeButton.IsEnabled()?UIToTradeButton.TextItemControl()->GetText():"");
    if(UIAnswersList->IsShown()) for(auto w:UIAnswersList->Items()) {
        auto a=smart_cast<CUIAnswerItem*>(w);
        if(!a) continue;
        data.add(a->m_name->GetText());data.add(a->m_text->GetText());
        auto icon=smart_cast<CUIAnswerItemIconed*>(a);
        data.add(icon && icon->m_icon?icon->m_icon->m_TextureName.c_str():"");
        data.add(a->m_name->GetTextColor()==m_uOurReplicsColor?"1":"0");
    }
    data.add("@questions");
    int id=10;
    for(auto w:UIQuestionsList->Items()) {
        auto q=smart_cast<CUIQuestionItem*>(w);
        if(!q || !q->IsShown()) continue;
        if (id++==action && q->m_text->IsEnabled()) {OnQuestionClicked(q,nullptr);return;}
        data.add(q->m_num_text->GetText());
        data.add(q->m_text->TextItemControl()->GetText());
        data.add(q->m_text->IsEnabled()?"1":"0");
    }
    gameui::publish(m_pParent,"conversation",data.bytes.c_str());
}
