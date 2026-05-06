$ErrorActionPreference = 'Stop'

$repoRoot = Split-Path -Parent $PSScriptRoot
$source = Join-Path $repoRoot 'target\i686-pc-windows-msvc\release\arcane_sdk_dll.dll'
$fallbackSource = Join-Path $repoRoot 'dist\EWSF.EWS'
$target = 'C:\Arcane\EWSF.EWS'
$backup = 'C:\Arcane\EWSF.EWS.bak'
$manifestSource = Join-Path $repoRoot 'manifests\client.toml'
$manifestTarget = 'C:\Arcane\manifests\client.toml'
$log = Join-Path $repoRoot 'deploy-ewsf.log'
$minimumPayloadBytes = 1MB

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

Write-DeployLog 'Waiting for localhost.exe to exit before deploying EWSF.EWS.'

while (Get-Process localhost -ErrorAction SilentlyContinue) {
    Start-Sleep -Milliseconds 750
}

Start-Sleep -Milliseconds 500

if (Test-Path -LiteralPath $target) {
    Copy-Item -LiteralPath $target -Destination $backup -Force
    Write-DeployLog 'Backed up current EWSF.EWS to EWSF.EWS.bak.'
}

$payload = Resolve-ValidPayload
Copy-Item -LiteralPath $payload.FullName -Destination $target -Force
Write-DeployLog "Deployed $($payload.FullName) ($($payload.Length) bytes) to C:\\Arcane\\EWSF.EWS."

if (-not (Test-Path -LiteralPath $manifestSource)) {
    throw "Client manifest is missing: $manifestSource"
}

$manifestDirectory = Split-Path -Parent $manifestTarget
if (-not (Test-Path -LiteralPath $manifestDirectory)) {
    New-Item -ItemType Directory -Path $manifestDirectory -Force | Out-Null
}

Copy-Item -LiteralPath $manifestSource -Destination $manifestTarget -Force
Write-DeployLog "Deployed $manifestSource to $manifestTarget."
