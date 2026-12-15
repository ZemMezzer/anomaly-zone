# Zone Online Freeplay

This layer runs on the ordinary xrRazom host and guests. Copy the five files below into the game on each PC, preserving the paths below xrRazom. Use matching versions of the game, mod and network transport.

- xrRazom/gamedata/scripts/zone_freeplay.script
- xrRazom/gamedata/scripts/zone_profiles.script
- xrRazom/gamedata/scripts/modxml_zone_worlds.script
- xrRazom/gamedata/configs/text/rus/st_zone_worlds.xml
- xrRazom/gamedata/configs/text/eng/st_zone_worlds.xml

Use a Freeplay world without Story, Warfare, Azazel or Ironman. The host advertises the rule via the session settings overlay. It temporarily disables rescue and restores the previous preference on level teardown.

A lethal event is intercepted before engine death. The camera follows eye_right and bip01_head on a temporary stalker_azazel body with the player visual. Physics drives the fall. The body is released under the fade. Other mods may observe its death. Inventory stays on the actor. The normal corpse, ragdoll and drop flow is skipped. The level clock continues to run. Protection lasts 5.5 seconds from relocation.

Points are ranked by type and horizontal distance. Friendly occupied bases or camps come first, then campfires, then incoming level destinations and the area near local level changers. Candidates must be at least 35 metres from the death site. The resolver excludes known hostile camps, fire centres, nearby players, occupied positions and nearby online anomalies. On a small level with no usable landmark it tries navigation points in shrinking rings, down to 7 metres of separation. If no candidate passes the checks, engine death remains available.

The host rotates five checkpoints every three minutes and schedules one after local respawn. Guests do not issue world saves. Save restrictions for campfires, conditions and timers suppress these additional checkpoints. The world ID is stored in the save data. Loading an older save made before the ID was assigned creates a new sequence. Manual saves remain available.

## Solo and host profiles

Use Enter the Zone to create a Freeplay game. Return to the Zone groups rotating checkpoints by world and lists legacy saves separately. Choose a world, then its embedded character or a local profile. All saves opens the native archive. Loading an older embedded character forks progress if a newer profile exists.

Profiles are written under appdata/zone_characters every 30 seconds during play and on save. Keep the whole directory with its index and two generations per profile. A profile includes identity, faction, rank, reputation, funds, portable inventory and supported PDA preferences. Quest items, tasks and world history stay in the destination. Use matching mod installations. Import stages replacement items before releasing old ones and relocates the character using the respawn resolver. Check the [ZoneProfile] log on failure. The optional guest flow is described below.

Run tools/freeplay/spawn_test.lua from the repository root with Lua 5.1. For a live check use an isolated Freeplay save. Connect a second player, test lethal health on each side in turn, verify the other player stays put and reload the newest checkpoint. Logs use the [ZoneCoop] prefix.

## Visiting another Freeplay host

From the cold main menu choose Return to the Zone, then Join by IP, then a local profile and enter the address. On first join, complete xrRazom's normal faction screen. The host must advertise Freeplay. The pending profile is consumed on entry and expires after five minutes. The standard multiplayer button and Steam invites retain native handling.

Import replaces the current nickname's portable gear and money on that host. The network nickname remains the xrRazom identity. The local name stays in the portable profile. Choose the host character entry to keep the native loadout. Use a separate nickname for a separate host-side record. Back up both the host save with its .xrr_peers file and the guest profile directory before testing.

The guest stages local items using the xrRazom actor item API. The host sees the synchronized changes. Guest snapshots start five seconds after import and repeat every ten seconds during normal play. Opening the main menu requests a snapshot too. The local file and host save are independent. A crash or disconnect can lose recent changes. Use trusted cooperative sessions with matching mods. Automatic travel, interrupted imports and Steam invite transfer are outside the tested path.
