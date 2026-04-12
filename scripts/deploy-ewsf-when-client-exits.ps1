$ErrorActionPreference = 'Stop'

$source = 'C:\Users\Erwann\Documents\SDK\Debug\ClientModding.dll'
$target = 'C:\Nostale\EWSF.EWS'
$backup = 'C:\Nostale\EWSF.EWS.bak'
$log = 'C:\Users\Erwann\Documents\SDK\deploy-ewsf.log'

function Write-DeployLog {
    param([string]$Message)

    $timestamp = Get-Date -Format 'yyyy-MM-dd HH:mm:ss'
    Add-Content -LiteralPath $log -Value "[$timestamp] $Message"
}

Write-DeployLog 'Waiting for localhost.exe to exit before deploying EWSF.EWS.'

while (Get-Process localhost -ErrorAction SilentlyContinue) {
    Start-Sleep -Milliseconds 750
}

Start-Sleep -Milliseconds 500

if (Test-Path -LiteralPath $target) {
    Copy-Item -LiteralPath $target -Destination $backup -Force
    Write-DeployLog 'Backed up current EWSF.EWS to EWSF.EWS.bak.'
}

Copy-Item -LiteralPath $source -Destination $target -Force
Write-DeployLog 'Deployed fixed Debug ClientModding.dll as EWSF.EWS.'
