# Zone Online Freeplay

This layer runs on the ordinary xrRazom host and guests. Copy both files below into the game on each PC, preserving the paths below xrRazom. Use matching versions of the game, mod and network transport.

- xrRazom/gamedata/scripts/zone_freeplay.script
- xrRazom/gamedata/anims/camera_effects/zone_fall.anm

Use a Freeplay world without Story, Warfare, Azazel or Ironman. The host advertises the rule via the session settings overlay. It temporarily disables rescue and restores the previous preference on level teardown.

A lethal event is intercepted before engine death. A first-person camera animation and fade cover local relocation. Inventory stays on the actor. The normal corpse, ragdoll and drop flow is skipped. The level clock continues to run. Protection lasts 5.5 seconds from relocation.

Points are ranked by type and horizontal distance. Friendly occupied bases or camps come first, then campfires, then incoming level destinations and the area near local level changers. Candidates must be at least 35 metres from the death site. The resolver excludes known hostile camps, fire centres, nearby players, occupied positions and nearby online anomalies. On a small level with no usable landmark it tries navigation points in shrinking rings, down to 7 metres of separation. If no candidate passes the checks, engine death remains available.

The host rotates five checkpoints every three minutes and schedules one after local respawn. Guests do not issue world saves. Save restrictions for campfires, conditions and timers suppress these additional checkpoints. The world ID is stored in the save data. Loading an older save made before the ID was assigned creates a new sequence. This layer does not change manual saves or detach character inventories from world saves.

Run tools/freeplay/spawn_test.lua from the repository root with Lua 5.1. For a live check use an isolated Freeplay save. Connect a second player, test lethal health on each side in turn, verify the other player stays put and reload the newest checkpoint. Logs use the [ZoneCoop] prefix.
