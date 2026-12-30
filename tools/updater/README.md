# Installing and updating Nomads

## Scenario editor

Run `Nomads\bin\Nomads.Editor.exe` with Steam open. Publish the matching Chromium UI and shader resources before rolling out the client. Close both the editor and the game before applying updates.

The format 2 manifest lists the editor in the optional top-level `editor` entry. Updater 0.14.0 ignores it and continues to update the game. Run Nomads.Update.exe from 0.15.0 or later to install the editor. Its entry follows the same checks, transaction and rollback as the rest of the runtime. Keep it separate in installed.json as well.

Use **New scenario** to start a project or click a saved name to reopen it. **Locations** selects mounted game levels by their native IDs. **Locations → Scenarios** returns to the project list. Back up the entire `Nomads\appdata\scenarios` directory. Layouts are stored per project and per scene and do not belong in release archives.

Use the launcher built from this branch on Windows x64 with .NET Framework 4.8, the x64 Visual C++ runtime, AVX and DX11. The new installer requires a published client manifest with `steamAppId 41700` and `dbLayout 2`.

## First installation

Follow the [Steam setup instructions](../../README.md#start-playing). Release builds download the encrypted base after Steam verification. Downloads start automatically in the updater window. The installer downloads large files in parallel ranges and verifies each file against the authenticated resource manifest before writing it. It stages the installation in a separate directory and moves fsgame.ltx last.

The frozen base contains 66 database files and nine support files. The engine reads 4,586 shared resources from classic Call of Pripyat. The base excludes another 551 discarded resources. Four project-specific configs come from zone_configs.db0. To rebuild the ZIP from an approved base directory run `python tools/updater/build_base.py ROOT Nomads-Base-1.zip`. The builder rejects extra database files and mismatched hashes. Keep this ZIP separate from Git and client release packages.

## Existing installations

Use a fresh directory when switching from a development tree. Loose files take priority in X-Ray. When upgrading a tracked client, the updater can remove unchanged managed files from previous releases. Local edits and untracked files remain and can override database entries. Back up your saves before switching builds.

Replace the original 0.1.0 updater once to enable release discovery and support Steam files. Steam requires a running Steam client and access to Call of Pripyat. Use the updater built from this branch for releases without steam_appid.txt. Older clients that require the DLL and ID file together reject the new manifest. Steam initialization and a license check are mandatory before loading game data.

## Steam launcher

Before upgrading, rename the existing AnomalyZone folder to Nomads. Run the released updater beside Stalker-COP.exe while Steam is running. The first installation checks Steam ownership, installs the mod in Nomads and replaces bin/xrEngine.exe only after installation succeeds. Run the installer again to refresh the launcher and check for updates. To restore the original game, verify the installed files of classic Call of Pripyat in Steam. Steam replaces the launcher in bin/xrEngine.exe. The separate mod folder and your saves remain in place.

Clear the old --launch override when switching from the external launcher. Steam Play opens the launcher and checks both the client and resource versions. Auto-start is opt-in and waits for a successful check with no updates pending. Hold Shift to bypass auto-start. Steam passes -dbg through and the launcher also accepts -debug. Legacy external installations remain supported.

## Recovery

The first scan works without a version record. The utility checks for the base archives and cannot verify every file of the original game. It reads [client.json](https://github.com/ZemMezzer/anomaly-zone/releases/latest/download/client.json) directly from the latest stable GitHub release and checks SHA-256 hashes. It downloads only packages for changed binaries or databases. It verifies selected files before installation. The updater trusts this repository and HTTPS. The executable is unsigned.

Local edits to listed files will be replaced after confirmation. Removed files are deleted only if they match the previous installation. Other files, appdata, axr_options.ltx and localization.ltx stay in place. Keep .anomaly-zone for cached downloads, backups and history. Choose Откатить to undo an installation or Восстановить after interruption. Rollback stops if managed files have since been edited. Backups accumulate over time.

## Database releases

The private anomaly-zone-resources repository owns all game sources. A numeric resource tag publishes a manifest and missing encrypted databases. The public pool is append-only. The updater fetches the latest manifest from each channel and installs only changed files. The first check after 0.6.1 reads all existing databases. Subsequent checks reuse the recorded hash of a base archive when the published hash and file size are unchanged.

## Building with Steam and direct IP

Use the same Visual Studio and GNS prerequisites as the direct IP build. Install the official SDK locally and keep it out of Git. Run from the checkout root.

~~~powershell
./tools/setup_steamworks.ps1 -Sdk C:/SDK/steamworks_sdk_165.zip
./tools/updater/SteamBuild.ps1 -GnsHeaders C:/GNS/include/steam
python tools/updater/full.py 0.1.1 _build/_game/bin_dbg/NomadsDX11AVX.exe "3rd party/gns/bin/x64/GameNetworkingSockets.dll" _build/client.json --steam
~~~

## Continuous integration

[Client CI](https://github.com/ZemMezzer/anomaly-zone/actions/workflows/client-ci.yml) builds the Steam and direct IP DX11 AVX client when a new numeric tag is pushed. The tag supplies the package version. Use three components with no prefix, suffix or leading zeroes.

```sh
git tag 0.1.1
git push origin refs/tags/0.1.1
```

Only feature/cop-integration pushes run a branch check. Pull requests and release tags such as `client-0.1.1` do not trigger this workflow. The publication job creates the prefixed release tag automatically. Artifact names include the run number and attempt.

The Windows job always tests the updater and verifies every package. It reuses the engine and Steam runtime from Latest when the Git trees for the engine, dependencies and build configuration match the published engineKey. It checks GitHub asset digests and the manifest hashes before reuse. Missing or invalid assets and changed build inputs trigger a source build. Resource tags run independently.

When compiling, the job uses the checksum-pinned DLL in `3rd party/gns/bin/x64` and public GNS headers. The SDK 1.65 headers and import library stay in ignored paths. The job restores 16 encrypted repository secrets in one step and uses the v12 sockets interface shared with standalone GNS. Only the Windows redistributable DLL and project application ID are added to the runtime. No personal Steam login is used in CI.

Download the artifact from the run summary within 14 days. It contains the updater, client.json, runtime archives, and SHA256SUMS. After the build succeeds, the release job uploads a draft, verifies every asset digest and publishes it as Latest. A failed upload leaves the previous stable release in place. Retry the failed job to resume a draft. The job refuses to replace conflicting assets or downgrade Latest.

## Independent resource releases

Publish a numeric tag in anomaly-zone-resources first. Publish a separate numeric tag in anomaly-zone for binaries. A client with resourceFeed 1 loads client.json and resources.json from their respective Latest releases. The installer checks the encrypted resource manifest, validates the set of permitted paths and applies binary and DB changes in one transaction. Existing users on 0.6.1 or earlier must replace the updater once. Resource-only changes need no client tag.

Keep AZ_RESOURCE_KEY identical in both repositories. Keep RELEASE_TOKEN only in the private resources repository. The embedded key is recoverable. Only publish authorized resources.
