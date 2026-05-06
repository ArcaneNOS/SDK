$ErrorActionPreference = 'Stop'

$repoRoot = Split-Path -Parent $PSScriptRoot
$log = Join-Path $repoRoot 'deploy-arcane-sdk.log'
$minimumPayloadBytes = 1MB
$backendDll = Join-Path $repoRoot 'target\i686-pc-windows-msvc\release\arcane_sdk_dll.dll'
$distPayload = Join-Path $repoRoot 'dist\EWSF.EWS'
$resolvedSource = if (Test-Path -LiteralPath $backendDll) { $backendDll } else { $distPayload }
$copies = @(
    @{
        Source = $resolvedSource
        Target = 'C:\Arcane\EWSF.EWS'
    },
    @{
        Source = Join-Path $repoRoot 'manifests\client.toml'
        Target = 'C:\Arcane\manifests\client.toml'
    }
)

$legacyArtifacts = @(
    'C:\Arcane\arcane_sdk_dll.dll',
    'C:\Arcane\arcane_sdk_dll.pdb',
    'C:\Arcane\arcane_splash_helper.exe'
)

function Write-DeployLog {
    param([string]$Message)

    $timestamp = Get-Date -Format 'yyyy-MM-dd HH:mm:ss'
    Add-Content -LiteralPath $log -Value "[$timestamp] $Message"
}

function Assert-ValidPayload {
    param([string]$Path)

    if (-not (Test-Path -LiteralPath $Path)) {
        throw "Arcane SDK payload is missing: $Path"
    }

    $item = Get-Item -LiteralPath $Path
    if ($item.Length -lt $minimumPayloadBytes) {
        throw "Arcane SDK payload is unexpectedly small ($($item.Length) bytes): $Path"
    }

    return $item
}

function Assert-ExistingFile {
    param([string]$Path)

    if (-not (Test-Path -LiteralPath $Path)) {
        throw "Required Arcane SDK file is missing: $Path"
    }

    return Get-Item -LiteralPath $Path
}

Write-DeployLog 'Waiting for localhost.exe to exit before deploying Arcane SDK artifacts.'

while (Get-Process localhost -ErrorAction SilentlyContinue) {
    Start-Sleep -Milliseconds 750
}

Start-Sleep -Milliseconds 500

foreach ($item in $copies) {
    $sourceInfo = if ($item.Target -like '*.EWS') {
        Assert-ValidPayload -Path $item.Source
    } else {
        Assert-ExistingFile -Path $item.Source
    }
    $targetDirectory = Split-Path -Parent $item.Target
    if (-not (Test-Path -LiteralPath $targetDirectory)) {
        New-Item -ItemType Directory -Path $targetDirectory -Force | Out-Null
    }
    Copy-Item -LiteralPath $item.Source -Destination $item.Target -Force
    Write-DeployLog "Deployed $($item.Source) ($($sourceInfo.Length) bytes) -> $($item.Target)"
}

foreach ($artifact in $legacyArtifacts) {
    if (Test-Path -LiteralPath $artifact) {
        Remove-Item -LiteralPath $artifact -Force
        Write-DeployLog "Removed legacy artifact $artifact"
    }
}

Write-DeployLog 'Arcane SDK deployment finished.'
