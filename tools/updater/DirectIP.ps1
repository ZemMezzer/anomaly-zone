#Requires -Version 5.1
param([Parameter(Mandatory)][string]$GnsSource,[string]$WindowsSdk='10.0.22621.0')
$ErrorActionPreference='Stop'
$repo=(Resolve-Path "$PSScriptRoot\..\..").Path
$root="$repo\_build\direct-ip"
$source=(Resolve-Path "$GnsSource\include\steam").Path
if (!(Test-Path "$source\steamnetworkingsockets.h")) { throw 'Use GameNetworkingSockets v1.5.1' }
if (Test-Path $root) { throw 'Archive the previous _build\direct-ip directory before rebuilding' }
foreach ($dir in 'src','sdk','3rd party') {
    & robocopy "$repo\$dir" "$root\$dir" /E /XD .git "$repo\3rd party\steamworks" "$repo\3rd party\gns\include" /XF .git /NFL /NDL /NJH /NJS /R:1 /W:1
    if ($LASTEXITCODE -ge 8) { throw "Cannot stage $dir" }
}
# Apply to the disposable tree only. The regular build keeps both transports.
Push-Location $root
try {
    & git apply --no-index --ignore-space-change "$PSScriptRoot\direct-ip.patch"
    if ($LASTEXITCODE) { throw 'Update the direct IP patch for this revision' }
} finally { Pop-Location }
foreach ($project in 'xrGame\xrGame','xrGame\xrRazom\xrRazom','xrEngine\xrEngine') {
    $path="$root\src\$project.vcxproj"
    $xml=[IO.File]::ReadAllText($path).Replace('steam_api64.lib;','').Replace('STEAMNETWORKINGSOCKETS_STEAMAPI;','').Replace('STEAMNETWORKINGSOCKETS_STANDALONELIB;','')
    [IO.File]::WriteAllText($path,$xml)
}
$dest="$root\3rd party\gns\include\steam"
$null=New-Item -ItemType Directory -Force -Path $dest
foreach ($h in Get-ChildItem -LiteralPath $source -Filter '*.h') {
    $text=[IO.File]::ReadAllText($h.FullName)
    # Avoid the legacy ODE int8 typedef.
    if ($h.Name -eq 'steamtypes.h') { $text=$text.Replace('typedef signed char int8;','typedef signed char GNS_int8;') }
    [IO.File]::WriteAllText("$dest\$($h.Name)",$text)
}
$msbuild=& "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe" -latest -products * -requires Microsoft.Component.MSBuild -find 'MSBuild\**\Bin\amd64\MSBuild.exe' | Select-Object -First 1
if (!$msbuild) { throw 'MSBuild not found' }
$old=$env:CL
try {
    $env:CL='/MP10'
    & $msbuild "$root\src\engine.sln" /m:3 /p:Configuration=DX11-AVX /p:Platform=x64 /p:PlatformToolset=v143 "/p:WindowsTargetPlatformVersion=$WindowsSdk" /v:minimal
    if ($LASTEXITCODE) { throw 'Compilation failed' }
    Get-Item "$root\_build\_game\bin_dbg\AnomalyDX11AVX.exe"
} finally { $env:CL=$old }
