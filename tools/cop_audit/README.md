# Call of Pripyat archive audit

Read-only inventory of retail CoP and Anomaly. This tool reads trusted local game
archives and writes CSV reports. It does not extract assets, edit either game,
verify Steam ownership or change how the client launches.

## Reproduction

Use Windows x64, x64 Python 3.10+, Git, .NET Framework 4.8 and an x64 Visual
Studio developer PowerShell. Run from the repository root with a fresh output
directory outside both installations. Use the classic game (Steam 41700).

~~~powershell
./tools/cop_audit/Build.ps1 -Output "$env:TEMP/cop-tools"
python tools/cop_audit/compare.py "F:/SteamLibrary/steamapps/common/Stalker Call of Pripyat" F:/Games/Anomaly "$env:TEMP/cop-report" --tools "$env:TEMP/cop-tools"
~~~

The reader shares the updater's LZHUF decoder and builds the engine's bounded
LZO decoder locally. Only use binaries built from trusted sources. No assets or
generated binaries belong in Git.

* paths.csv groups files by case-insensitive virtual path relative to gamedata.
  Different unpacked sizes imply a difference. For equal sizes, SHA-256 is
  compared over the actual unpacked payload. Renamed files are out of scope.
* duplicates.csv preserves the source records. The comparison assumes patches
  over localization over base data. All duplicate CoP paths are excluded from
  candidates, irrespective of priority. Repeated references to exactly the same
  Anomaly block are collapsed. Conflicting Anomaly entries stop the scan.
* candidates.csv contains matching paths without conflicting CoP entries,
  tracked loose overrides or archive removal rules at Git HEAD. It is specific
  to the scanned installations. Do not reuse offsets across builds or trust a
  file name alone. Revalidate the archive and payload before mounting.
* summary.csv counts paths by category. Stored lengths count references and
  can include shared blocks. They cannot predict download savings.

## Baseline at e3364285

Steam classic CoP build 11450453 (Russian), 27 archives including multiplayer.
Anomaly 1.5.3, 67 archives matching tools/checksums.md5 in that installation.
The two sets contain 36,922 and 47,835 unique paths respectively.

| Group | Identical | Changed | Anomaly only | CoP only |
| --- | ---: | ---: | ---: | ---: |
| All | 4,639 | 6,591 | 36,605 | 25,692 |
| Levels | 89 | 235 | 2,267 | 759 |
| Meshes | 592 | 157 | 3,528 | 268 |
| Textures | 918 | 4,001 | 12,270 | 1,356 |
| Sounds | 1,858 | 890 | 15,356 | 8,966 |
| Scripts | 15 | 191 | 208 | 67 |

35 matches have loose overrides and another 18 have ambiguous retail paths.
4,586 candidates remain, including 1,022 in xrussian.db. The candidate paths
reference 385,093,094 distinct stored bytes in Anomaly. This does not establish
redistribution rights, runtime use or how much of the installation can be removed.

## Mandatory retail mount and clean packaging

The game discovers classic Steam app 41700 through Steam's registry path,
libraryfolders.vdf and the installed app manifest. This branch targets the
Russian build above. The engine requires the retail executable and the
Russian localization archive. It checks the bounds and SHA-256 of every
selected raw block on startup. Loose overrides retain priority. Missing or
invalid blocks stop startup even with an older complete Anomaly db tree.
No environment switch or external mount table is needed.

After applying existing Anomaly Zone archive removals, run from the repository
root with a new output location. Use the tools built above. The packer audits
the actual source against the compiled list and verifies retained directory
entries by name, archive, size, stored length, CRC and multiplicity. It reads
the source without modifying it. Only publish the resulting db directory if
the command succeeds. Replace the entire db tree in a separate staging copy.
Never overlay the original Anomaly archives afterwards.

~~~powershell
$cop = "F:/SteamLibrary/steamapps/common/Stalker Call of Pripyat"
python tools/cop_audit/pack.py $cop $stagedGame $newOutput "$env:TEMP/cop-tools"
~~~

To change the audited baseline, regenerate the table from a reviewed report
and rebuild the engine together with the archives.

~~~powershell
python tools/cop_audit/mount.py $cop "$env:TEMP/cop-report/candidates.csv" src/xrCore/CopResources.inc --all
~~~

Check the [CoP] summary and the [VFS] level.ai source on Zaton, Jupiter,
Pripyat, Jupiter Underground and Lab X8. Test missing Steam discovery with
a stub registry in an isolated test executable. Installation checks do not
authenticate Steam ownership.

## Steam launch

Follow the [launch instructions](../../README.md#start-playing). Steam passes
the original command to the mod as arguments. The engine selects its own
working directory before resolving fsgame.ltx. It requires app 41700, a
valid Steam user, BIsSubscribedApp and BIsAppInstalled before initializing
the game filesystem. A direct launch must fail even with a development ID
file present. No publisher secret is needed. This is a local entitlement
check. Multiplayer peer authentication and distribution approval are separate.
