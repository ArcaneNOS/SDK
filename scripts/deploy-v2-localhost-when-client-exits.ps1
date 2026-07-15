param(
    [string]$SourceDirectory = 'C:\Users\Erwann\Documents\SDK\dist-v2-localhost',
    [string]$TargetDirectory = 'C:\ArcaneLocalhost',
    [string]$LogFile = 'C:\Users\Erwann\Documents\SDK\deploy-v2-localhost.log'
)

$ErrorActionPreference = 'Stop'
Set-StrictMode -Version Latest

$artifactNames = @(
    'EWSF.EWS',
    'EWSF.stock',
    'arcane_sdk_dll.dll',
    'arcane-sdk-host.exe',
    'arcane-sdk.toml',
    'MotionEmoteConfig.ini',
    'sdk-v2-target.json'
)

function Write-DeployLog {
    param([string]$Message)

    $timestamp = Get-Date -Format 'yyyy-MM-dd HH:mm:ss'
    Add-Content -LiteralPath $LogFile -Value "[$timestamp] $Message"
}

function Test-TargetImagesStopped {
    return -not (Get-Process -Name Arcane, arcane-sdk-host -ErrorAction SilentlyContinue)
}

foreach ($name in $artifactNames) {
    $source = Join-Path $SourceDirectory $name
    if (-not (Test-Path -LiteralPath $source -PathType Leaf)) {
        throw "Missing v2 deployment artifact: $source"
    }
}
if (-not (Test-Path -LiteralPath $TargetDirectory -PathType Container)) {
    throw "ArcaneLocalhost target is missing: $TargetDirectory"
}

$metadataPath = Join-Path $SourceDirectory 'sdk-v2-target.json'
$targetExecutable = Join-Path $TargetDirectory 'Arcane.exe'
if (-not (Test-Path -LiteralPath $targetExecutable -PathType Leaf)) {
    throw "ArcaneLocalhost executable is missing: $targetExecutable"
}
$metadata = Get-Content -Raw -LiteralPath $metadataPath | ConvertFrom-Json
$targetExecutableHash = (Get-FileHash -LiteralPath $targetExecutable -Algorithm SHA256).Hash
if ($null -eq $metadata.client -or
    [string]$metadata.client.sha256 -ne $targetExecutableHash) {
    throw "SDK target mismatch: build=$($metadata.client.sha256) localhost=$targetExecutableHash"
}

Write-DeployLog "Waiting for Arcane.exe and arcane-sdk-host.exe to exit."
while (-not (Test-TargetImagesStopped)) {
    Start-Sleep -Milliseconds 750
}
Start-Sleep -Milliseconds 500

foreach ($name in $artifactNames) {
    $source = Join-Path $SourceDirectory $name
    $target = Join-Path $TargetDirectory $name
    $temporary = "$target.codex-new"
    Copy-Item -LiteralPath $source -Destination $temporary -Force
    Move-Item -LiteralPath $temporary -Destination $target -Force
    $sourceHash = (Get-FileHash -LiteralPath $source -Algorithm SHA256).Hash
    $targetHash = (Get-FileHash -LiteralPath $target -Algorithm SHA256).Hash
    if ($sourceHash -ne $targetHash) {
        throw "Deployment hash mismatch for $name"
    }
    Write-DeployLog "Deployed $name sha256=$targetHash"
}

Write-DeployLog 'Arcane SDK v2 localhost deployment finished.'
