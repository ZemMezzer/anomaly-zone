#pragma once

// The wire key identifies local catalogue entries only. Never interpret a
// component supplied by another player as a path.
namespace az_avatar
{
constexpr char prefix[] = "actors\\az_player\\";

inline bool resolve(LPCSTR name, string_path& path, string64& body, string64& face, string64& gear)
{
    if (!pSettings || strncmp(name, prefix, sizeof(prefix)-1) != 0)
        return false;
    LPCSTR key = name + sizeof(prefix)-1;
    if (strspn(key, "abcdefghijklmnopqrstuvwxyz0123456789_~") != strlen(key) ||
        sscanf_s(key, "%63[a-z0-9_]~%63[a-z0-9_]~%63[a-z0-9_]", body, (unsigned)sizeof(body),
                 face, (unsigned)sizeof(face), gear, (unsigned)sizeof(gear)) != 3)
        return false;
    string_path canonical;
    strconcat(sizeof(canonical), canonical, body, "~", face, "~", gear);
    if (strcmp(key, canonical) || !pSettings->line_exist("az_bodies", body) ||
        !pSettings->line_exist("az_faces", face) || !pSettings->line_exist("az_gear", gear))
        return false;
    xr_strcpy(path, pSettings->r_string("az_bodies", body));
    return true;
}


}

