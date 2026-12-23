#include "stdafx.h"
#include "UIPdaMsgListItem.h"
#include "xrUIXmlParser.h"
#include "UIXmlInit.h"

void CUIPdaMsgListItem::Draw()
{
    if (!UIIcon.IsShown() || GetHeight() <= 0) return;
    const u32 alpha = color_get_A(UIMsgText.GetTextColor());
    const float sy = 768.f / 900.f;
    const float sx = sy * UI().get_current_kx();
    backdrop.SetWndSize(Fvector2().set(412.f*sx, GetHeight()));
    backdrop.SetTextureColor(color_rgba(18,18,16,alpha));
    stripe.SetWndPos(Fvector2().set(0.f,12.f*sy));
    stripe.SetWndSize(Fvector2().set(2.f*sx, _max(0.f,GetHeight()-25.f*sy)));
    stripe.SetTextureColor(color_rgba(239,182,99,alpha));
    inherited::Draw();
}

CUIPdaMsgListItem::~CUIPdaMsgListItem() {
	if (news) {
		xr_delete(news);
	}
}

void CUIPdaMsgListItem::SetFont(CGameFont* pFont)
{
	UITimeText.SetFont(pFont);
	UICaptionText.SetFont(pFont);
	UIMsgText.SetFont(pFont);
}

GAME_NEWS_DATA* CUIPdaMsgListItem::addNews(GAME_NEWS_DATA* fromNews)
{
	if (news) {
		xr_delete(news);
	}
	news = xr_new<GAME_NEWS_DATA>(*fromNews);
	return news;
}

GAME_NEWS_DATA* CUIPdaMsgListItem::getNews()
{
	return news;
}

void CUIPdaMsgListItem::InitPdaMsgListItem(const Fvector2& size)
{
	inherited::SetWndSize(size);

	CUIXml uiXml;
	uiXml.Load(CONFIG_PATH, UI_PATH, "maingame_pda_msg.xml");

	CUIXmlInit xml_init;
	for (auto* rect : { &backdrop, &stripe })
    {
        AttachChild(rect);
        rect->InitTexture(rect == &backdrop ? "ui\\amber\\hud_feed" : "ui_inGame2_white_rect");
        rect->SetStretchTexture(true);
    }
    AttachChild(&UIIcon);
	xml_init.InitStatic(uiXml, "icon_static", 0, &UIIcon);
	UIIcon.SetCoverTexture(true);

	AttachChild(&UITimeText);
	xml_init.InitTextWnd(uiXml, "time_static", 0, &UITimeText);

	AttachChild(&UICaptionText);
	xml_init.InitTextWnd(uiXml, "caption_static", 0, &UICaptionText);

	AttachChild(&UIMsgText);
	xml_init.InitTextWnd(uiXml, "msg_static", 0, &UIMsgText);
}
