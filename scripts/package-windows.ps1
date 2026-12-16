param(
    [Parameter(Mandatory = $true)][string]$Version,
    [string]$ServerVersion = "",
    [string]$ServerSha256 = "",
    [string]$CaSha256 = "",
    [switch]$UiOnly
)

$ErrorActionPreference = "Stop"
Set-StrictMode -Version Latest

$repoRoot = Split-Path -Parent $PSScriptRoot

if ($Version -notmatch '^[0-9A-Za-z._+-]+$') { throw "非法版本号: $Version" }
if ([string]::IsNullOrWhiteSpace($ServerVersion)) {
    $versionFile = Join-Path $repoRoot "SERVER_VERSION"
    $ServerVersion = (Get-Content -Raw -LiteralPath $versionFile).Trim()
}
if ($ServerVersion -notmatch '^v[0-9A-Za-z._-]+$') { throw "非法 server 版本号: $ServerVersion" }

# 可选的显式覆盖（例如仓库 Variables 注入）；默认用 scripts/upstream-checksums.json 固定校验和
$envServerHash = [Environment]::GetEnvironmentVariable('UNMDESK_SERVER_SHA256')
$envCaHash = [Environment]::GetEnvironmentVariable('UNMDESK_CA_SHA256')
if ([string]::IsNullOrWhiteSpace($ServerSha256) -and $envServerHash) { $ServerSha256 = $envServerHash.Trim() }
if ([string]::IsNullOrWhiteSpace($CaSha256) -and $envCaHash) { $CaSha256 = $envCaHash.Trim() }

$checksumPath = Join-Path $PSScriptRoot "upstream-checksums.json"
$checksums = Get-Content -Raw -LiteralPath $checksumPath | ConvertFrom-Json
$entryProp = $checksums.PSObject.Properties[$ServerVersion]
if ($null -eq $entryProp) { throw "scripts/upstream-checksums.json 中没有 $ServerVersion 的固定校验和，请先补充" }
$entry = $entryProp.Value
if ([string]::IsNullOrWhiteSpace($ServerSha256)) { $ServerSha256 = [string]$entry.server_exe }
if ([string]::IsNullOrWhiteSpace($CaSha256)) { $CaSha256 = [string]$entry.ca_crt }
if (-not $UiOnly -and [string]::IsNullOrWhiteSpace($ServerSha256)) { throw "缺少 $ServerVersion 的 server_exe 校验和" }
if ([string]::IsNullOrWhiteSpace($CaSha256)) { throw "缺少 $ServerVersion 的 ca_crt 校验和" }

function Assert-Sha256 {
    param(
        [Parameter(Mandatory = $true)][string]$Path,
        [Parameter(Mandatory = $true)][string]$Expected,
        [Parameter(Mandatory = $true)][string]$Label
    )
    $actual = (Get-FileHash -Algorithm SHA256 -LiteralPath $Path).Hash.ToLowerInvariant()
    if ($actual -ne $Expected.Trim().ToLowerInvariant()) {
        throw "$Label SHA256 不匹配：期望 $Expected，实际 $actual"
    }
    Write-Host "$Label SHA256 校验通过: $actual"
}

function Test-PeExecutable {
    param([Parameter(Mandatory = $true)][string]$Path)
    $len = (Get-Item -LiteralPath $Path).Length
    if ($len -lt 1048576) { throw "server 文件过小（$len 字节），疑似下载不完整" }
    $fs = [System.IO.File]::OpenRead($Path)
    try {
        $header = [byte[]]::new(2)
        [void]$fs.Read($header, 0, 2)
        if ($header[0] -ne 0x4D -or $header[1] -ne 0x5A) {
            throw "server 文件不是 PE 可执行文件（缺少 MZ 头）"
        }
    }
    finally {
        $fs.Dispose()
    }
}

function Test-PemCertificate {
    param([Parameter(Mandatory = $true)][string]$Path)
    $text = Get-Content -Raw -LiteralPath $Path
    $begin = ([regex]::Matches($text, '-----BEGIN CERTIFICATE-----')).Count
    $end = ([regex]::Matches($text, '-----END CERTIFICATE-----')).Count
    if ($begin -lt 1 -or $begin -ne $end) { throw "ca.crt 不是有效的 PEM 证书" }
}

function Get-CheckedDownload {
    param(
        [Parameter(Mandatory = $true)][string]$Uri,
        [Parameter(Mandatory = $true)][string]$OutFile,
        [Parameter(Mandatory = $true)][string]$ExpectedSha256,
        [Parameter(Mandatory = $true)][string]$Label
    )
    Invoke-WebRequest -Uri $Uri -OutFile $OutFile -UseBasicParsing
    Assert-Sha256 -Path $OutFile -Expected $ExpectedSha256 -Label $Label
}

$dist = Join-Path $repoRoot "dist"
if (Test-Path -LiteralPath $dist) { Remove-Item -LiteralPath $dist -Recurse -Force }
New-Item -ItemType Directory -Path $dist | Out-Null

# 1) Qt 依赖 + 主程序
$exePath = Join-Path $dist "UNMDesk.exe"
Copy-Item -LiteralPath (Join-Path $repoRoot "build/Release/UNMDesk.exe") -Destination $exePath
windeployqt --no-translations --no-system-d3d-compiler --no-opengl-sw $exePath
if ($LASTEXITCODE -ne 0) { throw "windeployqt 失败 (exit=$LASTEXITCODE)" }

$rawBase = "https://raw.githubusercontent.com/UnblockNeteaseMusic/server/$ServerVersion"

if ($UiOnly) {
    # UI-only 覆盖安装：目标目录是旧版完整包，只补主程序/Qt 依赖和 CA 证书
    $caPath = Join-Path $dist "ca.crt"
    Get-CheckedDownload -Uri "$rawBase/ca.crt" -OutFile $caPath -ExpectedSha256 $CaSha256 -Label "ca.crt ($ServerVersion)"
    Test-PemCertificate -Path $caPath
}
else {
    # 2) UnblockNeteaseMusic server（上游预编译 bundle，免 Node）
    $serverPath = Join-Path $dist "unblockneteasemusic.exe"
    Get-CheckedDownload -Uri "https://github.com/UnblockNeteaseMusic/server/releases/download/$ServerVersion/unblockneteasemusic-win-x64.exe" -OutFile $serverPath -ExpectedSha256 $ServerSha256 -Label "unblockneteasemusic.exe ($ServerVersion)"
    Test-PeExecutable -Path $serverPath
    $caPath = Join-Path $dist "ca.crt"
    Get-CheckedDownload -Uri "$rawBase/ca.crt" -OutFile $caPath -ExpectedSha256 $CaSha256 -Label "ca.crt ($ServerVersion)"
    Test-PemCertificate -Path $caPath
    Copy-Item -LiteralPath (Join-Path $repoRoot "README.md") -Destination $dist
    Copy-Item -LiteralPath (Join-Path $repoRoot "LICENSE") -Destination $dist
}

$zip = if ($UiOnly) { "unmdesk-ui-only-$Version-win-x64.zip" } else { "unmdesk-$Version-win-x64.zip" }
$zipPath = Join-Path $repoRoot $zip
if (Test-Path -LiteralPath $zipPath) { Remove-Item -LiteralPath $zipPath -Force }
Compress-Archive -Path (Join-Path $dist '*') -DestinationPath $zipPath
Write-Host "打包完成: $zip"
