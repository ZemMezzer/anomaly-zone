#include "stdafx.h"
#include "uicursor.h"

#include "ui/UIStatic.h"
#include "UIGameCustom.h"
#include "ui/UIPdaWnd.h"
#include "ui/UIBtnHint.h"
#include "xrEngine/IInputReceiver.h"

#define C_DEFAULT	D3DCOLOR_XRGB(0xff,0xff,0xff)

CUICursor::CUICursor()
	: m_static(NULL), m_b_use_win_cursor(false)
{
	bVisible = false;
	vPrevPos.set(0.0f, 0.0f);
	vPos.set(0.f, 0.f);
	InitInternal();
	Device.seqRender.Add(this, -3/*2*/);
	Device.seqResolutionChanged.Add(this);
}

//--------------------------------------------------------------------
CUICursor::~CUICursor()
{
	xr_delete(m_pdaCursor);
	xr_delete(m_static);
	Device.seqRender.Remove(this);
	Device.seqResolutionChanged.Remove(this);
}

void CUICursor::OnScreenResolutionChanged()
{
	xr_delete(m_pdaCursor);
	xr_delete(m_static);
	InitInternal();
}

void CUICursor::InitInternal()
{
	m_static = xr_new<CUIStatic>();
	// The pointer artwork uses a 32-unit viewBox with its tip at (2, 2).
	const bool amber = FS.exist("$game_textures$", "ui\\amber\\cursor.dds");
	const float extent = amber ? 128.f : 40.f;
	const float height = amber ? 32.f * UI_BASE_HEIGHT / 900.f : 40.f;
	const float width = height * UI().get_current_kx();
	m_static->InitTextureEx(amber ? "ui\\amber\\cursor" : "ui\\ui_ani_cursor", "hud\\cursor");
	m_static->SetTextureRect(Frect().set(0.f, 0.f, extent, extent));
	m_static->SetWndSize(Fvector2().set(width, height));
	if (amber)
		m_static->SetTextureOffset(-width / 16.f, -height / 16.f);
	m_static->SetStretchTexture(true);

	// Keep the original pointer when using an older content pack.
	if (FS.exist("$game_textures$", "ui\\zos_cursor.dds"))
	{
		m_pdaCursor = xr_new<CUIStatic>();
		m_pdaCursor->InitTextureEx("ui\\zos_cursor", "hud\\cursor");
		m_pdaCursor->SetTextureRect(Frect().set(0.f, 0.f, 64.f, 64.f));
		m_pdaCursor->SetWndSize(Fvector2().set(22.f * UI().get_current_kx(), 22.f));
		m_pdaCursor->SetStretchTexture(true);
	}

	u32 screen_size_x = GetSystemMetrics(SM_CXSCREEN);
	u32 screen_size_y = GetSystemMetrics(SM_CYSCREEN);
	m_b_use_win_cursor = (screen_size_y >= Device.dwHeight && screen_size_x >= Device.dwWidth);
}

//--------------------------------------------------------------------
u32 last_render_frame = 0;

void CUICursor::OnRender()
{
	RENDER_SCOPE(ui_cursor);
	g_btnHint->OnRender();
	g_statHint->OnRender();

	if (!IsVisible()) return;
#ifdef DEBUG
	VERIFY(last_render_frame != Device.dwFrame);
	last_render_frame = Device.dwFrame;

	if(bDebug)
	{
	CGameFont* F		= UI().Font().pFontDI;
	F->SetAligment		(CGameFont::alCenter);
	F->SetHeightI		(0.02f);
	F->OutSetI			(0.f,-0.9f);
	F->SetColor			(0xffffffff);
	Fvector2			pt = GetCursorPosition();
	F->OutNext			("%f-%f",pt.x, pt.y);
	}
#endif

	u32 curFrame = Device.dwFrame;
	if (curFrame == last_render_frame)
		return;

	auto* gameUI = CurrentGameUI();
	auto* cursor = m_pdaCursor && gameUI && smart_cast<CUIPdaWnd*>(gameUI->TopInputReceiver())
		? m_pdaCursor : m_static;
	cursor->SetWndPos(vPos);
	cursor->Update();
	cursor->Draw();

	last_render_frame = curFrame;
}

Fvector2 CUICursor::GetCursorPosition()
{
	return vPos;
}

Fvector2 CUICursor::GetCursorPositionDelta()
{
	Fvector2 res_delta;

	res_delta.x = vPos.x - vPrevPos.x;
	res_delta.y = vPos.y - vPrevPos.y;
	return res_delta;
}

void CUICursor::UpdateCursorPosition(int _dx, int _dy)
{
	Fvector2 p;
	vPrevPos = vPos;
	if (m_b_use_win_cursor)
	{
		Ivector2 pti;
		IInputReceiver::IR_GetMousePosReal(pti);
		p.x = (float)pti.x;
		p.y = (float)pti.y;
		vPos.x = p.x * (UI_BASE_WIDTH / (float)Device.clientWidth);
		vPos.y = p.y * (UI_BASE_HEIGHT / (float)Device.clientHeight);
	}
	else
	{
		float sens = 1.0f;
		vPos.x += _dx * sens;
		vPos.y += _dy * sens;
	}
	clamp(vPos.x, 0.f, UI_BASE_WIDTH);
	clamp(vPos.y, 0.f, UI_BASE_HEIGHT);
}

void CUICursor::SetUICursorPosition(Fvector2 pos)
{
	vPos = pos;
	POINT p;
	p.x = iFloor(vPos.x / (UI_BASE_WIDTH / (float)Device.clientWidth));
	p.y = iFloor(vPos.y / (UI_BASE_HEIGHT / (float)Device.clientHeight));
	if (m_b_use_win_cursor)
		ClientToScreen(Device.m_hWnd, (LPPOINT)&p);
	SetCursorPos(p.x, p.y);
}
