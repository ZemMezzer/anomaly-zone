#include "stdafx.h"

#include "dxApplicationRender.h"
#include "../../WebUI/Channel.h"
namespace gameui {
    bool present(const char*,const xr_string&,bool);
    webui::Channel* connection();
}
#include "NomadsLoadingComposition.h"
#include "../../xrEngine/GameFont.h"

void draw_multiline_text(CGameFont* F, float fTargetWidth, LPCSTR pszText);

void dxApplicationRender::Copy(IApplicationRender& _in)
{
	*this = *(dxApplicationRender*)&_in;
}

void dxApplicationRender::LoadBegin()
{
	ll_hGeom.create(FVF::F_TL, RCache.Vertex.Buffer(), RCache.QuadIB);
#if defined(USE_DX11)
    loadingComposition.stop();
#endif
    startedAt=GetTickCount64();
    progress=0.f;
    sh_progress.create("hud\\default","ui\\nomads_load\\sky");
    scouts.create("hud\\default","ui\\nomads_load\\scouts");
    grass.create("hud\\default","ui\\nomads_load\\grass");
    foreground.create("hud\\default","ui\\nomads_load\\near");
    shade.create("hud\\default","ui\\nomads_load\\shade");
    mark.create("hud\\default","ui\\nomads_load\\logo");
    solid.create("hud\\default","ui\\nomads_load\\solid");

	//Discord
	discord_gameinfo.loadscreen = true;

	// demonized: handled in separate thread
	/*if (psDeviceFlags2.test(rsDiscord))
		updateDiscordPresence();*/
}

// End the independent window overlay even when no precache renderer was registered.
// The game keeps drawing the complete loading frame through precache and user input.
void dxApplicationRender::LoadEnd()
{
#if defined(USE_DX11)
    loadingComposition.stop();
#endif
}

void dxApplicationRender::destroy_loading_shaders()
{
#if defined(USE_DX11)
    loadingComposition.stop();
#endif
    sh_progress.destroy();
    scouts.destroy(); grass.destroy(); foreground.destroy();
    shade.destroy(); mark.destroy(); solid.destroy();

	//Discord
	discord_gameinfo.loadscreen = false;
	discord_gameinfo.ex_update = true;

	// demonized: handled in separate thread
	/*if (psDeviceFlags2.test(rsDiscord))
	{
		discord_gameinfo.ex_update = true;
		updateDiscordPresence();
	}*/
}

void dxApplicationRender::setLevelLogo(LPCSTR)
{
    // Nomads uses the same layered artwork on every map.
}

void dxApplicationRender::KillHW()
{
	ZeroMemory(&HW, sizeof(CHW));
}

extern ENGINE_API BOOL g_appLoaded;
extern bool use_reshade;
extern void render_reshade_effects();

