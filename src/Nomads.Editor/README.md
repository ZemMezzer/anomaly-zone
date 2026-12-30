# Nomads.Editor

The client ships a native editor in bin/Nomads.Editor.exe. Start it with Steam open. Projects live under appdata/scenarios/s_<id>. Each folder holds a UTF-8 scenario.txt name and one TSV layout per edited location. Save with Ctrl+S. The Locations button in Hierarchy also leads back to Scenarios.

Locations are identified by the native level folder ID. For example, l01_escape.tsv contains only the scenario objects in Cordon world coordinates. The editor reads level, level.geom, level.cform and level.ai directly through the mounted X-Ray file system. Selection and placement use the level collision mesh. The preview uses simplified lighting and does not simulate gameplay. Old x8.tsv and cnpp.tsv files belong to unrelated menu coordinates and are intentionally ignored.

A game runtime must resolve the level ID through the normal Nomads level loader and apply the scenario layout in that world. Never export or install replacement level geometry, navigation or collision data with a scenario. The development yard is excluded. l13_generators is the actual game level.

## Standard NPCs

Open **NPCs** in Hierarchy. Click a row to focus its character, or select the body in the viewport. F focuses the selection. Delete or Remove excludes it from the current scenario on this map. Select a Removed row and click Restore NPC to bring it back. Ctrl+Z, Ctrl+Y and Ctrl+S also work on exclusions.

The editor previews initial freeplay population. Named and Fixed rows use the configured members. Random rows show the maximum possible slots with sample models from the squad pool. The game can roll a smaller squad or different members. Shared spawn points are spread apart for selection. These static previews do not predict patrols, respawns or quest-driven changes.

Only exclusions are written to the scenario layout, one `#exclude_npc` record followed by a tab and a spawn key per line. Keys identify terrain / squad section / squad ordinal / member ordinal (both one-based). The independent trader uses `esc_m_trader/direct/1/1`. Unknown keys are retained across saves. A future scenario loader must filter these slots during creation on the host. Normal game saves, level files and all.spawn are untouched.

The editor embeds NpcCatalog.inl. Regenerate it after changing the spawn graph, simulation, squads or character profiles. Run from the workspace containing both repositories, with an unpacked matching base:

```
python ZoneCoop/src/Nomads.Editor/NpcCatalog.py ZoneLab/baseCoop anomaly-zone-resources/overlay anomaly-zone-resources/sources/db/configs/spawns.db0/spawns/all.spawn
```

## Build and test

Use `-ring_test -scenario_test -npc_test` for the Zaton test. It selects Beard in the viewport, removes him, checks undo and redo, saves, checks a second project, reloads the first and restores him. Run the level sweep separately.

Run Build.cmd after building the matching DX11 AVX engine with the same MSVC toolchain. The editor reuses engine objects and links a separate executable under _build/_game/bin_dbg. The Steam client build runs this step automatically. The resource overlay must include yardlevel, yardlevel_ground and yardedit shaders.

For an isolated test, run Nomads.Editor.exe with both -ring_test and -scenario_test from the installed bin directory. Look for [scenario-test] PASS in the engine log. This exercises the New scenario button, cancellation of a dirty switch, the Locations button, both layouts and restoring their objects. Test projects are written to appdata/editor_tests. Add -level_sweep to load and render each mounted location. Add -scenario_capture to save test frames. Use a development copy under F:\Games for local checks.
