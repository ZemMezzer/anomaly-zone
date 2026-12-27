# Nomads WebUI prototype

The DX11 PDA can display a trusted, local HTML page with CSS and JavaScript.
Without `-nomads_webui` the game uses its normal UI. The helper starts on first PDA draw.
The normal PDA is drawn until a frame arrives and if the helper is unavailable.

## Build on Windows x64

Use VS 2022 with C++ and CMake. Extract the Spotify CEF binary distribution
`cef_binary_150.0.26+g3457369+chromium-150.0.7871.323_windows64_minimal.tar.xz`
to a directory outside the checkout. Run from the repository root in PowerShell.

```powershell
$d = "$env:TEMP/nomads-cef150"
cmake -S $d -B "$d/build" -G "Visual Studio 17 2022" -A x64 -DUSE_SANDBOX=OFF -DPROJECT_ARCH=x86_64 -DCEF_BUILD_TESTS=OFF
cmake --build "$d/build" --target libcef_dll_wrapper --config Release --parallel 6
cmake -S src/WebUI -B _build/webui -G "Visual Studio 17 2022" -A x64 "-DCEF_ROOT=$d"
cmake --build _build/webui --config Release
```

Build src/engine.sln with DX11-AVX x64. Copy the contents of _build/webui/Release
to a webui subdirectory beside the game executable, including locales, resources and license.
Rebuild the helper after changing demo.html. No CEF files are required in gamedata.

## Resource and bridge contract

Pack configs/webui/index.html and scripts/nomads_webui.script from the shared overlay
and scripts/zone_desktop.script and scripts/zos.script from the client overlay.
Deploy the engine and helper together. Both must agree on Channel.h.
The page is one UTF-8 bundle under 1 MiB. The game supplies allowlisted DDS assets,
current-level terrain, map locations and news. Lua validates requests for app data
and actions. The original registry, settings and game saves remain authoritative.

The page owns the desktop, taskbar and app windows. Hiding the PDA keeps the page
alive. The opening counter recenters maps and the session epoch clears old windows.
The native PDA remains available during startup and as a fallback.

## QA

Launch with -nomads_webui. Check the VFS page and DX11 shared texture in the log.
Test both g_3d_pda modes. Open several windows, move and resize one, minimize another,
pan the map, close the PDA and reopen. Check stacking, geometry, minimized windows
and map centering. Check pinning, mail notifications and installing an app.

* -zoneos_smoke simulates pointer input through CUIPdaWnd.
* -webui_cpu forces BGRA shared-memory transport for comparison.
* -webui_bench logs game PDA draws and page updates every two seconds.

## Limits

Chromium sandboxing is **off**. Use only reviewed game bundles. Do not expose
arbitrary websites, external navigation, user-generated code or privileged bindings.
CEF runs windowless at up to 30 fps at 1120 x 716. OnAcceleratedPaint copies the
temporary CEF surface to a DX11 keyed-mutex texture. The game uses a non-blocking
copy to its local texture. On initialization failure the game retries with CPU
transport. This is GPU-to-GPU copying, not zero-copy.
No native select popups, video compatibility testing or release packaging yet.
CEF profiles and logs use %TEMP%/NomadsWebUI-<game PID>.
