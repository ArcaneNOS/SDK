$ErrorActionPreference = 'Stop'

$serverRoot = 'C:\Users\Erwann\Documents\server'
$gameSource = Join-Path $serverRoot 'tmp\codex-build\game'
$databaseSource = Join-Path $serverRoot 'tmp\codex-build\database'
$gameTarget = Join-Path $serverRoot 'dist\game-server'
$databaseTarget = Join-Path $serverRoot 'dist\database-server'
$log = Join-Path $serverRoot 'tmp\codex-build\deploy-when-stopped.log'

function Write-DeployLog {
    param([string]$Message)

    $timestamp = Get-Date -Format 'yyyy-MM-dd HH:mm:ss'
    Add-Content -LiteralPath $log -Value "[$timestamp] $Message"
}

function Wait-ForServerExit {
    while (Get-Process GameChannel, DatabaseServer -ErrorAction SilentlyContinue) {
        Start-Sleep -Seconds 1
    }
}

function Copy-BuildOutput {
    param(
        [string]$Source,
        [string]$Target
    )

    if (-not (Test-Path -LiteralPath $Source)) {
        throw "Build output folder is missing: $Source"
    }
    if (-not (Test-Path -LiteralPath $Target)) {
        throw "Target dist folder is missing: $Target"
    }

    for ($attempt = 1; $attempt -le 300; $attempt++) {
        try {
            Copy-Item -Path (Join-Path $Source '*') -Destination $Target -Force -Recurse
            Write-DeployLog "Copied $Source -> $Target"
            return
        } catch {
            Write-DeployLog "Copy attempt $attempt failed for ${Target}: $($_.Exception.Message)"
            Start-Sleep -Seconds 1
        }
    }

    throw "Could not copy $Source to $Target after waiting for file locks."
}

New-Item -ItemType Directory -Path (Split-Path $log) -Force | Out-Null
Write-DeployLog 'Waiting for GameChannel and DatabaseServer to stop.'
Wait-ForServerExit
Copy-BuildOutput -Source $gameSource -Target $gameTarget
Copy-BuildOutput -Source $databaseSource -Target $databaseTarget
Write-DeployLog 'Server deployment finished.'
