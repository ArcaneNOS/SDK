$ErrorActionPreference = 'Stop'

$scriptDir = Split-Path -Parent $MyInvocation.MyCommand.Path
$repoRoot = Split-Path -Parent $scriptDir
$distDir = Join-Path $repoRoot 'dist'
$backendDll = Join-Path $repoRoot 'target\i686-pc-windows-msvc\release\arcane_sdk_dll.dll'
$reporter = Join-Path $repoRoot 'target\i686-pc-windows-msvc\release\arcane-crash-reporter.exe'
$ewsf = Join-Path $distDir 'EWSF.EWS'
$distBackendDll = Join-Path $distDir 'arcane_sdk_dll.dll'
$distReporter = Join-Path $distDir 'arcane-crash-reporter.exe'
$distManifest = Join-Path $distDir 'manifests\client.toml'
$distConfig = Join-Path $distDir 'config\arcane-sdk.toml'
$minimumDllBytes = 1MB
$minimumReporterBytes = 32KB

function Assert-ValidPayload {
    param(
        [string]$Path,
        [long]$MinimumBytes
    )

    if (-not (Test-Path -LiteralPath $Path)) {
        throw "Built payload is missing: $Path"
    }

    $item = Get-Item -LiteralPath $Path
    if ($item.Length -lt $MinimumBytes) {
        throw "Built payload is unexpectedly small: $($item.Length) bytes at $Path"
    }

    return $item
}

Push-Location $repoRoot
try {
    & cargo build -p arcane-sdk-dll -p arcane-crash-reporter --release --target i686-pc-windows-msvc
    if ($LASTEXITCODE -ne 0) {
        throw "cargo build failed with exit code $LASTEXITCODE"
    }

    $backendInfo = Assert-ValidPayload -Path $backendDll -MinimumBytes $minimumDllBytes
    $reporterInfo = Assert-ValidPayload -Path $reporter -MinimumBytes $minimumReporterBytes

    New-Item -ItemType Directory -Path $distDir -Force | Out-Null
    Copy-Item -LiteralPath $backendDll -Destination $ewsf -Force
    Copy-Item -LiteralPath $backendDll -Destination $distBackendDll -Force
    Copy-Item -LiteralPath $reporter -Destination $distReporter -Force

    $ewsfInfo = Assert-ValidPayload -Path $ewsf -MinimumBytes $minimumDllBytes
    $distBackendInfo = Assert-ValidPayload -Path $distBackendDll -MinimumBytes $minimumDllBytes
    $distReporterInfo = Assert-ValidPayload -Path $distReporter -MinimumBytes $minimumReporterBytes

    if ($ewsfInfo.Length -ne $backendInfo.Length) {
        throw "Packaged payload size mismatch: backend=$($backendInfo.Length) dist=$($ewsfInfo.Length)"
    }
    if ($distBackendInfo.Length -ne $backendInfo.Length) {
        throw "Packaged backend size mismatch: backend=$($backendInfo.Length) distBackend=$($distBackendInfo.Length)"
    }
    if ($distReporterInfo.Length -ne $reporterInfo.Length) {
        throw "Packaged reporter size mismatch: reporter=$($reporterInfo.Length) distReporter=$($distReporterInfo.Length)"
    }

    Write-Host "Built dual-client SDK DLL $backendDll ($($backendInfo.Length) bytes)"
    Write-Host "Copied loader payload to $ewsf"
    Write-Host "Copied backend payload to $distBackendDll"
    Write-Host "Copied crash reporter to $distReporter ($($distReporterInfo.Length) bytes)"

    foreach ($embeddedOnlyArtifact in @($distManifest, $distConfig)) {
        if (Test-Path -LiteralPath $embeddedOnlyArtifact) {
            Remove-Item -LiteralPath $embeddedOnlyArtifact -Force
            Write-Host "Removed embedded-only artifact from dist: $embeddedOnlyArtifact"
        }
    }

    foreach ($embeddedOnlyDirectory in @((Split-Path -Parent $distManifest), (Split-Path -Parent $distConfig))) {
        if (
            (Test-Path -LiteralPath $embeddedOnlyDirectory) -and
            -not (Get-ChildItem -LiteralPath $embeddedOnlyDirectory -Force | Select-Object -First 1)
        ) {
            Remove-Item -LiteralPath $embeddedOnlyDirectory -Force
            Write-Host "Removed empty embedded-only directory from dist: $embeddedOnlyDirectory"
        }
    }
} finally {
    Pop-Location
}
