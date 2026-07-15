param(
    [ValidateSet('Debug', 'Release')]
    [string]$Configuration = 'Release',

    [string]$ClientExe = 'C:\Arcane\Arcane.exe',

    [string]$OutputDirectory = 'dist-v2'
)

$ErrorActionPreference = 'Stop'
Set-StrictMode -Version Latest

$repoRoot = Split-Path -Parent $PSScriptRoot
$source = Join-Path $repoRoot 'sdk-v2'
$manifest = Join-Path $repoRoot 'manifests\client.toml'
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
$buildRoot = Join-Path (Join-Path $source 'build') $targetKey
$x86Build = Join-Path $buildRoot 'x86'
$x64Build = Join-Path $buildRoot 'x64'
$manifestText = Get-Content -Raw -LiteralPath $manifest
foreach ($expected in @(
    "file_version = `"$($client.VersionInfo.FileVersion)`"",
    "sha256 = `"$clientHash`"",
    "disk_size = $($client.Length)"
)) {
    if (-not $manifestText.Contains($expected)) {
        throw "Client identity does not match manifests/client.toml: missing $expected"
    }
}

& python (Join-Path $source 'tools\generate_client_contract.py') `
    --manifest $manifest `
    --output $generatedContract `
    --client-sha256 $clientHash
if ($LASTEXITCODE -ne 0) {
    throw "Client contract generation failed with exit code $LASTEXITCODE"
}

foreach ($build in @(
    @{ Directory = $x86Build; Architecture = 'Win32' },
    @{ Directory = $x64Build; Architecture = 'x64' }
)) {
    & cmake -S $source -B $build.Directory -G 'Visual Studio 17 2022' -A $build.Architecture `
        -DARCANE_WARNINGS_AS_ERRORS=ON
    if ($LASTEXITCODE -ne 0) {
        throw "CMake configure failed for $($build.Architecture)"
    }
    & cmake --build $build.Directory --config $Configuration --parallel
    if ($LASTEXITCODE -ne 0) {
        throw "CMake build failed for $($build.Architecture)"
    }
}

New-Item -ItemType Directory -Path $output -Force | Out-Null

$artifacts = [ordered]@{
    'EWSF.EWS' = Join-Path $x86Build "$Configuration\EWSF.EWS"
    'EWSF.stock' = Join-Path $repoRoot 'vendor\stock\EWSF.EWS'
    'arcane_sdk_dll.dll' = Join-Path $x86Build "$Configuration\arcane_sdk_dll.dll"
    'arcane-sdk-host.exe' = Join-Path $x64Build "$Configuration\arcane-sdk-host.exe"
    'arcane-sdk.toml' = Join-Path $repoRoot 'config\arcane-sdk.toml'
    'MotionEmoteConfig.ini' = Join-Path $repoRoot 'config\MotionEmoteConfig.ini'
}

$metadata = [ordered]@{
    schema_version = 1
    sdk_generation = 2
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

$metadataPath = Join-Path $output 'sdk-v2-target.json'
[System.IO.File]::WriteAllText(
    $metadataPath,
    ($metadata | ConvertTo-Json -Depth 6),
    [System.Text.UTF8Encoding]::new($false)
)

Write-Host "Built Arcane SDK V2 into $output"
Write-Host "Client SHA256: $clientHash"
foreach ($entry in $metadata.artifacts.GetEnumerator()) {
    Write-Host "$($entry.Key): $($entry.Value.size) bytes $($entry.Value.sha256)"
}
