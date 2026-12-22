# Installing and updating anomaly-zone

[Download AnomalyZone.Update.exe for Windows](https://github.com/ZemMezzer/anomaly-zone/releases/latest/download/AnomalyZone.Update.exe). This release requires Anomaly 1.5.3, Windows x64 with .NET Framework 4.8, the x64 Visual C++ runtime, an AVX-capable CPU and DX11. A separate xrRazom installation is unnecessary. Call of Pripyat alone lacks the required Anomaly archives.

1. Close the game and place the updater beside fsgame.ltx, or select the root of an extracted Anomaly installation. Prefer a separate clean folder.
2. Review the file list and click Установить. The first download is about 246 MiB. Allow extra disk space for staging and backups.
3. Clear the shader cache using Anomaly Launcher when changing engine builds. Launch **bin/AnomalyDX11AVX.exe**. Other renderers are untouched. Use the same version on the host and peers.

Replace the original 0.1.0 updater once to enable release discovery and support Steam files. Steam requires a running Steam client and access to Call of Pripyat. The engine falls back to standalone networking if Steam initialization fails.

## Recovery

The first scan works without a version record. The utility checks for the base archives and cannot verify every file of the original game. It reads [client.json](https://github.com/ZemMezzer/anomaly-zone/releases/latest/download/client.json) directly from the latest stable GitHub release and checks SHA-256 hashes. It downloads release packages for engine changes and bulk content, or individual files from a pinned commit for small content changes. It verifies selected files before installation. The updater trusts this repository and HTTPS. The executable is unsigned.

Local edits to listed files will be replaced after confirmation. Removed files are deleted only if they match the previous installation. Other files, appdata, axr_options.ltx and localization.ltx stay in place. Keep .anomaly-zone for cached downloads, backups and history. Choose Откатить to undo an installation or Восстановить after interruption. Rollback stops if managed files have since been edited. Backups accumulate over time.

## Base archive cleanup

Replace older updater executables once to enable cleanup. The release manifest includes the cumulative rules in **archives.json**. Each rule lists exact virtual resource names and SHA-256 pairs for supported input and output archives. The updater rebuilds matched archives locally, checks the output digest before installation and includes originals in the same rollback journal as loose files. For previously cleaned archives, incremental variants list only the remaining removals. Older clients skip these variants until the updater itself is replaced. Unknown or missing archives are skipped. An empty rule list leaves all base archives untouched. Enable a removal only after the game stops referencing the resource. Allow extra disk space for staging and rollback backups.

When adding rules, include mappings from both stock and previously cleaned versions. Generate expected digests on verified copies and check retained entries before publication. The reader supports a metadata chunk, one payload and a final plain or LZHUF index. Shared payloads are copied once and the output directory uses plain chunk 1.

## Building with Steam and direct IP

Use the same Visual Studio and GNS prerequisites as the direct IP build. Install the official SDK locally and keep it out of Git. Run from the checkout root.

~~~powershell
./tools/setup_steamworks.ps1 -Sdk C:/SDK/steamworks_sdk_165.zip
./tools/updater/SteamBuild.ps1 -GnsHeaders C:/GNS/include/steam
python tools/updater/full.py 0.1.1 _build/_game/bin_dbg/AnomalyDX11AVX.exe "3rd party/gns/bin/x64/GameNetworkingSockets.dll" _build/client.json --steam
~~~

## Building the direct IP release

Use a full checkout including Optick. The isolated build script expects Visual Studio 2022 with the v143 C++ toolset and Windows SDK 10.0.22621.0. Supply Valve's [GNS v1.5.1](https://github.com/ValveSoftware/GameNetworkingSockets/tree/v1.5.1) source tree and the matching standalone Windows x64 DLL. The release includes the runtime notices in bin/licenses.

```powershell
./tools/updater/Build.ps1 -Test
./tools/updater/DirectIP.ps1 -GnsSource F:\Games\zone-gns
python tools/updater/full.py 0.1.1 _build/direct-ip/_build/_game/bin_dbg/AnomalyDX11AVX.exe C:/runtime/GameNetworkingSockets.dll
```

Run from a clean repository root after committing game changes. Archive prior build directories before repeating a version. The packer uses committed files in gamedata, client/gamedata and flattened xrRazom/gamedata, in that order. Review the local manifest and test on a disposable installation. Keep published tags and their source commits available for incremental downloads. The tracked JSON snapshots are legacy metadata and do not control this updater.

## Continuous integration

[Client CI](https://github.com/ZemMezzer/anomaly-zone/actions/workflows/client-ci.yml) builds the Steam and direct IP DX11 AVX client when a new numeric tag is pushed. The tag supplies the package version. Use three components with no prefix, suffix or leading zeroes.

```sh
git tag 0.1.1
git push origin refs/tags/0.1.1
```

Branch pushes, pull requests and release tags such as `client-0.1.1` do not trigger this workflow. The publication job creates the prefixed release tag automatically. Artifact names include the run number and attempt.

The Windows job always tests the updater and verifies every package. It reuses the engine and Steam runtime from Latest when the Git trees for the engine, dependencies and build configuration match the published engineKey. It checks GitHub asset digests and the manifest hashes before reuse. Missing or invalid assets and changed build inputs trigger a source build. Changes to client content alone skip MSVC and SDK restoration.

When compiling, the job uses the checksum-pinned DLL in `3rd party/gns/bin/x64` and public GNS headers. The SDK 1.65 headers and import library stay in ignored paths. The job restores 16 encrypted repository secrets in one step and uses the v12 sockets interface shared with standalone GNS. Only the Windows redistributable DLL and project application ID are added to the runtime. No personal Steam login is used in CI.

Download the artifact from the run summary within 14 days. It contains the updater, client.json, runtime and content archives, and SHA256SUMS. After the build succeeds, the release job uploads a draft, verifies every asset digest and publishes it as Latest. A failed upload leaves the previous stable release in place. Retry the failed job to resume a draft. The job refuses to replace conflicting assets or downgrade Latest.
