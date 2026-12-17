#pragma once
#include "../../xrEngine/AvatarKey.h"

// Only resolve trusted local catalogue entries. The network carries a model key,
// never component paths, geometry or a mutable shared skeleton.
namespace az_avatar
{

struct File
{
    IReader* data = nullptr;
    ~File() { if (data) FS.r_close(data); }
    bool open(LPCSTR key, LPCSTR ext)
    {
        string_path path;
        strconcat(sizeof(path), path, prefix, key, ext);
        data = FS.r_open("$game_meshes$", path);
        return data != nullptr;
    }
};

// A .cut stores the source CRC and per-surface replacement indices. Empty
// surfaces are omitted. Untouched meshes retain their original LOD chains.
inline bool assemble(IReader& source, LPCSTR body, LPCSTR face, LPCSTR gear, CMemoryWriter& result)
{
    File cut, head, helmet;
    if (!cut.open(body, ".cut") || cut.data->find_chunk(0) != 4 ||
        cut.data->r_u32() != crc32(source.pointer(), source.length()))
        return false;
    const bool exposed = pSettings->r_bool("az_gear", gear);
    if (exposed && !head.open(face, ".part")) return false;
    if (strcmp(gear,"none") && !helmet.open(gear, ".part")) return false;

    // Same fit as the original liner, using the player's own face and neck.
    const bool sphere = !strcmp(gear, "battle") || !strcmp(gear, "tactic");
    CMemoryWriter parts;
    u32 count = 0;
    if (!source.find_chunk(OGF_CHILDREN)) return false;
    destructor<IReader> children(source.open_chunk(OGF_CHILDREN));
    for (u32 index = 0; ; ++index)
    {
        const u32 size = children().find_chunk(index);
        if (!size) break;
        const u32 replacement = cut.data->find_chunk(index + 1);
        if (!replacement)
        {
            parts.w_chunk(count++, children().pointer(), size);
            continue;
        }
        IReader mesh(children().pointer(), size);
        if (replacement < sizeof(u32)) return false;
        const u32 indices = cut.data->r_u32();
        if (!indices) continue;
        if (indices % 3 || indices != (replacement-4)/2 || mesh.find_chunk(OGF_VERTICES)<8)
            return false;
        mesh.r_u32();
        const u32 vertices = mesh.r_u32();
        const u8* data = static_cast<const u8*>(cut.data->pointer());
        for (u32 i=0; i<indices; ++i)
            if (cut.data->r_u16() >= vertices) return false;
        ogf_header header;
        mesh.r_chunk_safe(OGF_HEADER, &header, sizeof(header));
        header.type = MT_SKELETON_GEOMDEF_ST;
        parts.open_chunk(count++);
        parts.w_chunk(OGF_HEADER, &header, sizeof(header));
        for (u32 id : {OGF_TEXTURE, OGF_VERTICES})
        {
            u32 bytes = mesh.find_chunk(id);
            if (!bytes) return false;
            parts.w_chunk(id, mesh.pointer(), bytes);
        }
        parts.open_chunk(OGF_INDICES);
        parts.w_u32(indices);
        parts.w(data, indices * 2);
        parts.close_chunk();
        parts.close_chunk();
    }
    if (!count) return false;
    // Optional fitted neckline and bind-pose offset in metres, baked per outfit.
    if (const u32 bytes = cut.data->find_chunk(0x7000))
        parts.w_chunk(count++, cut.data->pointer(), bytes);
    const float lift = cut.data->find_chunk(0x7001) == sizeof(float) ? cut.data->r_float() : 0.f;
    const bool reversed = cut.data->find_chunk(0x7002) != 0;
    for (IReader* extra : {head.data, helmet.data})
    {
        if (!extra) continue;
        for (u32 i=0; ; ++i)
        {
            const u32 size = extra->find_chunk(i);
            if (!size) break;
            const u32 start = parts.tell() + 8;
            parts.w_chunk(count++, extra->pointer(), size);
            const bool fitHead = sphere && extra == head.data;
            if (!reversed && lift == 0.f && !fitHead) continue;
            // Move the private copy only. Head and headwear must stay aligned.
            IReader surface(parts.pointer() + start, size);
            const u32 bytes = surface.find_chunk(OGF_VERTICES);
            if (bytes < 8) return false;
            surface.r_u32();
            const u32 n = surface.r_u32();
            if (!n || (bytes - 8) % n) return false;
            const u32 stride = (bytes - 8) / n;
            const u32 offset = stride == 60 ? 0 : stride == 64 ? 4 : stride == 70 ? 6 : stride == 76 ? 8 : 99;
            if (offset == 99) return false;
            u8* vertices = parts.pointer() + start + surface.tell();
            for (u32 v = 0; v < n; ++v)
            {
                u8* row = vertices + v * stride + offset;
                // Older bodies face -Z in bind space. Rotate the position
                // and the entire tangent frame, leaving weights and UVs intact.
                Fvector frame[4];
                CopyMemory(frame, row, sizeof(frame));
                if (fitHead)
                {
                    frame[0].x *= 0.93f;
                    frame[0].z = frame[0].z * 0.78f - 0.004f;
                }
                if (reversed)
                    for (auto& axis : frame)
                    {
                        axis.x = -axis.x;
                        axis.z = -axis.z;
                    }
                frame[0].y += lift;
                CopyMemory(row, frame, sizeof(frame));
            }
        }
    }
    // Keep all bind poses, collision, animation references and userdata on the body.
    u32 id;
    for (IReader* chunk = source.open_chunk_iterator(id); chunk; chunk = source.open_chunk_iterator(id,chunk))
        if (id != OGF_CHILDREN)
            result.w_chunk(id, chunk->pointer(), chunk->length());
    result.w_chunk(OGF_CHILDREN, parts.pointer(), parts.size());
    return true;
}
}