void dxApplicationRender::load_draw_internal(CApplication& owner)
{
#if defined(USE_DX10) || defined(USE_DX11)
	//	TODO: DX10: remove this???
	RImplementation.rmNormal();
	RCache.set_RT(HW.pBaseRT);
	RCache.set_ZB(HW.pBaseZB);
#endif	//	USE_DX10

#if defined(USE_DX10) || defined(USE_DX11)
	FLOAT ColorRGBA[4] = {0.0f, 0.0f, 0.0f, 0.0f};
	HW.pContext->ClearRenderTargetView(RCache.get_RT(), ColorRGBA);
#else	//	USE_DX10
	CHK_DX(HW.pDevice->Clear(0,0,D3DCLEAR_TARGET,D3DCOLOR_ARGB(0,0,0,0),1,0));
#endif	//	USE_DX10

	if (use_reshade)
		render_reshade_effects();

	if (!sh_progress)
	{
		return;
	}

#if defined(USE_DX10) || defined(USE_DX11)
	//	TODO: DX10: remove this
	//	FLOAT ColorRGBA[4] = {0.0f, 0.0f, 1.0f, 0.0f};
	//	HW.pContext->ClearRenderTargetView( RCache.get_RT(), ColorRGBA);
	//	HW.pContext->ClearDepthStencilView( RCache.get_ZB(), D3D_CLEAR_DEPTH|D3D_CLEAR_STENCIL, 1.0f, 0);
#endif	//	USE_DX10

    const float w = float(Device.dwWidth), h = float(Device.dwHeight);
    float fraction = float(owner.load_stage) / _max(1, int(owner.max_load_stage));
    clamp(fraction,0.f,1.f);
    if (g_appLoaded) fraction = 1.f;
    progress = _max(progress,fraction);
#if defined(USE_DX11)
    if (!g_dedicated_server)
    {
        xr_string data=std::to_string(int(progress*100+0.5f)).c_str();
        for (const char* value : {static_cast<const char*>(owner.ls_header),static_cast<const char*>(owner.ls_tip)})
        {
            data+='\t';
            static const char hex[]="0123456789abcdef";
            for (auto p=reinterpret_cast<const unsigned char*>(value); p && *p; ++p) {
                data+=hex[*p>>4];
                data+=hex[*p&15];
            }
        }
        if (gameui::present("loading",data,false))
        {
            loadingComposition.stop();
            ref_shader page;
            page.create("hud\\default","$user$amber_ui");
            Frect dest,uv;
            dest.set(0,0,w,h);
            auto c=gameui::connection();
            uv.set(0,1,float(c->pixelWidth()),float(c->pixelHeight()));
            draw_face(page,dest,uv,Fvector2().set(uv.x2,uv.y2),0xffffffff,0xffffffff);
        }
        return;
    }
#endif
    const float scale = _min(w / 1600.f, h / 900.f);
    const float sw = _max(w, 1.57f*h), sh = _max(h, w*0.5625f);
    const float x = (w-sw)*0.5f, y = (h-sh)*0.5f;
#if defined(USE_DX11)
    if (!g_appLoaded) loadingComposition.begin(w,h,sw,sh,x,y,scale);
    else loadingComposition.stop();
#endif
    // Use the same period and easing when falling back to the game renderer.
    const float phase=float((GetTickCount64()-startedAt)%36000)/18000.f;
    const float t=phase<1.f ? phase : 2.f-phase;
    const float pan=w*(1.f-2.f*t*t*(3.f-2.f*t));
    auto quad = [&](ref_shader& shader, float left, float top, float width, float height, u32 color=0xffffffff)
    {
        Frect dest, uv;
        dest.set(left,top,left+width,top+height);
        uv.set(0,0,1,1);
        draw_face(shader,dest,uv,Fvector2().set(1,1),color,color);
    };
    // Keep a complete frame underneath for capture and the handoff to gameplay.
    quad(sh_progress,x-sw*0.01f+pan*0.0055f,y-sh*0.01f,sw*1.02f,sh*1.02f);
    const float groupH = 0.70f*h;
    quad(scouts,w*0.65f-groupH*0.75f+pan*0.0143f,h*0.24f,groupH*1.5f,groupH);
    quad(grass,-w*0.125f+pan*0.030f,h*0.4444f,w*1.25f,h*0.5556f);
    quad(foreground,-w*0.125f+pan*0.052f,0,w*1.25f,h);
    quad(shade,0,0,w,h);
    // The compositor fades out at 78% height. Finish the fallback image
    // slightly earlier so no stale grass can show through beneath the tip.
    Frect fadeRect, fadeUV;
    fadeRect.set(0, h*0.66f, w, h*0.77f);
    fadeUV.set(0,0,1,1);
    draw_face(solid,fadeRect,fadeUV,Fvector2().set(1,1),color_rgba(0,0,0,0),color_rgba(0,0,0,255));
    quad(solid,0,h*0.77f,w,h*0.23f+1.f,color_rgba(0,0,0,255));
    quad(mark,w*0.05f,h*0.07f,304*scale,139*scale);
    const u32 amber = color_rgba(232,180,101,255);
    const float pad = w*0.06f, lineY = h*0.94f, thick = _max(2.f,3*scale);
    quad(solid,pad,lineY,w-2*pad,thick,color_rgba(77,70,61,255));
    if (progress>0.f) quad(solid,pad,lineY,(w-2*pad)*progress,thick,amber);
    CGameFont* font=owner.pFontSystem;
    font->Clear();
    const float initialHeight = font->GetHeight();
    font->SetHeight(30.f * scale);
    font->SetColor(amber);
    font->SetAligment(CGameFont::alRight);
    font->Out(w-pad,lineY-49*scale,"%d%%",int(progress*100+0.5f));
    font->SetColor(color_rgba(240,232,217,255));
    font->Out(w-pad-100*scale,lineY-49*scale,"%s",owner.ls_header);
    if (owner.ls_tip[0])
    {
        font->SetAligment(CGameFont::alLeft);
        font->OutSet(pad,lineY-116*scale);
        draw_multiline_text(font,w*0.58f,owner.ls_tip);
    }
    font->OnRender();
    font->SetHeight(initialHeight);

}

