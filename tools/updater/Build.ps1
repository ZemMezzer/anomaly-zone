param([switch]$Test, [string]$Output = "$PSScriptRoot\..\..\_build\updater")
$ErrorActionPreference = 'Stop'
$csc = "$env:WINDIR\Microsoft.NET\Framework64\v4.0.30319\csc.exe"
$null = New-Item -ItemType Directory -Force -Path $Output
$common = @('/nologo','/optimize+','/codepage:65001','/r:System.IO.Compression.dll','/r:System.Web.Extensions.dll',"$PSScriptRoot\Update.cs","$PSScriptRoot\Archive.cs")
# ZoneOS Start icon from zone_desktop.dds (1220, 1100, 92 x 92).
& $csc /target:winexe "/win32icon:$PSScriptRoot\AnomalyZone.ico" "/out:$Output\AnomalyZone.Update.exe" @common "$PSScriptRoot\Window.cs"
if ($LASTEXITCODE) { throw 'Updater compilation failed' }
if ($Test) {
    & $csc "/out:$Output\Tests.exe" @common "$PSScriptRoot\Tests.cs"
    if ($LASTEXITCODE) { throw 'Test compilation failed' }
    & "$Output\Tests.exe"
    if ($LASTEXITCODE) { throw 'Tests failed' }
}
Get-FileHash -LiteralPath "$Output\AnomalyZone.Update.exe"
