$ErrorActionPreference = 'Stop'

$repoRoot = Split-Path -Parent $PSScriptRoot
$source = Join-Path $repoRoot 'target\i686-pc-windows-msvc\release\arcane_sdk_dll.dll'
$fallbackSource = Join-Path $repoRoot 'dist\EWSF.EWS'
$reporterSource = Join-Path $repoRoot 'target\i686-pc-windows-msvc\release\arcane-crash-reporter.exe'
$reporterFallbackSource = Join-Path $repoRoot 'dist\arcane-crash-reporter.exe'
$target = 'C:\Arcane\EWSF.EWS'
$backendTarget = 'C:\Arcane\arcane_sdk_dll.dll'
$reporterTarget = 'C:\Arcane\arcane-crash-reporter.exe'
$backup = 'C:\Arcane\EWSF.EWS.bak'
$log = Join-Path $repoRoot 'deploy-ewsf.log'
$minimumDllBytes = 1MB
$minimumReporterBytes = 32KB
$embeddedOnlyArtifacts = @(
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

function Resolve-ValidPayload {
    param(
        [string[]]$Candidates,
        [long]$MinimumBytes,
        [string]$Description
    )

    foreach ($candidate in $Candidates) {
        if (-not (Test-Path -LiteralPath $candidate)) {
            continue
        }

        $item = Get-Item -LiteralPath $candidate
        if ($item.Length -ge $MinimumBytes) {
            return $item
        }
    }

    throw "No valid $Description payload found. Checked $($Candidates -join ', ')"
}

function Copy-VerifiedPayload {
    param(
        [System.IO.FileInfo]$Payload,
        [string]$Destination
    )

    Copy-Item -LiteralPath $Payload.FullName -Destination $Destination -Force
    $sourceHash = (Get-FileHash -Algorithm SHA256 -LiteralPath $Payload.FullName).Hash
    $targetHash = (Get-FileHash -Algorithm SHA256 -LiteralPath $Destination).Hash
    if ($sourceHash -ne $targetHash) {
        throw "Arcane SDK deployment hash mismatch: $($Payload.FullName) -> $Destination"
    }
    Write-DeployLog "Deployed $($Payload.FullName) ($($Payload.Length) bytes, sha256=$sourceHash) to $Destination."
}

function Wait-ForClientExit {
    Write-DeployLog 'Waiting for Arcane.exe/localhost.exe/NostaleClientX.exe to exit before deploying EWSF.EWS.'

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

if (Test-Path -LiteralPath $target) {
    Copy-Item -LiteralPath $target -Destination $backup -Force
    Write-DeployLog 'Backed up current EWSF.EWS to EWSF.EWS.bak.'
}

$payload = Resolve-ValidPayload `
    -Candidates @($source, $fallbackSource) `
    -MinimumBytes $minimumDllBytes `
    -Description 'Arcane SDK DLL'
$reporterPayload = Resolve-ValidPayload `
    -Candidates @($reporterSource, $reporterFallbackSource) `
    -MinimumBytes $minimumReporterBytes `
    -Description 'Arcane crash reporter'

Copy-VerifiedPayload -Payload $payload -Destination $target
Copy-VerifiedPayload -Payload $payload -Destination $backendTarget
Copy-VerifiedPayload -Payload $reporterPayload -Destination $reporterTarget

foreach ($artifact in $embeddedOnlyArtifacts) {
    if (Test-Path -LiteralPath $artifact) {
        Remove-Item -LiteralPath $artifact -Force
        Write-DeployLog "Removed embedded-only artifact $artifact."
    }
}

foreach ($directory in $embeddedOnlyDirectories) {
    if (
        (Test-Path -LiteralPath $directory) -and
        -not (Get-ChildItem -LiteralPath $directory -Force | Select-Object -First 1)
    ) {
        Remove-Item -LiteralPath $directory -Force
        Write-DeployLog "Removed empty embedded-only directory $directory."
    }
}
