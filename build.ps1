param(
    [ValidateSet('Debug', 'Release')]
    [string]$Configuration = 'Release',

    [string]$ClientExe = 'C:\Arcane\Arcane.exe',

    [string]$OutputDirectory = 'dist',

    # Empty means "work it out": an existing build tree's generator, else whichever
    # Visual Studio CMake reports as its default.
    [string]$Generator = ''
)

$ErrorActionPreference = 'Stop'
Set-StrictMode -Version Latest

$repoRoot = $PSScriptRoot
$source = $repoRoot
$manifest = Join-Path $repoRoot 'contracts\client.toml'
$generatedContract = Join-Path $source 'include\arcane\contracts\client_contract.generated.hpp'
$output = if ([System.IO.Path]::IsPathRooted($OutputDirectory)) {
    $OutputDirectory
} else {
    Join-Path $repoRoot $OutputDirectory
}

if (-not (Test-Path -LiteralPath $ClientExe -PathType Leaf)) {
    throw "Client executable is missing: $ClientExe"
}

$client = Get-Item -LiteralPath $ClientExe
$clientHash = (Get-FileHash -LiteralPath $ClientExe -Algorithm SHA256).Hash
$targetKey = $clientHash.Substring(0, 16).ToLowerInvariant()
$buildRoot = Join-Path (Join-Path $repoRoot 'build') $targetKey
$x86Build = Join-Path $buildRoot 'x86'
$x64Build = Join-Path $buildRoot 'x64'
$generatedResources = Join-Path $buildRoot 'generated-resources'
$patchedStockSplash = Join-Path $generatedResources 'EWSF.stock'
$manifestText = Get-Content -Raw -LiteralPath $manifest
foreach ($expected in @(
    "file_version = `"$($client.VersionInfo.FileVersion)`"",
    "sha256 = `"$clientHash`"",
    "disk_size = $($client.Length)"
)) {
    if (-not $manifestText.Contains($expected)) {
        throw "Client identity does not match contracts/client.toml: missing $expected"
    }
}

& python (Join-Path $source 'tools\generate_client_contract.py') `
    --manifest $manifest `
    --output $generatedContract `
    --client-sha256 $clientHash
if ($LASTEXITCODE -ne 0) {
    throw "Client contract generation failed with exit code $LASTEXITCODE"
}

if ([string]::IsNullOrWhiteSpace($Generator)) {
    # Naming one release outright breaks every machine that has a different one, and a
    # build tree cannot be re-configured with a generator other than the one that created
    # it - so an existing tree decides, and only a fresh one falls back to the default.
    foreach ($directory in @($x86Build, $x64Build)) {
        $cache = Join-Path $directory 'CMakeCache.txt'
        if (-not (Test-Path -LiteralPath $cache)) {
            continue
        }

        $cached = Select-String -LiteralPath $cache -Pattern '^CMAKE_GENERATOR:INTERNAL=(.+)$' | Select-Object -First 1
        if ($cached) {
            $Generator = $cached.Matches[0].Groups[1].Value
            break
        }
    }
}

if ([string]::IsNullOrWhiteSpace($Generator)) {
    # CMake marks its default generator with a leading '*' in the --help listing.
    $default = & cmake --help | Select-String -Pattern '^\*\s+(Visual Studio .+?)\s+=' | Select-Object -First 1
    if (-not $default) {
        throw 'No Visual Studio CMake generator is available. Install Visual Studio with the C++ desktop workload.'
    }

    $Generator = $default.Matches[0].Groups[1].Value
}

Write-Host "Generator: $Generator"

foreach ($build in @(
    @{ Directory = $x86Build; Architecture = 'Win32' },
    @{ Directory = $x64Build; Architecture = 'x64' }
)) {
    & cmake -S $source -B $build.Directory -G $Generator -A $build.Architecture `
        -DARCANE_WARNINGS_AS_ERRORS=ON
    if ($LASTEXITCODE -ne 0) {
        throw "CMake configure failed for $($build.Architecture)"
    }
    & cmake --build $build.Directory --config $Configuration --parallel
    if ($LASTEXITCODE -ne 0) {
        throw "CMake build failed for $($build.Architecture)"
    }
}

New-Item -ItemType Directory -Path $generatedResources -Force | Out-Null
& python (Join-Path $source 'tools\patch_stock_splash.py') `
    --module (Join-Path $repoRoot 'resources\EWSF.stock') `
    --image (Join-Path $repoRoot 'resources\arcane-splash.png') `
    --output $patchedStockSplash
if ($LASTEXITCODE -ne 0) {
    throw "Stock splash patch failed with exit code $LASTEXITCODE"
}

New-Item -ItemType Directory -Path $output -Force | Out-Null

$artifacts = [ordered]@{
    'EWSF.EWS' = Join-Path $x86Build "$Configuration\EWSF.EWS"
    'EWSF.stock' = $patchedStockSplash
    'arcane_sdk_dll.dll' = Join-Path $x86Build "$Configuration\arcane_sdk_dll.dll"
    'arcane-sdk-host.exe' = Join-Path $x64Build "$Configuration\arcane-sdk-host.exe"
    'arcane-sdk.toml' = Join-Path $repoRoot 'config\arcane-sdk.toml'
    'MotionEmoteConfig.ini' = Join-Path $repoRoot 'config\MotionEmoteConfig.ini'
}

$metadata = [ordered]@{
    schema_version = 1
    architecture = 'cpp-host-x64-agent-x86'
    client = [ordered]@{
        executable_name = $client.Name
        file_version = $client.VersionInfo.FileVersion
        disk_size = $client.Length
        sha256 = $clientHash
    }
    artifacts = [ordered]@{}
}

foreach ($entry in $artifacts.GetEnumerator()) {
    if (-not (Test-Path -LiteralPath $entry.Value -PathType Leaf)) {
        throw "Built artifact is missing: $($entry.Value)"
    }
    $destination = Join-Path $output $entry.Key
    Copy-Item -LiteralPath $entry.Value -Destination $destination -Force
    $item = Get-Item -LiteralPath $destination
    $metadata.artifacts[$entry.Key] = [ordered]@{
        size = $item.Length
        sha256 = (Get-FileHash -LiteralPath $destination -Algorithm SHA256).Hash
    }
}

$metadataPath = Join-Path $output 'sdk-target.json'
[System.IO.File]::WriteAllText(
    $metadataPath,
    ($metadata | ConvertTo-Json -Depth 6),
    [System.Text.UTF8Encoding]::new($false)
)

Write-Host "Built Arcane SDK into $output"
Write-Host "Client SHA256: $clientHash"
foreach ($entry in $metadata.artifacts.GetEnumerator()) {
    Write-Host "$($entry.Key): $($entry.Value.size) bytes $($entry.Value.sha256)"
}
