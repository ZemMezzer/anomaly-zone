param(
    [Parameter(Mandatory)][string]$GnsHeaders,
    [string]$Root = (Resolve-Path "$PSScriptRoot\..\..").Path
)
$ErrorActionPreference='Stop'
$include="$Root\3rd party\gns\include\steam"
$header="$GnsHeaders\isteamnetworkingsockets.h"
if (!(Select-String -LiteralPath $header -SimpleMatch '"SteamNetworkingSockets012"' -Quiet)) {
    throw 'Expected GameNetworkingSockets v1.5.1 headers'
}
# Use the v12 interface declaration for both transports, including SteamAPI_InitEx.
Copy-Item -LiteralPath $header -Destination "$include\isteamnetworkingsockets.h" -Force
# Avoid the engine ODE typedef collision in the staged SDK headers.
$types="$include\steamtypes.h"
$text=[IO.File]::ReadAllText($types).Replace('typedef signed char int8;', 'typedef signed char SteamSdkInt8;')
[IO.File]::WriteAllText($types,$text)
$types="$include\steamnetworkingtypes.h"
$text=[IO.File]::ReadAllText($types)
if (!$text.Contains('FnSteamNetConnectionStatusChanged')) { throw 'Expected the SDK 1.65 callback type' }
if (!$text.Contains('PFN_SteamNetConnectionStatusChanged')) {
    $alias='using PFN_SteamNetConnectionStatusChanged = FnSteamNetConnectionStatusChanged;'
    [IO.File]::AppendAllText($types,[Environment]::NewLine+$alias+[Environment]::NewLine)
}
