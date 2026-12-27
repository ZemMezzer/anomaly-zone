# Nomads WebUI

The DX11 PDA can display a trusted, local HTML page with CSS and JavaScript.
The game launches bin/webui/NomadsWeb.exe once for ZoneOS. CEF children
use the helper executable too. The helper has no Steam entry point. App windows
are DOM elements on one page. A local mapping carries input, RPC and pixels.
The helper monitors the parent process. The game retries once after helper exit,
renderer termination or a 15 second first-frame timeout, then uses the native PDA.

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

Build src/engine.sln with DX11-AVX x64. For packaging use tools/updater/BuildWebUI.ps1
(optionally -Archive with the pinned tar.xz). It stages _build/zoneos/Release.
Ship only files listed in tools/updater/web_runtime.py under bin/webui.
Existing installations need the updated installer once to accept WebUI files.
Rebuild the helper after changing demo.html. No CEF files are required in gamedata.

## Resource and bridge contract

Pack the entire configs/webui/ directory and scripts/nomads_webui.script from the shared overlay
and scripts/zone_desktop.script and scripts/zos.script from the client overlay.
Deploy the engine and WebUI EXE together. Both must agree on Channel.h.
AmberUI v2 snapshots nonempty files below configs/webui/ through the game VFS
at startup. A separate named mapping holds the exact byte count of that snapshot.
The desktop loads at https://amber.invalid/index.html through a local CEF handler.
Only exact GET paths in that snapshot are served. Missing resources return 404.
Use lowercase ASCII filenames, relative resource links and no query strings.
Supported types are HTML, JS/MJS, CSS, JSON, WebP, SVG, JPEG, PNG and WOFF2.
Keep scripts external and respect the document's same-origin content policy.

Place an app under apps/<id>/ in the resources repository. See apps/snake/ for
the module contract. Register the id in desktop.js, provide index.html, app.css
and app.js, and export mount(root, shadow). Use root.dispose for timers and
document listeners. A module is cached across reopens, so keep game state inside
mount. Shared layouts live in apps/lists, apps/games and apps/tools.
The VFS snapshot loads once per helper start. Chromium requests app modules
on demand. Restart the game after updating the archives.

Deploy both executables before distributing the split resource tree. The v2
host switch prevents mixed channel layouts from being interpreted as valid.
The game supplies allowlisted DDS assets,
current-level terrain, map locations and news. Lua validates requests for app data
and actions. The original registry, settings and game saves remain authoritative.

The page owns the desktop, taskbar and app windows. Hiding the PDA keeps the page
alive. The opening counter recenters maps and the session epoch clears old windows.
The native PDA remains available during startup and as a fallback.

## QA

Launch without extra arguments. Check the helper PID, first HTML frame and desktop readiness in the log.
Test both g_3d_pda modes. Open several windows, move and resize one, minimize another,
pan the map, close the PDA and reopen. Check stacking, geometry, minimized windows
and map centering. Check pinning, mail notifications and installing an app.

* -zoneos_smoke simulates pointer input through CUIPdaWnd.
Check the process tree through startup, window changes and exit. Only the helper may launch Chromium children. No second game should start.
* -webui_bench logs game PDA draws and page updates every two seconds.

## Limits

Chromium sandboxing is **off**. Use only reviewed game bundles. Do not expose
arbitrary websites, external navigation, user-generated code or privileged bindings.
CEF runs windowless at up to 30 fps at 1120 x 716. OnPaint writes BGRA frames to the mapping for DX11 upload.
Check %TEMP%/NomadsWebUI-<game PID>.startup.log for initialization milestones
and the adjacent .log for Chromium diagnostics. Profiles include the start tick.
Update the Steam launcher before deploying this runtime. Older updaters only
accept the DLL. Test upgrade and rollback by setting AZ_TEST_PREVIOUS_CLIENT
to the old DLL package directory and AZ_TEST_CLIENT to the new EXE package
directory when running tools/updater/Build.ps1 -Test.
