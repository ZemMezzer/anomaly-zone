# Inventory icon export (DX11)

Run the DX11 client from an installed game with Steam running. The usual game data and configuration mounts apply. No level or character is needed.

1. Copy `tools/icon_render.ltx` to the active `$app_data_root$` or create your own ASCII list there.
2. Run `bin\NomadsDX11AVX.exe -render_icons -nosplash` from the game directory. A separate test profile can be selected with `-fsltx`.
3. Read the results under `$app_data_root$\icon_render\` and the summary in the game log. A rerun overwrites matching names only. Existing files from failed or removed entries are not cleared. The command never installs the icons into gamedata.

A line contains a section name optionally followed by yaw, pitch and roll in degrees. Defaults are 26, 28 and -12. Use a semicolon to start a comment. Use one line per section. Section names may contain ASCII letters, digits, underscores, dots and hyphens. Avoid leading dots and repeated dots.

For an upright outfit use `section portrait bottom top width` in model units. For example

```ini
scientific_outfit portrait 1.018 1.88 .595
stalker_outfit portrait 1.005 1.65 .6
```

This uses actor_visual and a sleeve rotation tuned to the neutral stalker T-pose. A top below 1.7 omits head-weighted triangles to show an open collar. Check framing on other skeletons before batching. Both examples retain the 2 by 3 inventory grid.

The renderer uses the configured visual in bind pose, full detail triangle indices, diffuse textures, orthographic framing and fixed lighting. It does not interpret animated poses or custom game materials. Firearms and attachments use fixed side views. Standard detachable scope, launcher and silencer bones on rigid weapon parts are hidden unless configured as permanent. Some pickup models require their own orientation correction.

PNG is the transparent large preview. DDS is straight-alpha BGRA with 50 pixels per inventory cell and power-of-two padding on the right and bottom. To use a DDS as a separate inventory texture, set the icon grid origin to 0,0 and preserve the configured grid dimensions.

Exit codes are 0 for success, 1 for a partial or empty batch and 2 for missing input or DX11 initialization failure. An individual unsupported mesh or absent section is logged and skipped.

Use `tools/icon_outfits.ltx` for the 137 Nomads outfits. Both `portrait` and `framed` accept bottom, top, width and optional yaw (0 or 180). The framed mode compresses the outer sides of wide exoskeletons to fit their rails while preserving vertical scale and the central half of the frame.

Use `tools/icon_headgear.ltx` for the 14 wearable helmets and masks plus both quest headsets. The syntax `section gear part yaw pitch roll` renders the individual wearable part in `meshes/actors/az_player/` instead of the pickup mesh. Only the icon exporter removes the underlying face or neck from the cloth and GP-5 parts.

## Full inventory batch

Close the game. With Steam running, use Python 3.10+ from the engine repository.

    python tools/render_inventory.py F:/Games/AnomalyZoneQA/Manual --exe NomadsIconQA.exe --all --install

Use the DX11 executable built with the icon exporter. The game directory needs a copy of fsgame.ltx named iconstudio.ltx with the app data root set to IconStudioQA relative to the game. The full run expects the Nomads suit and headgear atlases and their grid configuration to be installed.

Omit --install to stage only in IconStudioQA/staging/gamedata. Omit --all to leave suits and helmets untouched. Add --png only for large previews. The default path writes DDS directly, groups equivalent visuals and reuses textures within the batch. No persistent model cache needs invalidation. The catalog and coverage.json record the source sections, render keys and exclusions. The zk_ recipes with dedicated Nomads visuals update the existing zk_food atlas in place so cooking and PDA recipe coordinates remain stable.

Angles are read from tools/icon_render.ltx, icon_outfits.ltx and icon_headgear.ltx. An optional icon_angles.ltx in the same directory overrides earlier entries. Check coverage.json and the game log for missing resources before publishing. The staging directory can contain files from previous runs.

The batch uses tools/icon_visuals.ltx for camera angles shared by pickup mesh filename (without extension). Explicit section poses take precedence. This also handles quest copies of the same device.
