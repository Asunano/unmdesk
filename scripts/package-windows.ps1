param(
    [Parameter(Mandatory=$true)][string]$Version,
    [string]$ServerVersion = "v0.29.0",
    [switch]$UiOnly
)

$ErrorActionPreference = "Stop"

$dist = "dist"
if (Test-Path $dist) { Remove-Item -Recurse -Force $dist }
New-Item -ItemType Directory -Path $dist | Out-Null

# 1) Qt 依赖 + 主程序
Copy-Item build/Release/UNMDesk.exe $dist/
windeployqt --no-translations --no-system-d3d-compiler --no-opengl-sw $dist/UNMDesk.exe

if ($UiOnly) {
    # UI-only 覆盖安装：目标目录是旧版完整包，需补齐分体分发的 CA 证书
    Invoke-WebRequest "https://raw.githubusercontent.com/UnblockNeteaseMusic/server/$ServerVersion/ca.crt" -OutFile "$dist/ca.crt"
}
else {
    # 2) UnblockNeteaseMusic server（上游预编译 bundle，免 Node）
    Invoke-WebRequest "https://github.com/UnblockNeteaseMusic/server/releases/download/$ServerVersion/unblockneteasemusic-win-x64.exe" -OutFile "$dist/unblockneteasemusic.exe"
    # CA 证书与 exe 分体分发（静态文件，repo 根目录），安装 CA 开关依赖它
    Invoke-WebRequest "https://raw.githubusercontent.com/UnblockNeteaseMusic/server/$ServerVersion/ca.crt" -OutFile "$dist/ca.crt"
    Copy-Item README.md $dist/
}

$zip = if ($UiOnly) { "unmdesk-ui-only-$Version-win-x64.zip" } else { "unmdesk-$Version-win-x64.zip" }
if (Test-Path $zip) { Remove-Item $zip }
Compress-Archive -Path "$dist/*" -DestinationPath $zip
Write-Host "打包完成: $zip"
