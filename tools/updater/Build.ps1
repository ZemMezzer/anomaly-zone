param([switch]$Test, [switch]$Online, [string]$OnlineManifest = "$PSScriptRoot\base.json", [string]$Output = "$PSScriptRoot\..\..\_build\updater")
$ErrorActionPreference = 'Stop'
$csc = "$env:WINDIR\Microsoft.NET\Framework64\v4.0.30319\csc.exe"
$null = New-Item -ItemType Directory -Force -Path $Output
$common = @('/nologo','/optimize+','/codepage:65001','/r:System.IO.Compression.dll','/r:System.Web.Extensions.dll',"$PSScriptRoot\Update.cs","$PSScriptRoot\Archive.cs","$PSScriptRoot\ResourceFeed.cs")
$ui = @("$PSScriptRoot\Window.cs","$PSScriptRoot\Launcher.cs","$PSScriptRoot\Install.cs","$PSScriptRoot\Setup.cs",'/platform:x64',"/resource:$PSScriptRoot\base.json,base.json")
# ZoneOS Start icon from zone_desktop.dds (1220, 1100, 92 x 92).
if ($Online) {
    [byte[]]$key = if ($env:AZ_RESOURCE_KEY -match '^[0-9a-f]{64}$') { [Convert]::FromHexString($env:AZ_RESOURCE_KEY) } else { [Convert]::FromBase64String($env:AZ_RESOURCE_KEY) }
    if ($key.Length -ne 32) { throw "Expected a 32-byte AZ_RESOURCE_KEY" }
    $secretFile = [IO.Path]::GetTempFileName()
    $ui += "/resource:$secretFile,base.key","/resource:$OnlineManifest,online.json"
}
try {
if ($Online) { [IO.File]::WriteAllBytes($secretFile,$key) }
& $csc /target:winexe "/win32icon:$PSScriptRoot\AnomalyZone.ico" "/out:$Output\AnomalyZone.Update.exe" @common @ui
if ($LASTEXITCODE) { throw 'Updater compilation failed' }
} finally {
    if ($Online) {
        [Array]::Clear($key,0,$key.Length)
        Remove-Item -LiteralPath $secretFile
        $ui = $ui | Where-Object { $_ -ne "/resource:$secretFile,base.key" }
    }
}
if ($Test) {
    & $csc "/out:$Output\Tests.exe" @common @ui /main:Tests "$PSScriptRoot\Tests.cs"
    if ($LASTEXITCODE) { throw 'Test compilation failed' }
    & "$Output\Tests.exe"
    if ($LASTEXITCODE) { throw 'Tests failed' }
}
Get-FileHash -LiteralPath "$Output\AnomalyZone.Update.exe"