void dxApplicationRender::draw_face(ref_shader& sh, Frect& coords, Frect& tex_coords, const Fvector2& tsz, u32 topColor, u32 bottomColor)
{
	u32 Offset;
	FVF::TL* pv = NULL;

	tex_coords.lt.x /= tsz.x;
	tex_coords.lt.y /= tsz.y;
	tex_coords.rb.x /= tsz.x;
	tex_coords.rb.y /= tsz.y;

	pv = (FVF::TL*)RCache.Vertex.Lock(4, ll_hGeom.stride(), Offset);
	pv->set(coords.lt.x, coords.rb.y, bottomColor, tex_coords.lt.x, tex_coords.rb.y);
	pv++;
	pv->set(coords.lt.x, coords.lt.y, topColor, tex_coords.lt.x, tex_coords.lt.y);
	pv++;
	pv->set(coords.rb.x, coords.rb.y, bottomColor, tex_coords.rb.x, tex_coords.rb.y);
	pv++;
	pv->set(coords.rb.x, coords.lt.y, topColor, tex_coords.rb.x, tex_coords.lt.y);
	pv++;
	RCache.Vertex.Unlock(4, ll_hGeom.stride());

	RCache.set_Shader(sh);
	RCache.set_Geometry(ll_hGeom);
	RCache.Render(D3DPT_TRIANGLELIST, Offset, 0, 4, 0, 2);
}

#define IsSpace(ch)       ((ch) == ' ' || (ch) == '\t' || (ch) == '\r' || (ch) == '\n' || (ch) == ',' || (ch) == '.' || (ch) == ':' || (ch) == '!')

void parse_word(LPCSTR str, CGameFont* font, float& length, LPCSTR& next_word)
{
	length = 0.0f;
	while (*str && !IsSpace(*str))
	{
		//		length  += font->GetCharTC(*str).z;
		length += font->SizeOf_(*str);
		++str;
	}
	next_word = (*str) ? str + 1 : str;
}

void draw_multiline_text(CGameFont* F, float fTargetWidth, LPCSTR pszText)
{
	if (!pszText || xr_strlen(pszText) == 0)
		return;

	if (F->IsMultibyte())
	{
		// CGameFont queues at most 1023 bytes per line. Keep UTF-8 characters intact.
		const auto out_line = [F](LPCSTR text, size_t length)
		{
			do
			{
				size_t count = _min(length, sizeof(string1024) - 1);
				if (count < length)
				{
					while (count > 1 && (static_cast<u8>(text[count]) & 0xc0) == 0x80)
						--count;
				}
				F->OutNext("%.*s", static_cast<int>(count), text);
				text += count;
				length -= count;
			} while (length);
		};

		u16 markers[MAX_MB_CHARS];
		LPCSTR begin = pszText;
		for (LPCSTR end = pszText; ; ++end)
		{
			const bool escaped_newline = end[0] == '\\' && end[1] == 'n';
			if (*end && *end != '\n' && *end != '\r' && !escaped_newline)
				continue;

			// Reuse the multibyte wrapping and kinsoku rules used by CUILines.
			const xr_string paragraph(begin, end - begin);
			const u16 count = F->SplitByWidth(markers, MAX_MB_CHARS, fTargetWidth, paragraph.c_str());
			size_t from = 0;
			for (u16 i = 0; i < count; ++i)
			{
				out_line(paragraph.c_str() + from, markers[i] - from);
				from = markers[i];
			}
			out_line(paragraph.c_str() + from, paragraph.size() - from);

			if (!*end)
				break;
			if (escaped_newline || (*end == '\r' && end[1] == '\n'))
				++end;
			begin = end + 1;
		}
		return;
	}

	LPCSTR ch = pszText;
	float curr_word_len = 0.0f;
	LPCSTR next_word = NULL;

	float curr_len = 0.0f;
	string512 buff;
	buff[0] = 0;
	while (*ch)
	{
		parse_word(ch, F, curr_word_len, next_word);
		if (curr_len + curr_word_len > fTargetWidth)
		{
			F->OutNext("%s",buff);
			curr_len = 0.0f;
			buff[0] = 0;
		}
		else
		{
			curr_len += curr_word_len;
			strncpy_s(buff + xr_strlen(buff), sizeof(buff) - xr_strlen(buff), ch, next_word - ch);
			ch = next_word;
		}
		if (0 == *next_word) //end of text
		{
			strncpy_s(buff + xr_strlen(buff), sizeof(buff) - xr_strlen(buff), ch, next_word - ch);
			F->OutNext("%s",buff);
			break;
		}
	}
}
