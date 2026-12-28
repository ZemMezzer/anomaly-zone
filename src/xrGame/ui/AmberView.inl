// One visible document is composed per frame. The top dialog supersedes the HUD.
#include "../../WebUI/Channel.h"
namespace gameui {
bool present(const char*,const xr_string&,bool);
webui::Channel* connection();
void hide();
static u32 lastFrame=u32(-1);
static unsigned depth=0;
static xr_string batchKey,batchRows;
static void compose(const char* key,const xr_string& rows)
{
    const bool resume=Device.dwFrame-lastFrame>2;
    lastFrame=Device.dwFrame;
    if (!present(key,rows,resume)) return;
    CUIStatic surface;
    surface.InitTextureEx("$user$amber_ui","hud\\default");
    surface.SetStretchTexture(true);
    surface.SetWndPos(Fvector2().set(0,0));
    surface.SetWndSize(Fvector2().set(1024,768));
    auto c=connection();
    surface.SetTextureRect(Frect().set(0,1,float(c->pixelWidth()),float(c->pixelHeight())));
    surface.DrawTexture();
}
// Submit all dialog layers together. A modal must not overwrite its parent.
void beginBatch()
{
    if (depth++==0) {
        batchKey.clear();
        batchRows.clear();
        if (connection() && Device.dwFrame-lastFrame>15) hide();
    }
}
void endBatch()
{
    if (--depth==0 && !batchRows.empty()) compose(batchKey.c_str(),batchRows);
}
bool submit(const char* key,const xr_string& rows)
{
    static u32 lastMenu=u32(-10);
    if (strcmp(key,"hud")) lastMenu=Device.dwFrame;
    else if (Device.dwFrame-lastMenu<=2) return true;
    if (depth) {
        batchKey=key;
        batchRows=rows;
    } else compose(key,rows);
    return true;
}
}
