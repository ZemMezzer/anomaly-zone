# PowerShell 7. Run with Steam closed and LAN hosting available for Party.
# Uses fresh profiles under a unique folder. The source installation is read-only.
param(
    [Parameter(Mandatory)][string]$Client,
    [ValidateSet("Lab","Party")][string]$Scenario="Lab"
)
$ErrorActionPreference="Stop"
$repo=(Resolve-Path "$PSScriptRoot/../..").Path
$Client=(Resolve-Path $Client).Path
$exe="AnomalyDX11AVX.exe"
$build="$repo/_build/_game/bin_dbg/$exe"
if(!(Test-Path $build)){throw "Build DX11-AVX first"}
if(Get-Process steam -ErrorAction Ignore){throw "Run this LAN test with Steam closed"}
$base=Join-Path ([IO.Path]::GetTempPath()) ("RecoveryQA-"+[guid]::NewGuid())
$encoding=[Text.Encoding]::GetEncoding(1251)
Write-Host "Test directory: $base"
function Add-RecoveryProbe($path,$needle,$probe){
    $s=[IO.File]::ReadAllText($path,$encoding)
    if(!$s.Contains($needle)){throw "Missing probe location $needle"}
    $extra=[IO.File]::ReadAllText("$PSScriptRoot/recovery_$probe.lua")
    [IO.File]::WriteAllText($path,$s.Replace($needle,($needle+"`n"+$extra+"`n")),$encoding)
}
function Start-RecoveryTest($role){
    $d="$base/$role"
    New-Item -ItemType Directory -Path "$d/appdata/savedgames","$d/appdata/zone_characters","$d/appdata/screenshots" | Out-Null
    Copy-Item -LiteralPath "$Client/bin","$Client/gamedata","$Client/fsgame.ltx","$Client/commandline.txt" -Destination $d -Recurse
    Copy-Item "$Client/*.mhr" $d
    Copy-Item "$repo/xrRazom/gamedata/*" "$d/gamedata" -Recurse -Force
    Copy-Item $build "$d/bin" -Force
    New-Item -ItemType Junction -Path "$d/db" -Target "$Client/db" | Out-Null
    $cfg=Get-Content "$Client/appdata/user.ltx" -Encoding ansi
    $options=@{xrr_host_session="off";xrr_player_name="Test$role";xrr_host_steam="off";xrr_host_lan_port=37946;
        xrr_voice_enable="off";keypress_on_start="off";rs_screenmode="windowed";vid_mode="1024x768";g_always_active="on"}
    foreach($k in $options.Keys){$cfg=$cfg -replace "^$k .*","$k $($options[$k])"}
    $cfg|Set-Content "$d/appdata/user.ltx" -Encoding ansi
    $scripts="$d/gamedata/scripts"
    $peer=$role -eq "peer"
    if($peer){
        Add-RecoveryProbe "$scripts/xrr_menu.script" "orig_update(self, ...)" connect
        Add-RecoveryProbe "$scripts/modxml_zone_worlds.script" "function ZoneBrowser:Update()" select
    }else{
        Add-RecoveryProbe "$scripts/xrr_menu.script" "orig_update(self, ...)" menu
    }
    $test=if($Scenario -eq "Lab"){
        [IO.File]::ReadAllText("$PSScriptRoot/recovery_matrix.lua")+"`n"+[IO.File]::ReadAllText("$PSScriptRoot/recovery_lab.lua")
    }else{
        [IO.File]::ReadAllText("$PSScriptRoot/recovery_party.lua").Replace("ISPEER",$peer.ToString().ToLowerInvariant())
    }
    [IO.File]::AppendAllText("$scripts/zone_freeplay.script","`n"+$test+"`n",$encoding)
    $env:ALSOFT_DRIVERS="null"
    Start-Process -WindowStyle Hidden -FilePath "$d/bin/$exe" -WorkingDirectory $d -ArgumentList "-skiplogo -nointro -no_focus" -PassThru
}
function Read-RecoveryLog($role){
    $log=Get-ChildItem "$base/$role/appdata/logs" -Filter "anomaly*.log" -ErrorAction Ignore|Select-Object -First 1
    if($log){Get-Content -LiteralPath $log.FullName -Encoding ansi -Raw}
}
$server=Start-RecoveryTest host
if($Scenario -eq "Party"){
    $deadline=[datetime]::Now.AddMinutes(3)
    while((Read-RecoveryLog host) -notmatch 'LAN listen socket on port 37946: OK'){
        if($server.HasExited -or [datetime]::Now -gt $deadline){throw "Host did not start"}
        Start-Sleep -Seconds 2
    }
    $clientProcess=Start-RecoveryTest peer
    if(!$clientProcess.WaitForExit(240000) -or (Read-RecoveryLog peer) -notmatch '\[TeamQA\] PEER PASS'){throw "Peer failed"}
    $expected='\[TeamQA\] HOST PASS'
}else{
    $expected='\[LabQA\] PASS'
}
if(!$server.WaitForExit(300000)){throw "Host timeout"}
$text=Read-RecoveryLog host
$text -split "`n"|Where-Object {$_ -match 'LabQA|TeamQA|RecoveryQA\] cases'}
if($text -notmatch $expected){throw "Host failed"}
