#pragma once
namespace gameui {
void publish(CUIWindow*,LPCSTR,LPCSTR);
void forget(CUIWindow*);
int consume(CUIWindow*);
LPCSTR value(CUIWindow*);
bool mouse(CUIWindow*,float,float,EUIMessages);
bool document(CUIWindow*);
struct Fields {
    xr_string bytes;
    bool first=true;
    void add(LPCSTR text) {
        if (!first) bytes+='\t';
        first=false;
        static const char hex[]="0123456789abcdef";
        for(auto p=reinterpret_cast<const unsigned char*>(text);p && *p;++p) {
            bytes+=hex[*p>>4]; bytes+=hex[*p&15];
        }
    }
};
}
