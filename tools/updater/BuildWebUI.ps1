param([string]$Archive)
$ErrorActionPreference='Stop'
function Find-WebUIToolchain($Instances, $Generators) {
    foreach ($vs in ($Instances | Sort-Object { [version]$_.installationVersion } -Descending)) {
        $major=([version]$vs.installationVersion).Major
        if ($major -lt 17) { continue }
        $generator=$Generators | Where-Object { $_ -like "Visual Studio $major *" } | Select-Object -First 1
        if ($generator) {
            return @('-G', $generator, '-A', 'x64', "-DCMAKE_GENERATOR_INSTANCE=$($vs.installationPath)")
        }
    }
    throw "No compatible Visual Studio C++ x64 installation and CMake generator. VS: $($Instances.installationVersion -join ', '); generators: $($Generators -join ', ')"
}
$vswhere=Join-Path ([Environment]::GetFolderPath('ProgramFilesX86')) 'Microsoft Visual Studio\Installer\vswhere.exe'
$instances=& $vswhere -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -format json -utf8 | ConvertFrom-Json
$capabilities=& cmake -E capabilities | ConvertFrom-Json
$toolchain=Find-WebUIToolchain $instances $capabilities.generators.name
Write-Host "WebUI toolchain: $toolchain"
$root=(Resolve-Path "$PSScriptRoot\..\..").Path
$version='150.0.26+g3457369+chromium-150.0.7871.323'
$name="cef_binary_$($version)_windows64_minimal.tar.xz"
$base="$root\_build"
$cef="$base\cef-$version"
New-Item -ItemType Directory -Force -Path $base | Out-Null
if (!$Archive) {
    $Archive="$base\$name"
    if (!(Test-Path -LiteralPath $Archive)) {
        Invoke-WebRequest -Uri ("https://cef-builds.spotifycdn.com/"+[Uri]::EscapeDataString($name)) -OutFile $Archive
    }
}
if ((Get-FileHash -LiteralPath $Archive -Algorithm SHA256).Hash -ne 'C9A56B734303C9958177CB2D64A8CFCA3995E19A28CBCFABE586A2D9E69E5AC9') {
    throw 'Unexpected CEF archive digest'
}
New-Item -ItemType Directory -Force -Path $cef | Out-Null
& tar.exe -xf $Archive -C $cef --strip-components 1
if ($LASTEXITCODE) { throw 'CEF extraction failed' }
function Invoke-WebUICMake {
    & cmake @args
    if ($LASTEXITCODE) { throw "CMake failed with $LASTEXITCODE" }
}
Invoke-WebUICMake -S $cef -B "$cef/build" @toolchain -DUSE_SANDBOX=OFF -DPROJECT_ARCH=x86_64 -DCEF_BUILD_TESTS=OFF
Invoke-WebUICMake --build "$cef/build" --target libcef_dll_wrapper --config Release --parallel 6
Invoke-WebUICMake -S "$root/src/WebUI" -B "$base/zoneos" @toolchain "-DCEF_ROOT=$cef"
Invoke-WebUICMake --build "$base/zoneos" --config Release
