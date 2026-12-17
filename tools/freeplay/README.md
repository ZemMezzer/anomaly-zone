# Zone Online Freeplay

Use matching builds of the engine and xrRazom gamedata on each PC. The host controls recovery and world saves.

## Expedition recovery

After a lethal hit the local actor pays the character penalty once. Equipped PDAs and quest items stay with the owner. Other selected items transfer to a host-owned bag. The host records pending recoveries by character ID in the expedition. The spectator can orbit a surviving player with the mouse and cycle targets with either mouse button. Voice chat remains available.

The engine waits for item transfers to finish. A survivor within 45 m of a friendly or neutral surface start, with less than 10 m of vertical separation, releases the spectators. Combat alone does not invalidate a camp. When everyone falls, including solo play, the engine ranks compatible starts by ALife graph distance. If none are reachable it uses the faction base. Cross-level recovery follows the normal host transition. Local landing checks avoid nearby anomalies and occupied ground. The former campfire and entrance rules are not used for death.

## Recovery tests

Run these commands with PowerShell 7 after building DX11-AVX. Use a compatible test client, Steam closed and LAN port 37946 available. The tests create isolated installs with new profiles under the system temp folder and log their paths. Only the db directory is shared by junction.

    ./tools/freeplay/recovery.ps1 -Client F:/Games/AnomalyZoneQA -Scenario Lab
    ./tools/freeplay/recovery.ps1 -Client F:/Games/AnomalyZoneQA -Scenario Party

Lab exercises one source vertex per graph level for every playable faction, the fallback and transfer gates, then loads the Agroprom underground and checks the return and penalty. Party drives two processes through client death, camp rescue, host death and a wipe. See the application logs for RecoveryQA, LabQA and TeamQA and the screenshots folder for both spectator views. Run death_penalty_test.lua with LuaJIT from the repository root to test inventory and currency rules.

## Worlds and characters

Enter the Zone opens world settings (name, gameplay difficulty, economy, story and open routes), then the shared character picker. Select an existing profile or create one with the faction editor. The editor accepts a name, faction and starting location. A fixed faction kit replaces the shopping screen. Starting money follows the world rules. Existing worlds retain their rules. Local story worlds use rotating checkpoints but do not enable Freeplay respawn. The name is consumed after the fake_start transition. The host schedules a first checkpoint after ten seconds, subject to normal saving restrictions.

Return to the Zone shows the newest valid rotating checkpoint per world. Standalone and legacy saves remain on disk and are hidden in the browser. Select a world to see its embedded character and available local profiles. Left and right arrows turn pages. Escape goes back. Character cards display money from the world index or portable profile. Legacy indexes fall back to a matching profile revision, then the latest local balance. Character creation, profile cards and the player's PDA use the same in-game portrait for the selected face, independent of equipment. Local selections set the xrRazom nickname to the character name. Each world records the last saved map, coordinates and navigation IDs per profile in its .scoc data. The embedded actor resumes from the native save. On older saves the embedded location is retained before switching profiles. A profile with no position in this world starts at its nearest configured faction camp on the current map or its primary camp on another map. For local selections, the menu binds the request to a world ID. During load_state a one-shot server actor reader substitutes the graph and level vertex IDs in memory before ALife selects the map. It restores the target coordinates at registration after UPDATE_Read. The original checkpoint stays intact. Other actor layouts retain the late arrival path. Local imports advance as soon as inventory objects, attachments and protective slots are ready. The hit filter applies during import and for 5.5 seconds after completion. Successful Freeplay autosaves suppress the standard HUD notice. Ordinary level transitions and death use separate rules.

Keep appdata/zone_characters with your saves. It contains the profile index, two generations per character and world display metadata. A profile includes identity, faction, rank, reputation, funds, portable gear and supported PDA preferences. Tasks and world history stay with the world. Loading an older embedded character forks progress when a newer local revision exists.

## Multiplayer

The menu no longer offers direct IP entry. With the rebuilt engine, Steam guests use their Steam persona for the nickname-based handshake. Changing that nickname can select a different guest record. LAN uses the configured nickname. Local profile selection in this menu applies to solo and hosted worlds. No Steam guest profile picker is included.

## Checks

Run tools/freeplay/spawn_test.lua from the repository root with Lua 5.1. In an isolated game create a named world, reach Freeplay, wait for its first checkpoint, restart and verify the world name, profile cards, paging, first arrival at a faction camp and independent return positions after switching profiles. For cross-map selections check that the log shows one Loading HOM for the target map and no intermediate player autosave. Logs use [ZoneCoop] and [ZoneProfile].

## Character traits

Use Traits in the faction editor. Each axis accepts one choice. A new character starts with four points and six total slots shared by advantages and drawbacks. Configure both limits in the budget section of the trait file. The picker supports up to six slots. Empty builds are valid. A second click removes a choice. Fixed IDs in `plugins/zone_traits.ltx` determine point costs and factors. For example, 1.20 increases passive hunger by 20% per game second. An effect of 0.95 multiplies the remaining positive hit power by 0.95 after outfit and booster calculations. Direct script writes to health or radiation bypass the hit hook.

The engine exposes SetTraitHungerRate on actor conditions. Released builds without this binding use a Lua correction based on game time and V_Satiety. This fallback runs on actor updates, so sleep transitions and frame boundaries may differ slightly. Neither path scales food.

Portable profiles and embedded worlds save trait IDs. Old characters default to no traits. The host validates guest requests against its rules and pins the first valid build by xrRazom nickname in world state. Steam invitations without a profile selection use the newest local profile matching the network name. With no match, the default request is empty. A guest uses neutral effects pending approval. Install matching configs and scripts on both ends. Survival simulation remains client-side, so this protocol assumes cooperative clients. Run tools/freeplay/traits_test.lua from the repository root with Lua 5.1.

## Modular player models

From the repository root, run `python tools/freeplay/build_avatar.py PATH_TO_UNPACKED_GAMEDATA client/gamedata` with the original meshes and configs extracted. Use `--configs PATH_TO_CONFIGS` for a separate config directory. The client overlay takes precedence. Regenerate the cut maps after replacing source meshes. Ship the catalogue, cut maps and parts together with the engine. The face follows the character ID. Closed outfits keep their own head geometry.

For a LAN smoke test, append `avatar_test.lua` to `gamedata/scripts/zone_freeplay.script` in two disposable clients with matching builds and assets. Use a directory named peer for the guest and host for the owner. Start a new expedition, wait for [AvatarQA] READY and join with a second character. The probe changes equipment, captures the other player and quits. Check both logs for DONE, compare local and remote model keys allowing for network delay, and inspect the screenshots. The preload check only tests loading. It does not verify every seam or animation.
