# Nomads.Editor

The client ships a native editor in bin/Nomads.Editor.exe. Start it with Steam open. Projects live under appdata/scenarios/s_<id>. Each folder holds a UTF-8 scenario.txt name and one TSV layout per edited location. Save with Ctrl+S. Use the project name and location selector on the top bar to navigate.

## Chromium workspace

The editor loads gamedata/configs/editor/{index.html,editor.css,editor.js} from the resource overlay via bin/webui/NomadsWeb.exe. The transparent Chromium layer handles panels and menus. The engine renders the world, picks geometry, draws model thumbnails and owns scenario state. Use -native_editor to diagnose problems with the web UI.

Right-click a surface to create an event, NPC or mutant, or set the single player start. Hold the right button and move to look around. The lower catalogue contains props only. The eye toggles local visibility. Hiding an object does not exclude it from a scenario.

The TSV layout pairs #node IDs with optional #logic records (kind, profile, behavior, condition, action, once and @payload). Kinds 1, 2 and 3 represent a trigger, NPC and mutant. A trigger volume uses #empty instead of a mesh.

F5 saves and exports appdata/editor_preview/preview.tsv for a fresh expedition on the original game level. NPCs and mutants use game profiles and standard simulation AI. Custom labels and props are editor previews. Task actions display a notification. Sound actions require a registered sound theme.

Locations are identified by the native level folder ID. For example, l01_escape.tsv contains only the scenario objects in Cordon world coordinates. The editor reads level, level.geom, level.cform and level.ai directly through the mounted X-Ray file system. Selection and placement use the level collision mesh. The preview uses simplified lighting and does not simulate gameplay. Old x8.tsv and cnpp.tsv files belong to unrelated menu coordinates and are intentionally ignored.

The playtest resolves the level ID through the normal Nomads level loader and applies the scenario layout in that world. Never export or install replacement level geometry, navigation or collision data with a scenario. The development yard is excluded. l13_generators is the actual game level.

## Standard NPCs

Open **Сущности** in the hierarchy. Click a row to focus its character, or select the body in the viewport. F focuses the selection. Delete or Remove excludes it from the current scenario on this map. Select a Removed row and click Restore NPC to bring it back. Ctrl+Z, Ctrl+Y and Ctrl+S also work on exclusions.

The editor previews initial freeplay population. Named and Fixed rows use the configured members. Random rows show the maximum possible slots with sample models from the squad pool. The game can roll a smaller squad or different members. Shared spawn points are spread apart for selection. These static previews do not predict patrols, respawns or quest-driven changes.

Only exclusions are written to the scenario layout, one `#exclude_npc` record followed by a tab and a spawn key per line. Keys identify terrain / squad section / squad ordinal / member ordinal (both one-based). The independent trader uses `esc_m_trader/direct/1/1`. Unknown keys are retained across saves. The playtest filters these slots during creation on the host. Normal game saves, level files and all.spawn are untouched.

The editor embeds NpcCatalog.inl. Regenerate it after changing the spawn graph, simulation, squads or character profiles. Run from the workspace containing both repositories, with an unpacked matching base:

```
python ZoneCoop/src/Nomads.Editor/NpcCatalog.py ZoneLab/baseCoop anomaly-zone-resources/overlay anomaly-zone-resources/sources/db/configs/spawns.db0/spawns/all.spawn
```

## Build and test

Run -editor_web_test on a development copy to exercise Chromium input, creation, undo, redo and layout reload. Add -play_probe to launch a test expedition using webqa.ltx and appdata/webqa. Check the editor log for [editor-web] PASS and the game log for [preview] entries.

Use `-ring_test -scenario_test -npc_test` for the Zaton test. It selects Beard in the viewport, removes him, checks undo and redo, saves, checks a second project, reloads the first and restores him. Run the level sweep separately.

Run Build.cmd after building the matching DX11 AVX engine with the same MSVC toolchain. The editor reuses engine objects and links a separate executable under _build/_game/bin_dbg. The Steam client build runs this step automatically. The resource overlay must include yardlevel, yardlevel_ground and yardedit shaders.

For an isolated test, run Nomads.Editor.exe with both -ring_test and -scenario_test from the installed bin directory. Look for [scenario-test] PASS in the engine log. This exercises the New scenario button, cancellation of a dirty switch, the Locations button, both layouts and restoring their objects. Test projects are written to appdata/editor_tests. Add -level_sweep to load and render each mounted location. Add -scenario_capture to save test frames. Use a development copy under F:\Games for local checks.
