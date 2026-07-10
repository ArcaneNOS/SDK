param(
    [string]$GameFolder = 'C:\Arcane',
    [string]$LauncherTools = 'C:\Users\Erwann\Documents\launcher\tools',
    [string]$Version = (Get-Date -Format 'yyyy.MM.dd.HH'),
    [string]$PatchNotes = "Version $Version",
    [string]$CdnBaseUrl = 'https://cdn.arcanegn.com',

    [string]$B2EndpointUrl = $env:ARCANE_B2_ENDPOINT_URL,
    [string]$B2BucketName = $env:ARCANE_B2_BUCKET_NAME,
    [string]$B2AccessKeyId = $env:ARCANE_B2_ACCESS_KEY_ID,
    [string]$B2SecretAccessKey = $env:ARCANE_B2_SECRET_ACCESS_KEY,

    [string]$CloudflareZoneId = $env:ARCANE_CLOUDFLARE_ZONE_ID,
    [string]$CloudflareApiToken = $env:ARCANE_CLOUDFLARE_API_TOKEN,

    [string[]]$ExtraPurgePath = @(),
    [int]$VerifyAttempts = 12,
    [int]$VerifyDelaySeconds = 5,
    [switch]$IncludeConfigDat,
    [switch]$DryRun,
    [switch]$SkipVerify,
    [switch]$SelfTest
)

$ErrorActionPreference = 'Stop'
Set-StrictMode -Version Latest

function Read-ManifestIndex {
    param(
        [Parameter(Mandatory=$true)]
        [string]$Path
    )

    $index = @{}
    if (-not (Test-Path -LiteralPath $Path -PathType Leaf)) {
        return $index
    }

    $manifest = Get-Content -Raw -LiteralPath $Path | ConvertFrom-Json
    foreach ($file in @($manifest.files)) {
        $index[[string]$file.path] = [pscustomobject]@{
            Hash = ([string]$file.hash).ToLowerInvariant()
            Size = [int64]$file.size
        }
    }
    return $index
}

function Compare-ManifestFiles {
    param(
        [Parameter(Mandatory=$true)]
        [hashtable]$Before,

        [Parameter(Mandatory=$true)]
        [hashtable]$After
    )

    $changed = New-Object 'System.Collections.Generic.HashSet[string]' ([System.StringComparer]::OrdinalIgnoreCase)
    foreach ($path in $After.Keys) {
        if (-not $Before.ContainsKey($path)) {
            [void]$changed.Add($path)
            continue
        }

        $beforeEntry = $Before[$path]
        $afterEntry = $After[$path]
        if ($beforeEntry.Hash -ne $afterEntry.Hash -or $beforeEntry.Size -ne $afterEntry.Size) {
            [void]$changed.Add($path)
        }
    }

    foreach ($path in $Before.Keys) {
        if (-not $After.ContainsKey($path)) {
            [void]$changed.Add($path)
        }
    }

    return @($changed | Sort-Object)
}

