# Anomaly Zone

**A solo and co-op survival mod for S.T.A.L.K.E.R. Anomaly 1.5.3.**

[Download the Windows updater](https://github.com/ZemMezzer/anomaly-zone/releases/latest/download/AnomalyZone.Update.exe) · [Releases](https://github.com/ZemMezzer/anomaly-zone/releases) · [Installation and recovery](tools/updater/README.md) · [Build from source](#build-from-source)

In Anomaly Zone, **your character and your expedition have separate saves**. Take a stalker you've built up in solo play into a friend's expedition, then bring your earnings and worn equipment home. The host keeps the world, its quests and its history.

A trip out of camp might start with a hunting contract and end with a choice. Sell the trophies, cook the meat for the next trip, or spend the evening at a technician's bench getting a damaged rifle back into working order. If you still have money to spare, someone at camp might be up for a game of cards.

## Start playing

This branch requires **S.T.A.L.K.E.R. Call of Pripyat** (classic, Steam 41700) with Russian language files, the separate cleaned resource pack `AnomalyZone-Base-1.zip` and Windows x64, DirectX 11, AVX, .NET Framework 4.8 and the x64 Visual C++ runtime. First installation requires a Steam-compatible client release from this branch.

1. Put AnomalyZone.Update.exe in a new empty mod folder outside the Steam installation. Run it once to copy the launch options.
2. In Steam open **Properties → General → Launch Options** for the classic game. Save your previous options and paste the copied line. Click **Play**.
3. Select `AnomalyZone-Base-1.zip` and install. Leave the archive compressed. The launcher checks the license, checks the resource hashes and installs the mod. Choose Anomaly Zone or the original game. Hold Shift during startup to override automatic mod launch. Restore your previous launch options to remove the launcher.
4. Choose **Play** and **Start Expedition**. Set the world rules, then create a character or pick an existing one. To return later, select a saved expedition from the list.

For co-op, everyone should install **the same release**. One player opens the expedition and hosts the session. Joining players choose their characters before entering the host's world. The host needs to stay in the game for the session to continue.

> **Before updating**, close the game and back up `appdata\savedgames\` on each player's computer. Keep the entire folder, including `characters\` and `expeditions\`. The host's world backup alone won't cover everyone's local profiles.

## What travels with you?

| Saved with your character | Saved with the expedition |
| --- | --- |
| Name, appearance and traits | World rules and starting location |
| Money, inventory and equipped items | Quests and events in that world |
| Installed parts, wear, plates and upgrades | Your position, rank and reputation in that expedition |

You can return to the same expedition with a different character. A stalker who has been there before can resume from their own saved position. A newcomer starts at a camp. Deleting an expedition removes its world saves and leaves the character profiles available.

## Life in the Zone

### Equipment and repairs

Inspect a weapon to see its individual parts. You can take a working part from one gun and fit it into another compatible one. A missing or broken component can put a weapon out of action, so check the parts before buying a repair kit. Replace worn springs with spares from a technician.

Suits have separate fabric layers, protective inserts and plate slots. Each plate adds weight and keeps its full protection until it breaks. You can swap plates in the field. Removing an integrated exoskeleton helmet frees the head slot for a separate helmet.

Use **Repair** on a piece of equipment to see which supplies in your pack fit the selected part. A workbench handles more involved repairs and upgrades. Technicians also offer paid repairs and upgrades.

### Hunting and cooking

Hunters offer a daily selection of contracts. Choose a target, track it down and return to the hunter for payment. If you wound a target and another stalker finishes it off, your contribution still counts.

The **Hunting** app on the PDA tracks kills by species and records the heaviest specimens. Each player has a personal log. When you dress a carcass, you can see how much the mutant weighed.

Cook simple meals over a campfire or use a pot or portable stove for more recipes. The stove runs on kerosene. Some dishes restore health, stop bleeding or provide temporary protection against radiation, heat or psychic effects. Check the recipe site in the PDA browser before buying ingredients.

### Zone OS and camp games

The PDA has a desktop, a browser and downloadable apps. Use the browser to install Hunting or look up recipes while you're out in the field.

Carry a deck to play **Durak** or **blackjack** with NPCs, or bring a chess set for **chess**. All three games use the same table controls. Play for free or agree on a stake. Sidorovich and Owl stock both cards and chess sets.

## Build from source

This repository contains the engine, the co-op layer and the gameplay files for Anomaly Zone. Players can use the updater above. The following steps are for building a local copy on Windows.

Install Git, PowerShell and Visual Studio 2026 or Build Tools with Desktop development with C++, MSVC v145 and Windows SDK 10.0.26100.0. Obtain the [Steamworks SDK](https://partner.steamgames.com/downloads/list) with a Steamworks partner account. The SDK is distributed separately by Valve.

```powershell
git clone --recursive https://github.com/ZemMezzer/anomaly-zone.git
cd anomaly-zone
.\tools\setup_steamworks.ps1 -Sdk "C:\SDKs\steamworks_sdk.zip"
Copy-Item "3rd party\gns\bin\x64\GameNetworkingSockets.dll" "xrRazom\bin\" -Force
.\build.ps1 -NoDeploy
```

Replace the SDK path with your local archive or extracted folder. For an existing clone, run `git submodule update --init --recursive` first. The default build targets DX11 AVX. `-NoDeploy` stages the files in `_build\_stage\` and leaves installed games untouched. See [build.ps1](build.ps1) for build and deployment options.

| Area | Where to start |
| --- | --- |
| Engine and networking | [xrGame](src/xrGame) · [xrRazom](src/xrGame/xrRazom) · [Engine notes](docs/engine/README.md) |
| Expeditions and characters | [Save catalog](src/xrGame/zone_catalog.h) · [Profile transfer](xrRazom/gamedata/scripts/zone_profiles.script) |
| Gameplay and UI | [Client scripts](client/gamedata/scripts) · [Configs and translations](client/gamedata/configs) · [Zone OS app guide](client/gamedata/ZoneOS.md) |
| Packaging and tests | [Updater](tools/updater/README.md) · [Co-op test tools](tools/xrr_test/README.md) |

<details>
<summary>Rebuild GameNetworkingSockets from source</summary>

Needed only to replace the pinned DLL. Its version and SHA256 are in
[src/xrGame/xrRazom/core/xrr_gns_version.h](src/xrGame/xrRazom/core/xrr_gns_version.h).
The build links OpenSSL and protobuf statically, so the DLL is the only file
shipped.

Prerequisites: VS 2022 with MSVC v143 (CMake and ninja ship inside it), Git,
and a clone of
[ValveSoftware/GameNetworkingSockets](https://github.com/ValveSoftware/GameNetworkingSockets)
outside this repo, e.g. `C:\dev\GameNetworkingSockets`.

1. In the GNS clone, bootstrap vcpkg. The project's `vcpkg.json` pins protobuf
   and OpenSSL.

   ```powershell
   git clone https://github.com/microsoft/vcpkg
   .\vcpkg\bootstrap-vcpkg.bat -disableMetrics
   ```

   If CMake later reports a missing baseline commit, run
   `git -C vcpkg fetch --unshallow`.

2. Configure and build from a `.bat`. vcpkg also needs `vswhere.exe` on
   `PATH`. Adjust the VS paths to the local install:

   ```bat
   @echo off
   set GNS_ROOT=C:\dev\GameNetworkingSockets
   set VCVARS="C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat"
   set NINJA="C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\Common7\IDE\CommonExtensions\Microsoft\CMake\Ninja\ninja.exe"

   cd /d "%GNS_ROOT%" || exit /b 1
   call %VCVARS%      || exit /b 1
   set PATH=%PATH%;C:\Program Files (x86)\Microsoft Visual Studio\Installer

   cmake -S . -B build -G Ninja ^
     -DCMAKE_MAKE_PROGRAM=%NINJA% ^
     -DCMAKE_BUILD_TYPE=Release ^
     -DCMAKE_TOOLCHAIN_FILE=vcpkg\scripts\buildsystems\vcpkg.cmake ^
     -DVCPKG_TARGET_TRIPLET=x64-windows-static-md ^
     -DBUILD_SHARED_LIB=ON -DBUILD_STATIC_LIB=OFF ^
     -DOPENSSL_USE_STATIC_LIBS=ON ^
     -DProtobuf_USE_STATIC_LIBS=ON ^
     -DMSVC_CRT_STATIC=OFF
   if errorlevel 1 exit /b 1

   %NINJA% -C build GameNetworkingSockets
   ```

   The first run is slow: vcpkg builds OpenSSL and protobuf. Later
   runs reuse them.

3. Check the dependencies with `dumpbin /dependents build\bin\GameNetworkingSockets.dll`.
   The output should list only system DLLs and the MSVC runtime. If
   `libcrypto`, `libprotobuf` or `abseil_*` appear, the static flags or the
   triplet did not take.

4. Copy the results into this repo:

   | From the GNS build | To this repo |
   | --- | --- |
   | `build\bin\GameNetworkingSockets.dll` | `xrRazom\bin\` (gitignored) |
   | `build\src\GameNetworkingSockets.lib` | `3rd party\gns\lib\x64\` (tracked) |

   Then update the SHA256 in `xrr_gns_version.h`, rebuild, and check that an
   unauthenticated launch is rejected before connecting.

**Leave `3rd party\gns\include\steam\` alone.** It holds the full Steamworks
SDK headers from `setup_steamworks.ps1`, not the GNS-only subset. The Steam
transport needs the extra headers, and the networking interfaces they declare
(`Sockets012`, `Utils004`, `Messages002`) match the GNS DLL. Copying the GNS
source tree's headers over them breaks the Steam path.

</details>

## Credits and licenses

Anomaly Zone builds on S.T.A.L.K.E.R. by GSC Game World, the Anomaly team's work, [Modded Exes](https://github.com/themrdemonized/xray-monolith) and [xrRazom](https://github.com/Riabkov/xray-monolith-xrRazom). The co-op implementation and engine documentation originate in the xrRazom project.

See the [engine license](License.txt) for non-commercial terms, the [client license](client/LICENSE) for the client code, and [NOTICE.txt](NOTICE.txt) and [third-party licenses](3rd%20party/licenses/) for bundled dependencies.
