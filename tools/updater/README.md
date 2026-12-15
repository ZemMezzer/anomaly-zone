# Updating anomaly-zone

Close the game. Download [AnomalyZone.Update.exe](https://github.com/ZemMezzer/anomaly-zone/releases/download/client-0.1.0/AnomalyZone.Update.exe) from the project release. The unsigned Windows utility requires .NET Framework 4.8. Run it next to fsgame.ltx or select the game directory. Review the changed files and confirm installation. Repeat on the host and every peer before playing together.

Install Anomaly and a matching xrRazom runtime separately. The updater checks for xrr_core.script but cannot verify engine compatibility. Version 0.1.0 covers the client gamedata overlay and fork-specific xrRazom game files. It leaves the engine, launcher, base archives, language selection, saves and user settings under appdata alone.

The first scan works without a version record. The updater reads [stable.json](../../updates/stable.json) from main, compares SHA-256 hashes and fetches individual changed files from the pinned Git commit. Local edits to files in the list will be replaced on confirmation. Files dropped from the channel are removed only when they still match the last installation. Unmanaged files are left alone.

Keep the hidden-by-name .anomaly-zone directory for cached downloads, backups and rollback history. Use Откатить to undo an installation or Восстановить after interruption. Rollback stops if a file has since been edited. Backups accumulate until manually archived. Never remove state during recovery. The channel trusts the GitHub repository and HTTPS. Hashes detect inconsistent downloads. There is no independent release signature.

## Maintainers

Run `./tools/updater/Build.ps1 -Test` from PowerShell on Windows with the .NET Framework compiler. Output goes to _build/updater. Only distribute AnomalyZone.Update.exe. Its version is separate from the content version.

For each content release, commit game changes first. Use a clone containing the upstream baseline and all game blobs. Run from the repository root with Python 3.

```sh
python tools/updater/manifest.py 0.1.1
git diff -- updates/stable.json
git add updates/stable.json
git commit -m "Release client content 0.1.1"
git push origin main
```

Use a higher major.minor.patch number each time. Review additions and removals, test on a disposable client and ensure all raw blobs are accessible before publishing. The generator flattens xrRazom scripts and includes only changes relative to the pinned upstream revision. Review that baseline before integrating a new runtime. Never rewrite published game commits. GitHub raw caches may delay visibility.
