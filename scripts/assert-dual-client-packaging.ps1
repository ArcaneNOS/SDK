$ErrorActionPreference = 'Stop'

$repoRoot = Split-Path -Parent $PSScriptRoot

$buildRs = Get-Content -Raw -LiteralPath (Join-Path $repoRoot 'crates\arcane-sdk-dll\build.rs')
$buildPs1 = Get-Content -Raw -LiteralPath (Join-Path $repoRoot 'scripts\build.ps1')
$buildTargetsPath = Join-Path $repoRoot 'scripts\build-deployment-targets.ps1'
$deployTargetedPath = Join-Path $repoRoot 'scripts\deploy-targeted-sdk.ps1'
$reporter = Join-Path $repoRoot 'target\i686-pc-windows-msvc\release\arcane-crash-reporter.exe'
$publishLauncherPath = Join-Path $repoRoot 'scripts\publish-launcher-update.ps1'
$deployArcane = Get-Content -Raw -LiteralPath (Join-Path $repoRoot 'scripts\deploy-arcane-sdk-when-client-exits.ps1')
$deployEwsf = Get-Content -Raw -LiteralPath (Join-Path $repoRoot 'scripts\deploy-ewsf-when-client-exits.ps1')
$loader = Get-Content -Raw -LiteralPath (Join-Path $repoRoot 'crates\arcane-sdk-dll\native\loader_shim.c')

if ($buildRs -notmatch 'native/loader_shim\.c') {
    throw 'build.rs must compile loader_shim.c so EWSF.EWS can unload after startup.'
}

if ($buildPs1 -notmatch '\$distBackendDll' -or $buildPs1 -notmatch 'arcane_sdk_dll\.dll') {
    throw 'build.ps1 must package dist\arcane_sdk_dll.dll beside dist\EWSF.EWS.'
}

if ($buildPs1 -notmatch 'arcane-crash-reporter' -or
    $buildPs1 -notmatch '\$distReporter' -or
    $buildPs1 -notmatch [regex]::Escape($reporter.Substring($repoRoot.Length + 1))) {
    throw 'build.ps1 must build and package dist\arcane-crash-reporter.exe.'
}

if ($buildPs1 -notmatch 'cargo build -p arcane-sdk-dll -p arcane-crash-reporter') {
    throw 'build.ps1 must build the DLL and reporter in one Cargo invocation.'
}

if ($buildRs -notmatch 'ARCANE_SDK_EMBEDDED_MANIFEST' -or
    $buildPs1 -notmatch 'ARCANE_SDK_EMBEDDED_MANIFEST' -or
    $buildPs1 -notmatch 'sdk-target\.json') {
    throw 'Targeted builds must embed and record the fingerprint of their explicit Arcane.exe.'
}

if (-not (Test-Path -LiteralPath $buildTargetsPath -PathType Leaf) -or
    -not (Test-Path -LiteralPath $deployTargetedPath -PathType Leaf)) {
    throw 'Independent ArcaneLocalhost/CDN build and guarded deployment scripts are required.'
}

$buildTargets = Get-Content -Raw -LiteralPath $buildTargetsPath
$deployTargeted = Get-Content -Raw -LiteralPath $deployTargetedPath
if ($buildTargets -notmatch 'C:\\ArcaneLocalhost\\Arcane\.exe' -or
    $buildTargets -notmatch 'C:\\Arcane\\Arcane\.exe' -or
    $buildTargets -notmatch 'dist\\localhost' -or
    $buildTargets -notmatch 'dist\\cdn') {
    throw 'ArcaneLocalhost and CDN payloads must be built into separate directories from their own executable.'
}
if ($deployTargeted -notmatch 'client_sha256' -or
    $deployTargeted -notmatch 'does not match') {
    throw 'Targeted deployment must reject a payload built for a different Arcane.exe.'
}

if ($buildPs1 -match 'Start-Process' -or $buildPs1 -match 'VsDevCmd' -or $buildPs1 -match 'vswhere') {
    throw 'build.ps1 must use the direct cargo path; the cmd/VsDevCmd wrapper hangs in this environment.'
}

if (-not (Test-Path -LiteralPath $publishLauncherPath -PathType Leaf)) {
    throw 'publish-launcher-update.ps1 must regenerate launcher manifest, upload to B2, purge Cloudflare, and verify CDN hashes.'
}

$publishLauncher = Get-Content -Raw -LiteralPath $publishLauncherPath
if ($publishLauncher -notmatch 'generate-manifest\.ps1' -or
    $publishLauncher -notmatch 'upload-to-b2\.ps1' -or
    $publishLauncher -notmatch 'purge_cache' -or
    $publishLauncher -notmatch 'Compare-ManifestFiles' -or
    $publishLauncher -notmatch 'Verify-CdnFileHash') {
    throw 'publish-launcher-update.ps1 must diff manifest updates, upload to B2, purge Cloudflare, and verify changed CDN files.'
}

if ($publishLauncher -notmatch 'arcane-crash-reporter\.exe') {
    throw 'publish-launcher-update.ps1 must self-test changed reporter detection and CDN verification.'
}

if ($deployArcane -notmatch "Target = 'C:\\Arcane\\arcane_sdk_dll\.dll'") {
    throw 'deploy-arcane-sdk-when-client-exits.ps1 must deploy C:\Arcane\arcane_sdk_dll.dll.'
}

if ($deployEwsf -notmatch "C:\\Arcane\\arcane_sdk_dll\.dll") {
    throw 'deploy-ewsf-when-client-exits.ps1 must deploy C:\Arcane\arcane_sdk_dll.dll.'
}

if ($deployArcane -notmatch "Target = 'C:\\Arcane\\arcane-crash-reporter\.exe'") {
    throw 'deploy-arcane-sdk-when-client-exits.ps1 must deploy C:\Arcane\arcane-crash-reporter.exe.'
}

if ($deployEwsf -notmatch "C:\\Arcane\\arcane-crash-reporter\.exe") {
    throw 'deploy-ewsf-when-client-exits.ps1 must deploy C:\Arcane\arcane-crash-reporter.exe.'
}

if ($deployArcane -match "'C:\\Arcane\\arcane_sdk_dll\.dll',") {
    throw 'arcane_sdk_dll.dll must not be removed as a legacy artifact.'
}

if ($loader -notmatch 'arcane_backend_thread_proc') {
    throw 'loader_shim.c must export/use arcane_backend_thread_proc from the backend DLL.'
}

if ($loader -notmatch '_arcane_backend_thread_proc@4') {
    throw 'loader_shim.c must resolve the 32-bit stdcall-decorated backend thread export.'
}

if ($loader -notmatch 'arcane_show_stock_splash' -or $loader -notmatch 'arcane_free_stock_splash') {
    throw 'loader_shim.c must keep stock splash handling inside the backend DLL.'
}

if ($loader -match 'arcane_start_splash_helper\(\);') {
    throw 'loader_shim.c must not depend on the removed external splash helper.'
}

if ($loader -match 'g_pinned_shim_module') {
    throw 'loader_shim.c must not pin EWSF.EWS as the long-lived runtime module.'
}

Write-Host 'Dual-client SDK packaging checks passed.'
