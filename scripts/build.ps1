$ErrorActionPreference = 'Stop'

$scriptDir = Split-Path -Parent $MyInvocation.MyCommand.Path
$repoRoot = Split-Path -Parent $scriptDir
$vswhere = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio\Installer\vswhere.exe'
$runStamp = '{0}-{1}' -f $PID, (Get-Date -Format 'yyyyMMdd-HHmmss-fff')
$stdoutLogPath = Join-Path $repoRoot "dist\cargo-build-$runStamp.stdout.log"
$stderrLogPath = Join-Path $repoRoot "dist\cargo-build-$runStamp.stderr.log"
$cmdScriptPath = Join-Path $repoRoot "dist\cargo-build-$runStamp.cmd"
$tempArtifacts = @($stdoutLogPath, $stderrLogPath, $cmdScriptPath)

if (-not (Test-Path $vswhere)) {
    throw "vswhere.exe not found at $vswhere"
}

$vsDevCmd = & $vswhere -latest -products * `
    -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 `
    -find 'Common7\Tools\VsDevCmd.bat'

if (-not $vsDevCmd) {
    throw 'Unable to locate VsDevCmd.bat for the MSVC x86 toolchain.'
}

$cargoArgs = 'cargo build -p arcane-sdk-dll --release --target i686-pc-windows-msvc'
New-Item -ItemType Directory -Path (Split-Path $stdoutLogPath) -Force | Out-Null
$cmdScript = @"
@echo off
call "$vsDevCmd" -arch=x86 -host_arch=x64
if errorlevel 1 exit /b %errorlevel%
cd /d "$repoRoot"
$cargoArgs
"@
Set-Content -Path $cmdScriptPath -Value $cmdScript -Encoding Ascii
$process = Start-Process `
    -FilePath 'cmd.exe' `
    -ArgumentList '/c', $cmdScriptPath `
    -NoNewWindow `
    -Wait `
    -PassThru `
    -RedirectStandardOutput $stdoutLogPath `
    -RedirectStandardError $stderrLogPath
$exitCode = $process.ExitCode
$output = @()
if (Test-Path $stdoutLogPath) {
    $output += Get-Content -Path $stdoutLogPath
}
if (Test-Path $stderrLogPath) {
    $output += Get-Content -Path $stderrLogPath
}

$output | Where-Object { $_ -match 'error(\[|:)' } | Select-Object -First 50
Write-Host '---LAST LINES---'
$output | Select-Object -Last 15

$backendDll = Join-Path $repoRoot 'target\i686-pc-windows-msvc\release\arcane_sdk_dll.dll'
$distDir = Join-Path $repoRoot 'dist'
$ewsf = Join-Path $distDir 'EWSF.EWS'
$distManifest = Join-Path $distDir 'manifests\client.toml'
$distConfig = Join-Path $distDir 'config\arcane-sdk.toml'
$minimumPayloadBytes = 1MB

if (Test-Path $backendDll) {
    if ($exitCode -eq 0) {
        New-Item -ItemType Directory -Path $distDir -Force | Out-Null
        Copy-Item -LiteralPath $backendDll -Destination $ewsf -Force

        $backendInfo = Get-Item -LiteralPath $backendDll
        $ewsfInfo = Get-Item -LiteralPath $ewsf
        if ($backendInfo.Length -lt $minimumPayloadBytes) {
            throw "Built payload is unexpectedly small: $($backendInfo.Length) bytes at $backendDll"
        }
        if ($ewsfInfo.Length -ne $backendInfo.Length) {
            throw "Packaged payload size mismatch: backend=$($backendInfo.Length) dist=$($ewsfInfo.Length)"
        }

        Write-Host "Built single-module DLL $backendDll ($($backendInfo.Length) bytes)"
        Write-Host "Copied single-module payload to $ewsf"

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
    }
}

if ($exitCode -eq 0) {
    foreach ($path in $tempArtifacts) {
        if (Test-Path $path) {
            Remove-Item -LiteralPath $path -Force
        }
    }
} else {
    Write-Host "Build failed. Temporary logs kept in dist for inspection."
}

exit $exitCode
