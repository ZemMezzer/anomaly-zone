#pragma once

// Freeplay's short-lived first-person camera rig has no network identity.
inline bool xrr_local_camera_body(pcstr section)
{
    return section && xr_strcmp(section, "zone_camera_body") == 0;
}
