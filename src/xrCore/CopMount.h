#pragma once
#include <fstream>
#include <sstream>
#include <bcrypt.h>
#pragma comment(lib, "bcrypt.lib")

namespace cop_mount
{
inline bool matches(const void* bytes, u32 size, const std::string& expected)
{
    UCHAR digest[32];
    BCRYPT_ALG_HANDLE algorithm = nullptr;
    if (!BCRYPT_SUCCESS(BCryptOpenAlgorithmProvider(&algorithm, BCRYPT_SHA256_ALGORITHM, nullptr, 0)))
        return false;
    BCRYPT_HASH_HANDLE hash = nullptr;
    auto status = BCryptCreateHash(algorithm, &hash, nullptr, 0, nullptr, 0, 0);
    if (BCRYPT_SUCCESS(status))
    {
        status = BCryptHashData(hash, (PUCHAR)bytes, size, 0);
        if (BCRYPT_SUCCESS(status))
            status = BCryptFinishHash(hash, digest, sizeof(digest), 0);
        BCryptDestroyHash(hash);
    }
    BCryptCloseAlgorithmProvider(algorithm, 0);
    if (!BCRYPT_SUCCESS(status) || expected.size() != 64)
        return false;
    const char* hex = "0123456789abcdef";
    for (size_t i = 0; i < sizeof(digest); ++i)
        if (expected[2*i] != hex[digest[i] >> 4] || expected[2*i+1] != hex[digest[i] & 15])
            return false;
    return true;
}


#pragma comment(lib, "advapi32.lib")

inline std::string value(const std::string& line, const char* key)
{
    auto start = line.find_first_not_of(" \t");
    const auto tag = std::string("\"") + key + "\"";
    if (start == std::string::npos || line.compare(start, tag.size(), tag)) return {};
    start = line.find('"', start + tag.size());
    if (start == std::string::npos) return {};
    auto end = line.find('"', ++start);
    if (end == std::string::npos) return {};
    auto result = line.substr(start, end-start);
    for (size_t i = 0; (i = result.find("\\\\", i)) != std::string::npos; ++i)
        result.erase(i, 1);
    return result;
}

inline bool file_exists(const std::string& path)
{
    DWORD flags = GetFileAttributesA(path.c_str());
    return flags != INVALID_FILE_ATTRIBUTES && !(flags & FILE_ATTRIBUTE_DIRECTORY);
}

inline std::string install(const std::string& library)
{
    const auto apps = library + "\\steamapps\\";
    std::ifstream manifest(apps + "appmanifest_41700.acf");
    std::string line, dir, id, state;
    while (std::getline(manifest, line))
    {
        if (dir.empty()) dir = value(line, "installdir");
        if (id.empty()) id = value(line, "appid");
        if (state.empty()) state = value(line, "StateFlags");
    }
    if (id != "41700" || dir.empty() || dir.find_first_of("\\/:") != std::string::npos ||
        dir == ".." || !(strtoul(state.c_str(), nullptr, 10) & 4)) return {};
    auto root = apps + "common\\" + dir;
    return file_exists(root + "\\bin\\xrEngine.exe") ? root : std::string();
}

inline std::string locate(const std::string& steam)
{
    if (steam.empty()) return {};
    auto root = install(steam);
    std::ifstream libraries(steam + "\\steamapps\\libraryfolders.vdf");
    std::string line;
    while (root.empty() && std::getline(libraries, line))
    {
        auto path = value(line, "path");
        if (!path.empty()) root = install(path);
    }
    return root;
}

inline std::string steam_path()
{
    char path[MAX_PATH] = {};
    DWORD length = sizeof(path);
    if (RegGetValueA(HKEY_CURRENT_USER, "Software\\Valve\\Steam", "SteamPath",
        RRF_RT_REG_SZ, nullptr, path, &length) == ERROR_SUCCESS) return path;
    length = sizeof(path);
    if (RegGetValueA(HKEY_LOCAL_MACHINE, "SOFTWARE\\WOW6432Node\\Valve\\Steam", "InstallPath",
        RRF_RT_REG_SZ, nullptr, path, &length) == ERROR_SUCCESS) return path;
    return {};
}

// Never register the entire retail directory over Anomaly.
template<class Bind>
void mount(CLocatorAPI& fs, Bind bind)
{
    const auto root = locate(steam_path());
    CHECK_OR_EXIT(!root.empty(), "Install S.T.A.L.K.E.R.: Call of Pripyat (classic, Steam 41700) before starting Anomaly Zone.");
    CHECK_OR_EXIT(file_exists(root + "\\localization\\xrussian.db"), "Install the Russian language pack for Call of Pripyat in Steam.");
    static const char* const entries[] = {
#include "CopResources.inc"
    };
    std::string current;
    const void* view = nullptr;
    unsigned count = 0;
    for (const char* entry : entries)
    {
        const std::string line(entry);
        const auto sep = line.find('\t');
        CHECK_OR_EXIT(sep != std::string::npos, "Invalid CoP mount line");
        std::string name = line.substr(0, sep);
        std::string path, sha;
        u32 offset, size, crc;
        std::istringstream fields(line.substr(sep+1));
        CHECK_OR_EXIT((fields >> path >> offset >> size >> crc >> sha) && size &&
            !name.empty() && name.size() < 200 && name.find("..") == std::string::npos &&
            name.find_first_of("\\:") == std::string::npos && name.front() != '/' &&
            path.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789_./") == std::string::npos &&
            path.find("..") == std::string::npos && path[0] != '/' && path.find(".db") != std::string::npos,
            "Invalid CoP resource record");
        if (current != path)
        {
            if (view) UnmapViewOfFile(view);
            const auto full = root + "\\" + path;
            CHECK_OR_EXIT(full.size() < MAX_PATH && GetFileAttributesA(full.c_str()) != INVALID_FILE_ATTRIBUTES,
                full.c_str());
            current = path;
            fs.m_archives.push_back(CLocatorAPI::archive());
            auto& a = fs.m_archives.back();
            a.vfs_idx = u32(fs.m_archives.size()-1);
            a.path = full.c_str();
            a.open();
            IReader* header = open_chunk(a.hSrcFile, CFS_HeaderChunkID);
            CHECK_OR_EXIT(header, "Missing CoP archive header");
            a.header = xr_new<CInifile>(header, "archive_header");
            header->close();
            view = MapViewOfFile(a.hSrcMap, FILE_MAP_READ, 0, 0, 0);
            CHECK_OR_EXIT(view, "Cannot map CoP archive");
        }
        auto& a = fs.m_archives.back();
        CHECK_OR_EXIT(offset < a.size && size <= a.size-offset, "CoP block outside archive");
        const bool valid = matches(static_cast<const u8*>(view)+offset, size, sha);
        CHECK_OR_EXIT(valid, ("Verify Call of Pripyat files in Steam: " + name).c_str());
        for (auto& ch : name) if (ch == '/') ch = '\\';
        bind(name.c_str(), a.vfs_idx, crc, offset, size);
        ++count;
    }
    if (view) UnmapViewOfFile(view);
    Msg("[CoP] Verified %u resources from %s", count, root.c_str());
}
}
