$ErrorActionPreference = 'Stop'

$repoRoot = Split-Path -Parent $PSScriptRoot
$source = Join-Path $repoRoot 'target\i686-pc-windows-msvc\release\arcane_sdk_dll.dll'
$fallbackSource = Join-Path $repoRoot 'dist\EWSF.EWS'
$target = 'C:\Arcane\EWSF.EWS'
$backendTarget = 'C:\Arcane\arcane_sdk_dll.dll'
$backup = 'C:\Arcane\EWSF.EWS.bak'
$log = Join-Path $repoRoot 'deploy-ewsf.log'
$minimumPayloadBytes = 1MB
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
    foreach ($candidate in @($source, $fallbackSource)) {
        if (-not (Test-Path -LiteralPath $candidate)) {
            continue
        }

        $item = Get-Item -LiteralPath $candidate
        if ($item.Length -ge $minimumPayloadBytes) {
            return $item
        }
    }

    throw "No valid Arcane SDK payload found. Checked $source and $fallbackSource"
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

$payload = Resolve-ValidPayload
Copy-Item -LiteralPath $payload.FullName -Destination $target -Force
Write-DeployLog "Deployed $($payload.FullName) ($($payload.Length) bytes) to C:\\Arcane\\EWSF.EWS."
Copy-Item -LiteralPath $payload.FullName -Destination $backendTarget -Force
Write-DeployLog "Deployed $($payload.FullName) ($($payload.Length) bytes) to C:\\Arcane\\arcane_sdk_dll.dll."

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
