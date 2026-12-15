# Zone Online Freeplay

This layer runs on the ordinary xrRazom host and guests. Copy the eight files below into the game on each PC, preserving the paths below xrRazom. Use matching versions of the game, mod and network transport.

- xrRazom/gamedata/scripts/zone_freeplay.script
- xrRazom/gamedata/scripts/zone_profiles.script
- xrRazom/gamedata/scripts/modxml_xrr_main_menu.script
- xrRazom/gamedata/configs/ui/ui_zone_browser.xml
- xrRazom/gamedata/configs/ui/ui_zone_browser_16.xml
- xrRazom/gamedata/scripts/modxml_zone_worlds.script
- xrRazom/gamedata/configs/text/rus/st_zone_worlds.xml
- xrRazom/gamedata/configs/text/eng/st_zone_worlds.xml

Use a Freeplay world without Story, Warfare, Azazel or Ironman. The host advertises the rule via the session settings overlay. It temporarily disables rescue and restores the previous preference on level teardown.

A lethal event is intercepted before engine death. The camera follows eye_right and bip01_head on a temporary stalker_azazel body with the player visual. Physics drives the fall. The body is released under the fade. Other mods may observe its death. Inventory stays on the actor. The normal corpse, ragdoll and drop flow is skipped. The level clock continues to run. Protection lasts 5.5 seconds from relocation.

Points are ranked by type and horizontal distance. Friendly occupied bases or camps come first, then campfires, then incoming level destinations and the area near local level changers. Candidates must be at least 35 metres from the death site. The resolver excludes known hostile camps, fire centres, nearby players, occupied positions and nearby online anomalies. On a small level with no usable landmark it tries navigation points in shrinking rings, down to 7 metres of separation. If no candidate passes the checks, engine death remains available.

The host rotates five checkpoints every three minutes and schedules one after local respawn. Guests do not issue world saves. Save restrictions for campfires, conditions and timers suppress these additional checkpoints. The world ID is stored in the save data. Loading an older save made before the ID was assigned creates a new sequence. Pause menus omit Save and Load. Confirming either exit while alive schedules a final Freeplay checkpoint, even with a restricted periodic save mode. The host waits for the engine save callback and checks the matching script data before disconnecting or quitting. An active guest profile is flushed locally. A failed save cancels the exit and offers a 15-second retry without saving. Keyboard shortcuts and the console remain unchanged.

## Worlds and characters

Enter the Zone opens world settings (name, gameplay difficulty, economy, story and open routes), then the shared character picker. Select an existing profile or create one with the faction editor. The editor accepts a name, faction and starting location. A fixed faction kit replaces the shopping screen. Starting money follows the world rules. Existing worlds retain their rules. Local story worlds use rotating checkpoints but do not enable Freeplay respawn. The name is consumed after the fake_start transition. The host schedules a first checkpoint after ten seconds, subject to normal saving restrictions.

Return to the Zone shows the newest valid rotating checkpoint per world. Standalone and legacy saves remain on disk and are hidden in the browser. Select a world to see its embedded character and available local profiles. Left and right arrows turn pages. Escape goes back. Character cards display money from the world index or portable profile. Legacy indexes fall back to a matching profile revision, then the latest local balance. Portraits use the equipped outfit's character_portrait or the No Data texture. Local selections set the xrRazom nickname to the character name. Each world records the last saved map, coordinates and navigation IDs per profile in its .scoc data. The embedded actor resumes from the native save. On older saves the embedded location is retained before switching profiles. A profile with no position in this world starts at its nearest configured faction camp on the current map or its primary camp on another map. For local selections, the menu binds the request to a world ID. During load_state a one-shot server actor reader substitutes the graph and level vertex IDs in memory before ALife selects the map. It restores the target coordinates at registration after UPDATE_Read. The original checkpoint stays intact. Other actor layouts retain the late arrival path. Local imports advance as soon as inventory objects, attachments and protective slots are ready. The hit filter applies during import and for 5.5 seconds after completion. Successful Freeplay autosaves suppress the standard HUD notice. Ordinary level transitions and death use separate rules.

Keep appdata/zone_characters with your saves. It contains the profile index, two generations per character and world display metadata. A profile includes identity, faction, rank, reputation, funds, portable gear and supported PDA preferences. Tasks and world history stay with the world. Loading an older embedded character forks progress when a newer local revision exists.

## Multiplayer

The menu no longer offers direct IP entry. With the rebuilt engine, Steam guests use their Steam persona for the nickname-based handshake. Changing that nickname can select a different guest record. LAN uses the configured nickname. Local profile selection in this menu applies to solo and hosted worlds. No Steam guest profile picker is included.

## Checks

Run tools/freeplay/spawn_test.lua from the repository root with Lua 5.1. In an isolated game create a named world, reach Freeplay, wait for its first checkpoint, restart and verify the world name, profile cards, paging, first arrival at a faction camp and independent return positions after switching profiles. For cross-map selections check that the log shows one Loading HOM for the target map and no intermediate player autosave. Logs use [ZoneCoop] and [ZoneProfile].

## Character traits

Use Traits in the faction editor. Each axis accepts one choice. A new character starts with four points and six total slots shared by advantages and drawbacks. Configure both limits in the budget section of the trait file. The picker supports up to six slots. Empty builds are valid. A second click removes a choice. Fixed IDs in `plugins/zone_traits.ltx` determine point costs and factors. For example, 1.20 increases passive hunger by 20% per game second. An effect of 0.95 multiplies the remaining positive hit power by 0.95 after outfit and booster calculations. Direct script writes to health or radiation bypass the hit hook.

The engine exposes SetTraitHungerRate on actor conditions. Released builds without this binding use a Lua correction based on game time and V_Satiety. This fallback runs on actor updates, so sleep transitions and frame boundaries may differ slightly. Neither path scales food.

Portable profiles and embedded worlds save trait IDs. Old characters default to no traits. The host validates guest requests against its rules and pins the first valid build by xrRazom nickname in world state. Steam invitations without a profile selection use the newest local profile matching the network name. With no match, the default request is empty. A guest uses neutral effects pending approval. Install matching configs and scripts on both ends. Survival simulation remains client-side, so this protocol assumes cooperative clients. Run tools/freeplay/traits_test.lua from the repository root with Lua 5.1.
