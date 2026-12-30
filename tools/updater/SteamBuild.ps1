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
    # /GL objects must be linked by the exact compiler that built xrEngine.
    # vcvars64 defaults to v145 on runners that also have v143 installed.
    $toolInfo = & $msbuild "$root\src\xrEngine\xrEngine.vcxproj" /nologo "/p:SolutionDir=$root/src/" /p:Configuration=ReleaseR4-AVX /p:Platform=x64 /p:PlatformToolset=v143 "/p:WindowsTargetPlatformVersion=$WindowsSdk" "-getProperty:VCToolsInstallDir,IncludePath,LibraryPath"
    if ($LASTEXITCODE) { throw 'Cannot resolve xrEngine toolchain' }
    $tools = ($toolInfo | Out-String | ConvertFrom-Json).Properties
    $bin = Join-Path $tools.VCToolsInstallDir 'bin\Hostx64\x64'
    Write-Host "Building Nomads.Editor with $bin"
    $oldInclude=$env:INCLUDE
    $oldLib=$env:LIB
    try {
        $env:INCLUDE=$tools.IncludePath
        $env:LIB=$tools.LibraryPath
        $sdkBin=Join-Path ([Environment]::GetFolderPath('ProgramFilesX86')) "Windows Kits\10\bin\$WindowsSdk\x64"
        if (!(Test-Path "$sdkBin\mt.exe")) { throw "Missing Windows SDK tools in $sdkBin" }
        & "$root\src\Nomads.Editor\Build.cmd" "$bin" "$sdkBin"
    } finally {
        $env:INCLUDE=$oldInclude
        $env:LIB=$oldLib
    }
    if ($LASTEXITCODE) { throw 'Nomads.Editor build failed' }
    Get-Item "$root\_build\_game\bin_dbg\Nomads.Editor.exe"
} finally { $env:CL=$old }
