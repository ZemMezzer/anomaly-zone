# Fetch the exact resource manifest approved for this engine revision.
param([string]$PacketFile, [string]$Output = "$PSScriptRoot/../../_build/online.json")
$ErrorActionPreference = 'Stop'
[byte[]]$key = if ($env:AZ_RESOURCE_KEY -match '^[0-9a-f]{64}$') { [Convert]::FromHexString($env:AZ_RESOURCE_KEY) } else { [Convert]::FromBase64String($env:AZ_RESOURCE_KEY) }
if ($key.Length -ne 32) { throw 'Set AZ_RESOURCE_KEY to the same Base64 encoded 32 bytes as in resources.' }
$prefix = [Convert]::ToHexString([Security.Cryptography.SHA256]::HashData($key)).Substring(0,16).ToLowerInvariant()
$hash = (Get-Content -Raw "$PSScriptRoot/online.sha256").Trim()
if ($hash -cnotmatch '^[0-9a-f]{64}$') { throw 'Invalid manifest pin' }
$url = "https://github.com/ZemMezzer/anomaly-zone-releases/releases/download/base-v1/$prefix-$hash.azg"
if ($PacketFile) {
    $packet = [IO.File]::ReadAllBytes($PacketFile)
} else {
$client = [Net.Http.HttpClient]::new()
$client.MaxResponseContentBufferSize = 1MB
try {
    $packet = $client.GetByteArrayAsync($url).GetAwaiter().GetResult()
} catch {
    throw 'Resource manifest unavailable. Check the published base-v1 release, online.sha256 and matching AZ_RESOURCE_KEY.'
} finally { $client.Dispose() }
}
if ($packet.Length -le 28) { throw 'Truncated manifest' }
$plain = [byte[]]::new($packet.Length-28)
$cipher = [byte[]]::new($plain.Length)
[Array]::Copy($packet,28,$cipher,0,$cipher.Length)
$aes = [Security.Cryptography.AesGcm]::new($key,16)
try {
    $aes.Decrypt([byte[]]$packet[0..11],$cipher,[byte[]]$packet[12..27],$plain)
} finally { $aes.Dispose() }
if ([Convert]::ToHexString([Security.Cryptography.SHA256]::HashData($plain)) -ne $hash) {
    throw 'Unexpected online manifest'
}
$null = New-Item -ItemType Directory -Force -Path (Split-Path $Output)
[IO.File]::WriteAllBytes($Output,$plain)
