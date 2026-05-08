param(
    [string]$ClientExe = 'C:\Arcane\localhost.exe',
    [string]$Output = '',
    [switch]$DeployToClient
)

$ErrorActionPreference = 'Stop'

$scriptDir = Split-Path -Parent $MyInvocation.MyCommand.Path
$repoRoot = Split-Path -Parent $scriptDir

if ([string]::IsNullOrWhiteSpace($Output)) {
    $Output = Join-Path $repoRoot 'manifests\client.toml'
}

if (-not (Test-Path -LiteralPath $ClientExe)) {
    throw "Client executable not found: $ClientExe"
}

$versionInfo = (Get-Item -LiteralPath $ClientExe).VersionInfo
$fileVersion = $versionInfo.FileVersion
if ([string]::IsNullOrWhiteSpace($fileVersion)) {
    throw "Could not read file version from $ClientExe"
}

$generator = Join-Path $repoRoot 'scripts\generate_client_manifest.py'
& python $generator `
    --repo-root $repoRoot `
    --client-exe $ClientExe `
    --file-version $fileVersion `
    --output $Output

Write-Host "Generated manifest: $Output"
Write-Host "Client exe: $ClientExe"
Write-Host "File version: $fileVersion"

if ($DeployToClient) {
    $deployPath = 'C:\Arcane\manifests\client.toml'
    if (Test-Path -LiteralPath $deployPath) {
        Remove-Item -LiteralPath $deployPath -Force
        Write-Host "Removed embedded-only deployed manifest: $deployPath"
    }
    Write-Host 'Client manifest is embedded in EWSF.EWS and is not deployed to C:\Arcane.'
}
