#pragma once
// Single game writer for events, single CEF writer for pixels.
namespace webui {
constexpr int width = 1120, height = 716, capacity = 256;
enum Action { Move, Down, Up, Scroll, Leave, KeyDown, KeyUp, Character, Focus, RightDown, RightUp };
struct Input { int x, y, action, delta; };
constexpr int maxRequest = 512, maxReply = 131072;
constexpr int overlayWidth=1920, overlayHeight=1080;
// Optional extension after the overlay pixels. Keep the PDA and legacy mapping ABI.
constexpr LONG liveVersion=-4701, nativeVersion=-5001;
struct Extent { int w,h; };
inline bool validExtent(int w,int h) { return w>0 && h>1 && w<=16384 && h<=16384 && w*h<=67108864; }
struct Live {
    volatile LONG writing, revision;
    char page[maxReply];
    // Dirty bounds accumulate under Channel::lock until the game uploads them.
    LONG left, top, right, bottom;
};
struct Channel {
    DWORD assetBytes;
    LONG overlay, benchmark;
    // Original uncompressed UI atlases, read once through the game VFS.
    unsigned char desktop[128+2048*2048*4], browserIcon[128+1024*512*4], hunt[128+128*128*4];
    volatile LONG shellReady;
    volatile LONG failed, focused, ready;
    // The CPU overlay and PDA never share a surface. Dimensions include the revision row.
    union { unsigned long long texture; Extent extent; };
    // Single outstanding RPC. 0 = idle, 1 = Lua request, 2 = JS response.
    volatile LONG rpc;
    LONG error;
    LONG mapBytes;
    unsigned char terrain[16*1024*1024+148];
    char request[maxRequest], reply[maxReply];
    volatile LONG stop, visible, head, tail, lock, frame, clicks;
    Input input[capacity];
    unsigned char bgra[width * height * 4];
    // Only the game UI uses the extra frame after the fixed PDA mapping.
    unsigned char* pixels() { return overlay ? reinterpret_cast<unsigned char*>(this+1) : bgra; }
    Live* live() {
        if (!overlay || (mapBytes!=nativeVersion && mapBytes!=liveVersion)) return nullptr;
        return reinterpret_cast<Live*>(pixels()+pixelWidth()*pixelHeight()*4);
    }
    int pixelWidth() const { return !overlay ? width : mapBytes==nativeVersion ? extent.w : overlayWidth; }
    int pixelHeight() const { return !overlay ? height : mapBytes==nativeVersion ? extent.h : overlayHeight; }
};
}
