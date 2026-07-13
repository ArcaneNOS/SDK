param(
    [string]$ClientExe = 'C:\Arcane\Arcane.exe',
    [string]$OutputDirectory = ''
)

$ErrorActionPreference = 'Stop'
Set-StrictMode -Version Latest

$scriptDir = Split-Path -Parent $MyInvocation.MyCommand.Path
$repoRoot = Split-Path -Parent $scriptDir
$distDir = if ([string]::IsNullOrWhiteSpace($OutputDirectory)) {
    Join-Path $repoRoot 'dist'
} elseif ([System.IO.Path]::IsPathRooted($OutputDirectory)) {
    $OutputDirectory
} else {
    Join-Path $repoRoot $OutputDirectory
}
$backendDll = Join-Path $repoRoot 'target\i686-pc-windows-msvc\release\arcane_sdk_dll.dll'
$reporter = Join-Path $repoRoot 'target\i686-pc-windows-msvc\release\arcane-crash-reporter.exe'
$ewsf = Join-Path $distDir 'EWSF.EWS'
$distBackendDll = Join-Path $distDir 'arcane_sdk_dll.dll'
$distReporter = Join-Path $distDir 'arcane-crash-reporter.exe'
$distManifest = Join-Path $distDir 'manifests\client.toml'
$distConfig = Join-Path $distDir 'config\arcane-sdk.toml'
$distTargetMetadata = Join-Path $distDir 'sdk-target.json'
$minimumDllBytes = 1MB
$minimumReporterBytes = 32KB

function New-TargetManifest {
    param(
        [Parameter(Mandatory=$true)]
        [string]$SourceManifest,

        [Parameter(Mandatory=$true)]
        [string]$Executable,

        [Parameter(Mandatory=$true)]
        [string]$Destination
    )

    if (-not (Test-Path -LiteralPath $Executable -PathType Leaf)) {
        throw "Target client executable is missing: $Executable"
    }

    $executableInfo = Get-Item -LiteralPath $Executable
    $executableHash = (Get-FileHash -LiteralPath $Executable -Algorithm SHA256).Hash
    $executableName = $executableInfo.Name.Replace('"', '\"')
    $fileVersion = ([string]$executableInfo.VersionInfo.FileVersion).Replace('"', '\"')
    $manifest = Get-Content -Raw -LiteralPath $SourceManifest
    $fingerprintMatch = [regex]::Match(
        $manifest,
        '(?ms)^\[fingerprint\]\s*\r?\n.*?(?=^\[|\z)'
    )
    if (-not $fingerprintMatch.Success) {
        throw "Manifest has no [fingerprint] section: $SourceManifest"
    }

    $fingerprint = $fingerprintMatch.Value
    $replacements = [ordered]@{
        executable_name = "executable_name = `"$executableName`""
        file_version = "file_version = `"$fileVersion`""
        sha256 = "sha256 = `"$executableHash`""
        disk_size = "disk_size = $($executableInfo.Length)"
    }
    foreach ($entry in $replacements.GetEnumerator()) {
        $pattern = "(?m)^$([regex]::Escape($entry.Key))\s*=.*$"
        if (-not [regex]::IsMatch($fingerprint, $pattern)) {
            throw "Manifest fingerprint is missing '$($entry.Key)': $SourceManifest"
        }
        $fingerprint = [regex]::Replace($fingerprint, $pattern, $entry.Value, 1)
    }

    $targetManifest = $manifest.Substring(0, $fingerprintMatch.Index) +
        $fingerprint +
        $manifest.Substring($fingerprintMatch.Index + $fingerprintMatch.Length)
    [System.IO.File]::WriteAllText(
        $Destination,
        $targetManifest,
        [System.Text.UTF8Encoding]::new($false)
    )

    return [pscustomobject]@{
        Path = $Executable
        Name = $executableInfo.Name
        FileVersion = $fileVersion
        Length = [int64]$executableInfo.Length
        Sha256 = $executableHash
    }
}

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
$previousEmbeddedManifest = $env:ARCANE_SDK_EMBEDDED_MANIFEST
$temporaryManifest = Join-Path $env:TEMP "arcane-sdk-manifest-$([guid]::NewGuid().ToString('N')).toml"
try {
    $target = New-TargetManifest `
        -SourceManifest (Join-Path $repoRoot 'manifests\client.toml') `
        -Executable $ClientExe `
        -Destination $temporaryManifest
    $env:ARCANE_SDK_EMBEDDED_MANIFEST = $temporaryManifest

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
    $sdkHash = (Get-FileHash -LiteralPath $distBackendDll -Algorithm SHA256).Hash

    if ($ewsfInfo.Length -ne $backendInfo.Length) {
        throw "Packaged payload size mismatch: backend=$($backendInfo.Length) dist=$($ewsfInfo.Length)"
    }
    if ($distBackendInfo.Length -ne $backendInfo.Length) {
        throw "Packaged backend size mismatch: backend=$($backendInfo.Length) distBackend=$($distBackendInfo.Length)"
    }
    if ($distReporterInfo.Length -ne $reporterInfo.Length) {
        throw "Packaged reporter size mismatch: reporter=$($reporterInfo.Length) distReporter=$($distReporterInfo.Length)"
    }

    Write-Host "Built targeted SDK DLL $backendDll ($($backendInfo.Length) bytes)"
    Write-Host "Copied loader payload to $ewsf"
    Write-Host "Copied backend payload to $distBackendDll"
    Write-Host "Copied crash reporter to $distReporter ($($distReporterInfo.Length) bytes)"
    Write-Host "Embedded client fingerprint $($target.Sha256) from $($target.Path)"

    $targetMetadataJson = [ordered]@{
        schema_version = 1
        client_executable_name = $target.Name
        client_file_version = $target.FileVersion
        client_disk_size = $target.Length
        client_sha256 = $target.Sha256
        sdk_sha256 = $sdkHash
    } | ConvertTo-Json
    [System.IO.File]::WriteAllText(
        $distTargetMetadata,
        $targetMetadataJson,
        [System.Text.UTF8Encoding]::new($false)
    )
    Write-Host "Wrote target metadata to $distTargetMetadata"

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
    $env:ARCANE_SDK_EMBEDDED_MANIFEST = $previousEmbeddedManifest
    Remove-Item -LiteralPath $temporaryManifest -Force -ErrorAction SilentlyContinue
    Pop-Location
}
