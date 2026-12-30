param(
    [Parameter(Mandatory)][string]$Folder,
    [Parameter(Mandatory)][string]$Version,
    [Parameter(Mandatory)][string]$Commit,
    [Parameter(Mandatory)][string]$RunUrl,
    [switch]$CheckOnly
)
$ErrorActionPreference = 'Stop'
$repo = 'ZemMezzer/anomaly-zone'
$api = "https://api.github.com/repos/$repo"
$tag = "client-$Version"
if ($Version -cnotmatch '\A(0|[1-9]\d{0,8})(\.(0|[1-9]\d{0,8})){2}\z' -or $Commit -cnotmatch '\A[a-f0-9]{40}\z') {
    throw 'Invalid release identity'
}
$manifest = Get-Content -LiteralPath "$Folder/client.json" -Raw | ConvertFrom-Json
if ($manifest.version -cne $Version -or $manifest.commit -cne $Commit -or $manifest.format -ne 2 -or $manifest.resourceFeed -ne 1) {
    throw 'The build does not match the tag'
}
$packs = @($manifest.packs.PSObject.Properties.Name)
if (!$packs.Count -or ($packs | Where-Object { $_ -cnotmatch '^runtime-[0-9]{2}\.zip$' })) {
    throw 'Unexpected package name'
}
$names = $packs + @('Nomads.Update.exe','client.json','SHA256SUMS')
$hashes = @{}
foreach ($name in $names) {
    $file = Get-Item -LiteralPath "$Folder/$name"
    $hashes[$name] = (Get-FileHash -LiteralPath $file.FullName).Hash.ToLowerInvariant()
}
$sums = Get-Content -LiteralPath "$Folder/SHA256SUMS"
if ($sums.Count -ne $names.Count-1) { throw 'Invalid checksum list' }
foreach ($name in $names) {
    if ($name -ne 'SHA256SUMS' -and "$($hashes[$name])  $name" -cnotin $sums) { throw "Invalid checksum for $name" }
}
if ($CheckOnly) { Write-Host "Verified $($names.Count) assets for $tag"; return }
if (!$env:GH_TOKEN) { throw 'Missing GitHub token' }
$headers = @{ Authorization="Bearer $env:GH_TOKEN"; Accept='application/vnd.github+json'; 'User-Agent'='anomaly-zone-ci' }
function Invoke-ReleaseApi([string]$Path, [string]$Method='Get', $Payload=$null) {
    $options = @{ Uri="$api/$Path"; Method=$Method; Headers=$headers; MaximumRedirection=0 }
    if ($Payload) {
        $options.Body = ConvertTo-Json -InputObject $Payload -Compress
        $options.ContentType = 'application/json'
    }
    Invoke-RestMethod @options
}
$source = Invoke-ReleaseApi "commits/$Version"
if ($source.sha -ne $Commit) { throw 'Source tag has moved' }
$latest = Invoke-ReleaseApi 'releases/latest'
if ($latest.tag_name -notmatch '^client-(\d+\.\d+\.\d+)$') { throw 'Unexpected latest release tag' }
if ([version]$Matches[1] -gt [version]$Version) { throw 'Cannot supersede a newer release' }
$release = Invoke-ReleaseApi 'releases?per_page=100' | ForEach-Object { $_ } | Where-Object tag_name -eq $tag
$notes = @"
## Scenario editor preview

Run the updated **Nomads.Update.exe** to install **Nomads/bin/Nomads.Editor.exe**. Older launchers can still update the game and skip the editor. Right-click a surface to add an event, an entity or the player start. F5 starts a separate test expedition.

The accompanying resource update also changes regular expeditions. Story quest offers are disabled and Fanatic no longer spawns in new games. Back up existing saves before updating. Task actions currently display notifications and placed props are visible only in the editor.

## Installation

Close the game and keep Steam open. If upgrading, rename the existing **AnomalyZone** folder to **Nomads** first. Put **Nomads.Update.exe** next to **Stalker-COP.exe** in the classic Steam installation with Russian localization. Run it once and allow 22 GB of free space. Click **Play** in Steam to open the launcher and check for updates. To restore the original game, verify the game files in Steam.

If switching from the old external installation, clear the previous Steam launch override. The new installation uses its own Nomads folder. Back up your saves before switching.

[Setup and recovery](https://github.com/ZemMezzer/anomaly-zone/blob/$Commit/tools/updater/README.md)

[Client CI]($RunUrl) · Unsigned updater SHA-256

$($hashes['Nomads.Update.exe'])
"@
if (!$release) {
    $release = Invoke-ReleaseApi 'releases' Post @{ tag_name=$tag; target_commitish=$Commit; name="Nomads $Version"; body=$notes; draft=$true; prerelease=$false }
}
if ($release.target_commitish -ne $Commit -or $release.prerelease) { throw 'Release identity conflict' }
foreach ($name in $names) {
    $old = $release.assets | Where-Object name -eq $name
    if ($old) {
        if ($old.digest -ne "sha256:$($hashes[$name])") { throw "Existing asset differs: $name" }
        continue
    }
    if (!$release.draft) { throw 'Cannot modify a published release' }
    $url = "https://uploads.github.com/repos/$repo/releases/$($release.id)/assets?name=$name"
    $asset = Invoke-RestMethod -Method Post -Uri $url -Headers $headers -InFile "$Folder/$name" -ContentType 'application/octet-stream' -MaximumRedirection 0 -TimeoutSec 300
    if ($asset.digest -ne "sha256:$($hashes[$name])") { throw "Upload failed verification: $name" }
    Write-Host "Uploaded $name"
}
if ($release.draft) {
    $release = Invoke-ReleaseApi "releases/$($release.id)" Patch @{ draft=$false; prerelease=$false; make_latest='true' }
}
if ((Invoke-ReleaseApi 'releases/latest').tag_name -ne $tag) { throw 'Latest release verification failed' }
Write-Host $release.html_url
