param(
    [Parameter(Mandatory)][string]$GnsHeaders,
    [string]$WindowsSdk='10.0.22621.0'
)
$ErrorActionPreference='Stop'
$root=(Resolve-Path "$PSScriptRoot\..\..").Path
& "$PSScriptRoot\PrepareSteam.ps1" -GnsHeaders $GnsHeaders -Root $root
$vswhere=Join-Path ([Environment]::GetFolderPath('ProgramFilesX86')) 'Microsoft Visual Studio\Installer\vswhere.exe'
$msbuild=& $vswhere -latest -products * -requires Microsoft.Component.MSBuild -find 'MSBuild\**\Bin\amd64\MSBuild.exe' | Select-Object -First 1
if (!$msbuild) { throw 'MSBuild not found' }
$old=$env:CL
try {
    $env:CL='/MP10'
    & $msbuild "$root\src\engine.sln" /m:3 /p:Configuration=DX11-AVX /p:Platform=x64 /p:PlatformToolset=v143 "/p:WindowsTargetPlatformVersion=$WindowsSdk" /v:minimal
    if ($LASTEXITCODE) { throw 'Steam and direct IP build failed' }
    Get-Item "$root\_build\_game\bin_dbg\NomadsDX11AVX.exe"
    & "$root\src\Nomads.Editor\Build.cmd"
    if ($LASTEXITCODE) { throw 'Nomads.Editor build failed' }
    Get-Item "$root\_build\_game\bin_dbg\Nomads.Editor.exe"
} finally { $env:CL=$old }
