$ErrorActionPreference = 'Stop'

$sourceRoot = 'C:\Users\Erwann\Documents\client-files'
$targetRoot = 'C:\Nostale\NostaleData'
$log = 'C:\Users\Erwann\Documents\SDK\deploy-motion-archives.log'
$files = @(
    'NSipData.NOS',
    'NStpeData06.NOS',
    'NStpeData07.NOS'
)

function Write-DeployLog {
    param([string]$Message)

    $timestamp = Get-Date -Format 'yyyy-MM-dd HH:mm:ss'
    Add-Content -LiteralPath $log -Value "[$timestamp] $Message"
}

Write-DeployLog 'Waiting for localhost.exe to exit before deploying Motion archives.'

while (Get-Process localhost -ErrorAction SilentlyContinue) {
    Start-Sleep -Milliseconds 750
}

Start-Sleep -Milliseconds 500

foreach ($name in $files) {
    $source = Join-Path $sourceRoot $name
    $target = Join-Path $targetRoot $name
    $backup = "$target.bak"

    if (-not (Test-Path -LiteralPath $source)) {
        Write-DeployLog "Skipped missing source $source."
        continue
    }

    if (Test-Path -LiteralPath $target) {
        Copy-Item -LiteralPath $target -Destination $backup -Force
        Write-DeployLog "Backed up $target to $backup."
    }

    Copy-Item -LiteralPath $source -Destination $target -Force
    Write-DeployLog "Deployed $source to $target."
}
