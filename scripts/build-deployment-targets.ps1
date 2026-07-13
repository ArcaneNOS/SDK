param(
    [string]$LocalhostClientExe = 'C:\ArcaneLocalhost\Arcane.exe',
    [string]$CdnClientExe = 'C:\Arcane\Arcane.exe',
    [string]$LocalhostOutput = 'dist\localhost',
    [string]$CdnOutput = 'dist\cdn'
)

$ErrorActionPreference = 'Stop'
Set-StrictMode -Version Latest

$buildScript = Join-Path $PSScriptRoot 'build.ps1'

& $buildScript -ClientExe $LocalhostClientExe -OutputDirectory $LocalhostOutput
& $buildScript -ClientExe $CdnClientExe -OutputDirectory $CdnOutput

Write-Host 'Built independent SDK payloads:'
Write-Host "  ArcaneLocalhost: $LocalhostOutput (fingerprint from $LocalhostClientExe)"
Write-Host "  CDN:             $CdnOutput (fingerprint from $CdnClientExe)"