function ConvertTo-CdnFileUrls {
    param(
        [Parameter(Mandatory=$true)]
        [string]$CdnBaseUrl,

        [Parameter(Mandatory=$true)]
        [string]$RelativePath
    )

    $base = $CdnBaseUrl.TrimEnd('/')
    $normalized = $RelativePath.Replace('\', '/').TrimStart('/')
    $escaped = (($normalized -split '/') | ForEach-Object { [System.Uri]::EscapeDataString($_) }) -join '/'
    return @(
        "$base/$escaped",
        "$base/client/$escaped"
    )
}

function ConvertTo-CdnVerificationUrls {
    param(
        [Parameter(Mandatory=$true)]
        [string]$CdnBaseUrl,

        [Parameter(Mandatory=$true)]
        [string]$RelativePath,

        [string]$FileVersion
    )

    $baseUrls = @(ConvertTo-CdnFileUrls -CdnBaseUrl $CdnBaseUrl -RelativePath $RelativePath)
    if ([string]::IsNullOrWhiteSpace($FileVersion)) {
        return $baseUrls
    }

    $escapedVersion = [System.Uri]::EscapeDataString($FileVersion)
    return @($baseUrls + ($baseUrls | ForEach-Object { "$_`?v=$escapedVersion" }))
}

function Get-Sha256Hex {
    param(
        [Parameter(Mandatory=$true)]
        [byte[]]$Bytes
    )

    $sha = [System.Security.Cryptography.SHA256]::Create()
    try {
        return (($sha.ComputeHash($Bytes) | ForEach-Object { $_.ToString('x2') }) -join '')
    } finally {
        $sha.Dispose()
    }
}

function Verify-CdnFileHash {
    param(
        [Parameter(Mandatory=$true)]
        [string]$Url,

        [Parameter(Mandatory=$true)]
        [string]$LocalPath,

        [string]$ExpectedVersion,
        [int]$Attempts = 12,
        [int]$DelaySeconds = 5
    )

    $expectedHash = (Get-FileHash -Algorithm SHA256 -LiteralPath $LocalPath).Hash.ToLowerInvariant()
    $lastError = $null
    for ($attempt = 1; $attempt -le $Attempts; $attempt++) {
        $tempFile = [System.IO.Path]::GetTempFileName()
        try {
            $status = (& curl.exe -L -sS -o $tempFile -w '%{http_code}' $Url) -join ''
            $curlExit = $LASTEXITCODE
            if ($curlExit -ne 0) {
                throw "curl failed with exit code $curlExit and HTTP status $status"
            }

            if ($status -ne '200') {
                throw "HTTP status $status"
            }

            $actualHash = (Get-FileHash -Algorithm SHA256 -LiteralPath $tempFile).Hash.ToLowerInvariant()
            $versionOk = $true
            $actualVersion = $null
            $bytes = (Get-Item -LiteralPath $tempFile).Length

            if (-not [string]::IsNullOrWhiteSpace($ExpectedVersion)) {
                $text = Get-Content -Raw -LiteralPath $tempFile
                $text = $text.TrimStart([char]0xFEFF)
                $actualVersion = ($text | ConvertFrom-Json).version
                $versionOk = $actualVersion -eq $ExpectedVersion
            }

            if ($actualHash -eq $expectedHash -and $versionOk) {
                return [pscustomobject]@{
                    Url = $Url
                    Hash = $actualHash
                    Version = $actualVersion
                    Bytes = $bytes
                    Attempt = $attempt
                }
            }

            $lastError = "hash/version mismatch: hash=$actualHash expected=$expectedHash version=$actualVersion expectedVersion=$ExpectedVersion"
        } catch {
            $lastError = $_.Exception.Message
        } finally {
            if (Test-Path -LiteralPath $tempFile) {
                Remove-Item -LiteralPath $tempFile -Force
            }
        }

        if ($attempt -lt $Attempts) {
            Start-Sleep -Seconds $DelaySeconds
        }
    }

    throw "CDN verification failed for $Url after $Attempts attempts. Last error: $lastError"
}

function Invoke-CloudflareZonePurge {
    param(
        [Parameter(Mandatory=$true)]
        [string]$ZoneId,

        [Parameter(Mandatory=$true)]
        [string]$ApiToken,

        [Parameter(Mandatory=$true)]
        [string[]]$Urls
    )

    $changedUrls = @($Urls | Sort-Object -Unique)
    if ($changedUrls.Count -eq 0) {
        return
    }

    $headers = @{
        Authorization = "Bearer $ApiToken"
        'Content-Type' = 'application/json'
    }

    $body = @{ purge_everything = $true } | ConvertTo-Json -Compress
    $response = Invoke-RestMethod `
        -Method Post `
        -Uri "https://api.cloudflare.com/client/v4/zones/$ZoneId/purge_cache" `
        -Headers $headers `
        -Body $body

    if (-not $response.success) {
        throw "Cloudflare purge failed: $($response.errors | ConvertTo-Json -Depth 6)"
    }
    Write-Host "Purged Cloudflare zone cache for $($changedUrls.Count) changed public URL(s)."
}

function Invoke-PowerShellFile {
    param(
        [Parameter(Mandatory=$true)]
        [string]$ScriptPath,

        [object[]]$Arguments = @()
    )

    & powershell -NoProfile -ExecutionPolicy Bypass -File $ScriptPath @Arguments
    if ($LASTEXITCODE -ne 0) {
        throw "$ScriptPath failed with exit code $LASTEXITCODE"
    }
}

function Get-RootAliasPublishPaths {
    param(
        [string[]]$Paths
    )

    return @(
        $Paths |
            Where-Object {
                -not [string]::IsNullOrWhiteSpace($_) -and
                $_.Replace('\', '/').TrimStart('/') -ine 'manifest.json'
            } |
            ForEach-Object { $_.Replace('\', '/').TrimStart('/') } |
            Sort-Object -Unique
    )
}

function Publish-RootAliasObjects {
    param(
        [Parameter(Mandatory=$true)]
        [string]$GameFolder,

        [Parameter(Mandatory=$true)]
        [string]$BucketName,

        [Parameter(Mandatory=$true)]
        [string]$Endpoint,

        [string[]]$Paths,

        [switch]$DryRun
    )

    $rootAliasPaths = @(Get-RootAliasPublishPaths -Paths $Paths)
    foreach ($path in $rootAliasPaths) {
        $localPath = Join-Path $GameFolder $path.Replace('/', '\')
        $objectUrl = "s3://$BucketName/$path"

        if (Test-Path -LiteralPath $localPath -PathType Leaf) {
            $arguments = @(
                's3', 'cp',
                $localPath,
                $objectUrl,
                '--endpoint-url', $Endpoint,
                '--cache-control', 'public, max-age=31536000, immutable'
            )
            if ($DryRun) {
                $arguments += '--dryrun'
            }
            & aws @arguments | Out-Host
            if ($LASTEXITCODE -ne 0) {
                throw "Failed to publish root CDN alias for $path."
            }
            continue
        }

        $arguments = @('s3', 'rm', $objectUrl, '--endpoint-url', $Endpoint)
        if ($DryRun) {
            $arguments += '--dryrun'
        }
        & aws @arguments | Out-Host
        if ($LASTEXITCODE -ne 0) {
            throw "Failed to remove obsolete root CDN alias for $path."
        }
    }
}

function Require-Value {
    param(
        [string]$Name,
        [string]$Value
    )

    if ([string]::IsNullOrWhiteSpace($Value)) {
        throw "Missing required value: $Name"
    }
}

function Save-Environment {
    param([string[]]$Names)

    $saved = @{}
    foreach ($name in $Names) {
        $saved[$name] = [Environment]::GetEnvironmentVariable($name, 'Process')
    }
    return $saved
}

function Restore-Environment {
    param([hashtable]$Saved)

    foreach ($name in $Saved.Keys) {
        if ($null -eq $Saved[$name]) {
            [Environment]::SetEnvironmentVariable($name, $null, 'Process')
        } else {
            [Environment]::SetEnvironmentVariable($name, [string]$Saved[$name], 'Process')
        }
    }
}

function Invoke-SelfTest {
    $before = @{
        'same.txt' = [pscustomobject]@{ Hash = 'aaa'; Size = 1 }
        'changed.txt' = [pscustomobject]@{ Hash = 'bbb'; Size = 2 }
        'removed.txt' = [pscustomobject]@{ Hash = 'ccc'; Size = 3 }
        'arcane-crash-reporter.exe' = [pscustomobject]@{ Hash = 'old-reporter'; Size = 32768 }
    }
    $after = @{
        'same.txt' = [pscustomobject]@{ Hash = 'aaa'; Size = 1 }
        'changed.txt' = [pscustomobject]@{ Hash = 'ddd'; Size = 2 }
        'added/file name.txt' = [pscustomobject]@{ Hash = 'eee'; Size = 4 }
        'arcane-crash-reporter.exe' = [pscustomobject]@{ Hash = 'new-reporter'; Size = 49152 }
    }

    $changed = @(Compare-ManifestFiles -Before $before -After $after)
    foreach ($expected in @('added/file name.txt', 'arcane-crash-reporter.exe', 'changed.txt', 'removed.txt')) {
        if ($changed -notcontains $expected) {
            throw "Self-test failed: expected changed path $expected"
        }
    }
    if ($changed -contains 'same.txt') {
        throw 'Self-test failed: unchanged path was included.'
    }

    $urls = @(ConvertTo-CdnFileUrls -CdnBaseUrl 'https://cdn.example.com/' -RelativePath 'added/file name.txt')
    if ($urls[0] -ne 'https://cdn.example.com/added/file%20name.txt' -or
        $urls[1] -ne 'https://cdn.example.com/client/added/file%20name.txt') {
        throw "Self-test failed: unexpected CDN URL expansion: $($urls -join ', ')"
    }

    $verifyUrls = @(ConvertTo-CdnVerificationUrls -CdnBaseUrl 'https://cdn.example.com/' -RelativePath 'EWSF.EWS' -FileVersion 'abc123')
    $expectedVerifyUrls = @(
        'https://cdn.example.com/EWSF.EWS',
        'https://cdn.example.com/client/EWSF.EWS',
        'https://cdn.example.com/EWSF.EWS?v=abc123',
        'https://cdn.example.com/client/EWSF.EWS?v=abc123'
    )
    if (($verifyUrls -join "`n") -ne ($expectedVerifyUrls -join "`n")) {
        throw "Self-test failed: unexpected CDN verification URL expansion: $($verifyUrls -join ', ')"
    }

    $reporterVerifyUrls = @(
        ConvertTo-CdnVerificationUrls `
            -CdnBaseUrl 'https://cdn.example.com/' `
            -RelativePath 'arcane-crash-reporter.exe' `
            -FileVersion 'reporter123'
    )
    if ($reporterVerifyUrls -notcontains 'https://cdn.example.com/arcane-crash-reporter.exe?v=reporter123' -or
        $reporterVerifyUrls -notcontains 'https://cdn.example.com/client/arcane-crash-reporter.exe?v=reporter123') {
        throw "Self-test failed: changed reporter is not covered by CDN verification URLs: $($reporterVerifyUrls -join ', ')"
    }

    $rootAliasPaths = @(Get-RootAliasPublishPaths -Paths @(
        'manifest.json',
        'EWSF.EWS',
        'client-only/path.bin',
        'EWSF.EWS'
    ))
    if (($rootAliasPaths -join "`n") -ne (@('client-only/path.bin', 'EWSF.EWS') -join "`n")) {
        throw "Self-test failed: unexpected root alias publish paths: $($rootAliasPaths -join ', ')"
    }

    Write-Host 'publish-launcher-update.ps1 self-test passed.'
}

if ($SelfTest) {
    Invoke-SelfTest
    return
}

if ([string]::IsNullOrWhiteSpace($B2EndpointUrl)) {
    $B2EndpointUrl = 'https://s3.eu-central-003.backblazeb2.com'
}
if ([string]::IsNullOrWhiteSpace($B2BucketName)) {
    $B2BucketName = 'Arcane-Client'
}
if ([string]::IsNullOrWhiteSpace($CloudflareZoneId)) {
    if (-not [string]::IsNullOrWhiteSpace($env:ARCANE_CF_ZONE_ID)) {
        $CloudflareZoneId = $env:ARCANE_CF_ZONE_ID
    } elseif (-not [string]::IsNullOrWhiteSpace($env:CLOUDFLARE_ZONE_ID)) {
        $CloudflareZoneId = $env:CLOUDFLARE_ZONE_ID
    } else {
        $CloudflareZoneId = 'c5c63bb31c65e9ee5d7ad7004aecc926'
    }
}
if ([string]::IsNullOrWhiteSpace($CloudflareApiToken)) {
    if (-not [string]::IsNullOrWhiteSpace($env:ARCANE_CF_API_TOKEN)) {
        $CloudflareApiToken = $env:ARCANE_CF_API_TOKEN
    } elseif (-not [string]::IsNullOrWhiteSpace($env:CLOUDFLARE_API_TOKEN)) {
        $CloudflareApiToken = $env:CLOUDFLARE_API_TOKEN
    }
}

$resolvedGameFolder = (Resolve-Path -LiteralPath $GameFolder).Path.TrimEnd('\')
$resolvedLauncherTools = (Resolve-Path -LiteralPath $LauncherTools).Path.TrimEnd('\')
$generateManifest = Join-Path $resolvedLauncherTools 'generate-manifest.ps1'
$uploadToB2 = Join-Path $resolvedLauncherTools 'upload-to-b2.ps1'
$manifestPath = Join-Path $resolvedGameFolder 'manifest.json'

if (-not (Test-Path -LiteralPath $generateManifest -PathType Leaf)) {
    throw "Missing launcher manifest generator: $generateManifest"
}
if (-not (Test-Path -LiteralPath $uploadToB2 -PathType Leaf)) {
    throw "Missing B2 upload script: $uploadToB2"
}

Require-Value -Name 'ARCANE_B2_ACCESS_KEY_ID or -B2AccessKeyId' -Value $B2AccessKeyId
Require-Value -Name 'ARCANE_B2_SECRET_ACCESS_KEY or -B2SecretAccessKey' -Value $B2SecretAccessKey
if (-not $DryRun) {
    Require-Value -Name 'ARCANE_CLOUDFLARE_API_TOKEN or -CloudflareApiToken' -Value $CloudflareApiToken
    Require-Value -Name 'ARCANE_CLOUDFLARE_ZONE_ID or -CloudflareZoneId' -Value $CloudflareZoneId
}

Write-Host "Publishing launcher update from $resolvedGameFolder"
Write-Host "Version: $Version"
Write-Host "CDN: $CdnBaseUrl"

$before = Read-ManifestIndex -Path $manifestPath

Invoke-PowerShellFile -ScriptPath $generateManifest -Arguments @(
    '-GameFolder', $resolvedGameFolder,
    '-Version', $Version,
    '-PatchNotes', $PatchNotes
)

$after = Read-ManifestIndex -Path $manifestPath
$changedPaths = @(Compare-ManifestFiles -Before $before -After $after)
$alwaysPurgePaths = @('manifest.json')
if ($IncludeConfigDat -and (Test-Path -LiteralPath (Join-Path $resolvedGameFolder 'Config.dat') -PathType Leaf)) {
    $alwaysPurgePaths += 'Config.dat'
}
$alwaysPurgePaths += $ExtraPurgePath
$purgePaths = @($alwaysPurgePaths + $changedPaths | Sort-Object -Unique)

Write-Host "Changed manifest file entries: $($changedPaths.Count)"
foreach ($path in $changedPaths) {
    Write-Host "  $path"
}

$envNames = @(
    'ARCANE_B2_ENDPOINT_URL',
    'ARCANE_B2_BUCKET_NAME',
    'ARCANE_B2_ACCESS_KEY_ID',
    'ARCANE_B2_SECRET_ACCESS_KEY',
    'AWS_ACCESS_KEY_ID',
    'AWS_SECRET_ACCESS_KEY'
)
$savedEnv = Save-Environment -Names $envNames
try {
    [Environment]::SetEnvironmentVariable('ARCANE_B2_ENDPOINT_URL', $B2EndpointUrl, 'Process')
    [Environment]::SetEnvironmentVariable('ARCANE_B2_BUCKET_NAME', $B2BucketName, 'Process')
    [Environment]::SetEnvironmentVariable('ARCANE_B2_ACCESS_KEY_ID', $B2AccessKeyId, 'Process')
    [Environment]::SetEnvironmentVariable('ARCANE_B2_SECRET_ACCESS_KEY', $B2SecretAccessKey, 'Process')
    [Environment]::SetEnvironmentVariable('AWS_ACCESS_KEY_ID', $B2AccessKeyId, 'Process')
    [Environment]::SetEnvironmentVariable('AWS_SECRET_ACCESS_KEY', $B2SecretAccessKey, 'Process')

    Publish-RootAliasObjects `
        -GameFolder $resolvedGameFolder `
        -BucketName $B2BucketName `
        -Endpoint $B2EndpointUrl `
        -Paths $purgePaths `
        -DryRun:$DryRun

    $uploadArgs = @('-GameFolder', $resolvedGameFolder)
    if ($IncludeConfigDat) {
        $uploadArgs += '-IncludeConfigDat'
    }
    if ($DryRun) {
        $uploadArgs += '-DryRun'
    }
    Invoke-PowerShellFile -ScriptPath $uploadToB2 -Arguments $uploadArgs
} finally {
    Restore-Environment -Saved $savedEnv
}

$purgeUrls = @()
foreach ($path in $purgePaths) {
    $purgeUrls += ConvertTo-CdnFileUrls -CdnBaseUrl $CdnBaseUrl -RelativePath $path
}
$purgeUrls = @($purgeUrls | Sort-Object -Unique)

if ($DryRun) {
    Write-Host "Dry run: would purge the Cloudflare zone cache because $($purgeUrls.Count) public URL(s) changed:"
    foreach ($url in $purgeUrls) {
        Write-Host "  $url"
    }
    return
}

Invoke-CloudflareZonePurge -ZoneId $CloudflareZoneId -ApiToken $CloudflareApiToken -Urls $purgeUrls

if (-not $SkipVerify) {
    $verifyCount = 0
    foreach ($path in $purgePaths) {
        $relativeLocalPath = $path.Replace('/', '\')
        $localPath = Join-Path $resolvedGameFolder $relativeLocalPath
        if (-not (Test-Path -LiteralPath $localPath -PathType Leaf)) {
            Write-Host "Skipping CDN hash verification for removed file: $path"
            continue
        }

        $expectedVersion = $null
        if ($path -ieq 'manifest.json') {
            $expectedVersion = $Version
        }

        $fileVersion = $null
        if ($path -ine 'manifest.json' -and $after.ContainsKey($path)) {
            $fileVersion = $after[$path].Hash
        }
        $verifyUrls = @(ConvertTo-CdnVerificationUrls -CdnBaseUrl $CdnBaseUrl -RelativePath $path -FileVersion $fileVersion)

        foreach ($url in $verifyUrls) {
            $result = Verify-CdnFileHash `
                -Url $url `
                -LocalPath $localPath `
                -ExpectedVersion $expectedVersion `
                -Attempts $VerifyAttempts `
                -DelaySeconds $VerifyDelaySeconds
            $verifyCount++
            Write-Host "Verified $($result.Url) hash=$($result.Hash) bytes=$($result.Bytes) attempt=$($result.Attempt)"
        }
    }
    Write-Host "Verified $verifyCount CDN URL(s)."
}

Write-Host 'Launcher manifest, B2 upload, Cloudflare purge, and CDN verification completed.'
