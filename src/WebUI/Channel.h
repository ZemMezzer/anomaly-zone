#pragma once
// Single game writer for events, single CEF writer for pixels.
namespace webui {
constexpr int width = 1120, height = 716, capacity = 256;
enum Action { Move, Down, Up, Scroll, Leave, KeyDown, KeyUp, Character, Focus, RightDown, RightUp };
struct Input { int x, y, action, delta; };
constexpr int maxPage = 1024*1024, maxRequest = 512, maxReply = 131072;
struct Channel {
    LONG pageSize, accelerated, benchmark;
    char html[maxPage];
    // Original uncompressed UI atlases, read once through the game VFS.
    unsigned char desktop[128+2048*2048*4], browserIcon[128+1024*512*4], hunt[128+128*128*4];
    volatile LONG shellReady;
    volatile LONG failed, focused, ready;
    unsigned long long texture;
    // Single outstanding RPC. 0 = idle, 1 = Lua request, 2 = JS response.
    volatile LONG rpc;
    LONG error;
    LONG mapBytes;
    unsigned char terrain[16*1024*1024+148];
    char request[maxRequest], reply[maxReply];
    volatile LONG stop, visible, head, tail, lock, frame, clicks;
    Input input[capacity];
    unsigned char bgra[width * height * 4];
};
}
