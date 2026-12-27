#pragma once
#include "include/cef_scheme.h"
#include "include/wrapper/cef_stream_resource_handler.h"
#include <map>

// Serve only the immutable VFS snapshot. Never resolve a URL against the OS.
class AmberAssets final : public CefSchemeHandlerFactory {
    struct Entry { const char* bytes; DWORD size; };
    std::map<std::string,Entry> files;
    const char* base=nullptr;
    static constexpr const char* origin="https://amber.invalid/";
    static const char* mime(const std::string& path) {
        const auto dot=path.rfind('.');
        if (dot==std::string::npos) return nullptr;
        const auto ext=path.substr(dot);
        if (ext==".html") return "text/html";
        if (ext==".css") return "text/css";
        if (ext==".js" || ext==".mjs") return "text/javascript";
        if (ext==".json") return "application/json";
        if (ext==".png") return "image/png";
        if (ext==".jpg" || ext==".jpeg") return "image/jpeg";
        if (ext==".webp") return "image/webp";
        if (ext==".svg") return "image/svg+xml";
        if (ext==".woff2") return "font/woff2";
        return nullptr;
    }
public:
    ~AmberAssets() override { if (base) UnmapViewOfFile(base); }
    bool open(const wchar_t* name,DWORD length) {
        const auto key=std::wstring(name)+L".assets";
        HANDLE h=OpenFileMappingW(FILE_MAP_READ,FALSE,key.c_str());
        if (!h) return false;
        base=static_cast<const char*>(MapViewOfFile(h,FILE_MAP_READ,0,0,length));
        CloseHandle(h);
        if (!base) return false;
        const char *p=base,*end=base+length;
        while (p<end) {
            DWORD size;
            if (end-p<sizeof(size)) return false;
            memcpy(&size,p,sizeof(size));
            p+=sizeof(size);
            const auto zero=static_cast<const char*>(memchr(p,0,end-p));
            if (!zero || zero==p || size==0 || size>size_t(end-zero-1)) return false;
            std::string path(p,zero);
            p=zero+1;
            if (path.find("..")!=std::string::npos || path.find_first_of("\\:#?%")!=std::string::npos ||
                !files.emplace(origin+path,Entry{p,size}).second) return false;
            p+=size;
        }
        return files.count("https://amber.invalid/index.html")!=0;
    }
    CefRefPtr<CefResourceHandler> Create(CefRefPtr<CefBrowser>,CefRefPtr<CefFrame>,
        const CefString&,CefRefPtr<CefRequest> request) override {
        const auto url=request->GetURL().ToString();
        const auto it=files.find(url);
        const auto type=mime(url);
        if (request->GetMethod()!="GET" || it==files.end() || !type) {
            static char missing[]="Not found";
            return new CefStreamResourceHandler(404,"Not Found","text/plain",{},
                CefStreamReader::CreateForData(missing,sizeof(missing)-1));
        }
        const auto& e=it->second;
        return new CefStreamResourceHandler(type,
            CefStreamReader::CreateForData(const_cast<char*>(e.bytes),e.size));
    }
private:
    IMPLEMENT_REFCOUNTING(AmberAssets);
};
