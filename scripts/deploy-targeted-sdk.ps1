param(
    [Parameter(Mandatory=$true)]
    [string]$PayloadDirectory,

    [Parameter(Mandatory=$true)]
    [string]$GameFolder
)

$ErrorActionPreference = 'Stop'
Set-StrictMode -Version Latest

$payloadDirectory = (Resolve-Path -LiteralPath $PayloadDirectory).Path
$gameFolder = (Resolve-Path -LiteralPath $GameFolder).Path
$metadataPath = Join-Path $payloadDirectory 'sdk-target.json'
$clientExe = Join-Path $gameFolder 'Arcane.exe'

if (-not (Test-Path -LiteralPath $metadataPath -PathType Leaf)) {
    throw "SDK target metadata is missing: $metadataPath"
}
if (-not (Test-Path -LiteralPath $clientExe -PathType Leaf)) {
    throw "Target Arcane.exe is missing: $clientExe"
}

$metadata = Get-Content -Raw -LiteralPath $metadataPath | ConvertFrom-Json
$clientHash = (Get-FileHash -LiteralPath $clientExe -Algorithm SHA256).Hash
if ($clientHash -ne ([string]$metadata.client_sha256).ToUpperInvariant()) {
    throw "SDK payload fingerprint $($metadata.client_sha256) does not match $clientExe ($clientHash)"
}

$payloads = @(
    'EWSF.EWS',
    'arcane_sdk_dll.dll',
    'arcane-crash-reporter.exe'
)
foreach ($name in $payloads) {
    $source = Join-Path $payloadDirectory $name
    $target = Join-Path $gameFolder $name
    if (-not (Test-Path -LiteralPath $source -PathType Leaf)) {
        throw "SDK payload is missing: $source"
    }
    Copy-Item -LiteralPath $source -Destination $target -Force
    $sourceHash = (Get-FileHash -LiteralPath $source -Algorithm SHA256).Hash
    $targetHash = (Get-FileHash -LiteralPath $target -Algorithm SHA256).Hash
    if ($sourceHash -ne $targetHash) {
        throw "SDK deployment hash mismatch: $source -> $target"
    }
    Write-Host "Deployed $name sha256=$targetHash -> $gameFolder"
}

Write-Host "Target fingerprint verified against $clientExe sha256=$clientHash"
