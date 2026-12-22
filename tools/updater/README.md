# Installing and updating anomaly-zone

Use the launcher built from this branch on Windows x64 with .NET Framework 4.8, the x64 Visual C++ runtime, AVX and DX11. The new installer requires a published client manifest with `steamAppId 41700` and `dbLayout 2`.

## First installation

Follow the [Steam setup instructions](../../README.md#start-playing). Release builds download the encrypted base after Steam verification. For offline base extraction you can select a verified `AnomalyZone-Base-1.zip` manually. The installer verifies every member against the embedded `base.json`, including file sizes and SHA-256 hashes. It rejects missing, duplicate and unexpected entries. It stages the installation in a separate directory and moves fsgame.ltx last.

The frozen base contains 66 database files and nine support files. The engine reads 4,586 shared resources from classic Call of Pripyat. The base excludes another 551 discarded resources. Four project-specific configs come from zone_configs.db0. To rebuild the ZIP from an approved base directory run `python tools/updater/build_base.py ROOT AnomalyZone-Base-1.zip`. The builder rejects extra database files and mismatched hashes. Keep this ZIP separate from Git and client release packages.

## Existing installations

Use a fresh directory when switching from a development tree. Loose files take priority in X-Ray. When upgrading a tracked client, the updater can remove unchanged managed files from previous releases. Local edits and untracked files remain and can override database entries. Back up your saves before switching builds.

Replace the original 0.1.0 updater once to enable release discovery and support Steam files. Steam requires a running Steam client and access to Call of Pripyat. Use the updater built from this branch for releases without steam_appid.txt. Older clients that require the DLL and ID file together reject the new manifest. Steam initialization and a license check are mandatory before loading game data.

## Steam launcher

Keep AnomalyZone.Update.exe in the mod root. Steam launch options for classic Call of Pripyat should contain <code>"D:\AnomalyZone\AnomalyZone.Update.exe" --launch %command%</code> with the actual updater path. Steam passes its original executable as the next argument. The original game can prompt for elevation. The mod uses its own directory and still verifies the Steam license.

Run the updater without arguments in an empty mod folder to copy Steam launch options. The Steam launcher checks for compatible updates only on request. The auto-launch and intro preferences are in appdata/launcher.ini under the mod. Hold Shift while Steam starts the launcher to show the menu again.

## Recovery

The first scan works without a version record. The utility checks for the base archives and cannot verify every file of the original game. It reads [client.json](https://github.com/ZemMezzer/anomaly-zone/releases/latest/download/client.json) directly from the latest stable GitHub release and checks SHA-256 hashes. It downloads only packages for changed binaries or databases. It verifies selected files before installation. The updater trusts this repository and HTTPS. The executable is unsigned.

Local edits to listed files will be replaced after confirmation. Removed files are deleted only if they match the previous installation. Other files, appdata, axr_options.ltx and localization.ltx stay in place. Keep .anomaly-zone for cached downloads, backups and history. Choose Откатить to undo an installation or Восстановить after interruption. Rollback stops if managed files have since been edited. Backups accumulate over time.

## Database releases

The repository retains editable source files. The release packer converts them to X-Ray archives alongside the base files. Scripts and configuration live in `db/configs`, animations and models in `db/meshes`, and level, sound and texture data in their respective directories. Shaders and miscellaneous files live directly under `db`. The `zone_` prefix sorts these after the stock archives. Reserve `db/addons` for user mods. Updates remove only unchanged project archives recorded by the previous layout. Each content ZIP transports one complete database. Scripts and configuration have separate archives. Stable filename buckets split large mesh and texture sets. The updater compares installed SHA-256 hashes and replaces changed databases with rollback support. User preferences and saves stay separate.

If an original database changes, pass `--base-updates ROOT` to full.py with reviewed replacements under ROOT/db. Include the cumulative set on every subsequent release. Paths must match the frozen manifest. The standard CI job only builds project archives. Supply the approved directory to that job before publishing a base replacement. The updater rejects a release that silently drops a previously shipped base replacement.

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

Run from a clean repository root after committing game changes. Archive prior build directories before repeating a version. The packer uses committed files in gamedata, client/gamedata and flattened xrRazom/gamedata, in that order. Review the local manifest and test on a disposable installation. Keep all content packages available on the release. The tracked JSON snapshots are legacy metadata and do not control this updater.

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

## Encrypted base

The client tag workflow builds the updater here. Set AZ_RESOURCE_KEY in both the engine and private resources repository to the same 32 random bytes in Base64 or hex. Keep RELEASE_TOKEN exclusively in the private resources repository.

Publish the resource set first. Pin the SHA-256 printed by the resources workflow in tools/updater/online.sha256. Get-OnlineBase.ps1 downloads the encrypted manifest from anomaly-zone-releases, authenticates it and checks the pin before compilation. A new base needs a new pin and installer build. Normal client updates use the existing client manifest. The key embedded in the executable is recoverable.
