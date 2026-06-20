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
        Source = $resolvedSource
        Target = 'C:\Arcane\arcane_sdk_dll.dll'
    }
)

$legacyArtifacts = @(
    'C:\Arcane\arcane_sdk_dll.pdb',
    'C:\Arcane\arcane_splash_helper.exe',
    'C:\Arcane\manifests\client.toml',
    'C:\Arcane\config\arcane-sdk.toml'
)
$embeddedOnlyDirectories = @(
    'C:\Arcane\manifests',
    'C:\Arcane\config'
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

function Wait-ForClientExit {
    Write-DeployLog 'Waiting for Arcane.exe/localhost.exe/NostaleClientX.exe to exit before deploying Arcane SDK artifacts.'

    while (
        (Get-Process Arcane -ErrorAction SilentlyContinue) -or
        (Get-Process localhost -ErrorAction SilentlyContinue) -or
        (Get-Process NostaleClientX -ErrorAction SilentlyContinue)
    ) {
        Start-Sleep -Milliseconds 750
    }
}

Wait-ForClientExit
Start-Sleep -Milliseconds 500

foreach ($item in $copies) {
    $sourceInfo = Assert-ValidPayload -Path $item.Source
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

foreach ($directory in $embeddedOnlyDirectories) {
    if (
        (Test-Path -LiteralPath $directory) -and
        -not (Get-ChildItem -LiteralPath $directory -Force | Select-Object -First 1)
    ) {
        Remove-Item -LiteralPath $directory -Force
        Write-DeployLog "Removed empty embedded-only directory $directory"
    }
}

Write-DeployLog 'Arcane SDK deployment finished.'
