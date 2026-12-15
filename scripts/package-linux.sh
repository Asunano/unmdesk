#!/usr/bin/env bash
# 打包 Linux tar.gz：主程序 + Qt 依赖(linuxdeployqt 可选) + server bundle
# 用法: scripts/package-linux.sh <版本号> [server版本，默认 v0.29.0]
set -euo pipefail
VER="${1:?usage: package-linux.sh <version> [server-version]}"
SRV="${2:-v0.29.0}"

rm -rf dist && mkdir -p dist
cp build/UNMDesk dist/
cp README.md dist/
curl -sL "https://github.com/UnblockNeteaseMusic/server/releases/download/${SRV}/unblockneteasemusic-linux-x64" -o dist/unblockneteasemusic
curl -sL "https://raw.githubusercontent.com/UnblockNeteaseMusic/server/${SRV}/ca.crt" -o dist/ca.crt
chmod +x dist/unblockneteasemusic dist/UNMDesk

tar czf "unmdesk-${VER}-linux-x64.tar.gz" -C dist .
echo "打包完成: unmdesk-${VER}-linux-x64.tar.gz（注意：Qt 运行库依赖系统安装的 qt6，正式发布应换 linuxdeployqt/AppImage）"
