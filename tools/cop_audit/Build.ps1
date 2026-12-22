param(
    [Parameter(Mandatory=$true)][string]$Output
)
# Run from an x64 Native Tools Command Prompt for Visual Studio.
$ErrorActionPreference = 'Stop'
$repo = (Resolve-Path "$PSScriptRoot\..\..").Path
$core = Join-Path $repo 'src\xrCore'
$csc = "$env:windir\Microsoft.NET\Framework64\v4.0.30319\csc.exe"
$dir = [IO.Directory]::CreateDirectory($Output).FullName
Push-Location $dir
try {
    & $csc /nologo /out:CopIndex.exe "$repo\tools\updater\Archive.cs" "$PSScriptRoot\CopIndex.cs"
    if ($LASTEXITCODE) { throw 'Index reader compilation failed' }
    # Compile the existing bounded LZO decoder without the engine precompiled header.
    $code = [IO.File]::ReadAllText("$core\rt_lzo1x_d3.cpp").Replace('#include "stdafx.h"','#include <cstring>')
    [IO.File]::WriteAllText("$dir\decoder.cpp", $code)
    & cl.exe /nologo /O2 /LD "/I$core" decoder.cpp /link /export:lzo1x_decompress_dict_safe
    if ($LASTEXITCODE) { throw 'Decoder compilation failed' }
} finally {
    Pop-Location
}
