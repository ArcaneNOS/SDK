$ErrorActionPreference = 'Stop'

$repoRoot = 'C:\Users\Erwann\Documents\SDK'
$sourceRoot = Join-Path $repoRoot 'Debug\blue_iced_onyx_merged'
$targetRoot = 'C:\Nostale\NostaleData'
$log = Join-Path $repoRoot 'deploy-blue-iced-onyx-archives.log'
$mergeScript = Join-Path $repoRoot 'scripts\merge_blue_iced_onyx_archives.py'
$files = @(
    @{ Source = 'NSipData.NOS'; Target = 'NSipData.NOS' },
    @{ Source = 'NSeffData.NOS'; Target = 'NSeffData.NOS' },
    @{ Source = 'NStgeData.NOS'; Target = 'NStgeData.NOS' },
    @{ Source = 'NStpeData00.NOS'; Target = 'NStpeData00.NOS' },
    @{ Source = 'NStpeData01.NOS'; Target = 'NStpeData01.NOS' },
    @{ Source = 'NStpeData02.NOS'; Target = 'NStpeData02.NOS' },
    @{ Source = 'NStpeData03.NOS'; Target = 'NStpeData03.NOS' },
    @{ Source = 'NStpeData04.NOS'; Target = 'NStpeData04.NOS' },
    @{ Source = 'NStpeData05.NOS'; Target = 'NStpeData05.NOS' },
    @{ Source = 'NStpeData06.NOS'; Target = 'NStpeData06.NOS' },
    @{ Source = 'NStpeData07.NOS'; Target = 'NStpeData07.NOS' }
)

function Write-DeployLog {
    param([string]$Message)

    $timestamp = Get-Date -Format 'yyyy-MM-dd HH:mm:ss'
    Add-Content -LiteralPath $log -Value "[$timestamp] $Message"
}

Write-DeployLog 'Waiting for localhost.exe to exit before deploying merged blue iced Onyx archives.'

while (Get-Process localhost -ErrorAction SilentlyContinue) {
    Start-Sleep -Milliseconds 750
}

Start-Sleep -Milliseconds 500

Write-DeployLog 'Refreshing merged archives from wing output and client-files.'
$mergeOutput = & python $mergeScript 2>&1
$mergeExitCode = $LASTEXITCODE
foreach ($line in $mergeOutput) {
    Write-DeployLog "[merge] $line"
}
if ($mergeExitCode -ne 0) {
    throw "merge_blue_iced_onyx_archives.py failed with exit code $mergeExitCode"
}

foreach ($entry in $files) {
    $source = Join-Path $sourceRoot $entry.Source
    $target = Join-Path $targetRoot $entry.Target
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

Write-DeployLog 'Merged blue iced Onyx archive deployment finished.'
