# 工作日志 - 2026-12-15

## [18:30] 动作: 摸底 QtUnblockNeteaseMusic（原打算接手）
- 文件: `/home/agentuser/qunm`（tarball 解压，非 clone）
- 决策: `git clone --recursive` 在本网络挂死（180s 超时）→ 改 `codeload.github.com/.../tar.gz` 取源码
- 核实: 原项目最后提交 2024-09（停更 15 个月），pin 的引擎 v0.27.8-patch.1，落后上游三个版本；10 个 open issue 大半是引擎旧导致 → 建议「升 submodule + CI」而非重写
- 结果: 用户改主意——不接手，改为重写跨平台版

## [18:37] 动作: 立项 UNMDesk（Qt6/C++ 跨平台客户端），用户拍板范围
- 决策: Qt 6 Widgets + C++，Windows + Linux 一套源码；Docker 挂账 M3（含账户密码鉴权）；macOS 不做
- 架构: `core/`（ServerManager + ServerConfig）平台无关；`gui/` 主窗/配置窗/托盘；server = 上游预编译单文件，壳不装 Node

## [19:00] 动作: M0 骨架（CMake + 核心层 + 双平台 CI）→ ERR-001
- 文件: `CMakeLists.txt`、`src/core/{config.h,servermanager.h,servermanager.cpp}`、`src/main.cpp`、`.github/workflows/ci.yml`、`README.md`
- 故障链: `undefined reference to main`（真因：add_executable 列了不存在的 config.cpp）→ `Could NOT find XKB`（缺 libxkbcommon-dev）→ `core/config.h: No such file`（缺 target_include_directories）→ `QFileInfo::filePath(QString)` 不存在（改 QDir）
- 教训: 只看 `tail` 会把 configure 失败误读成链接错，连续无效重建两次
- 验证: 本地零警告，`QT_QPA_PLATFORM=offscreen ./build/UNMDesk --smoke` exit=0 且正确输出「未找到 server」诊断；CI 双矩阵 green

## [19:40] 动作: 推送 + CI 验证（GitHub 仓库由用户建好后）
- 事实: `git push` 无凭据报 `could not read Username`；用户把 PAT 贴进聊天 → 写入 `/root/.git-credentials`（600）并 `credential.helper store`；提醒 revoke
- 验证: CI `Build (win-x64)` / `Build (linux-x64)` 均 success；未认证 API 会 rate limit，带 token 才稳

## [19:58] 动作: M1 GUI + 打包 + Release 流水线 → ERR-002 / ERR-003 / SUC-001 / SUC-002
- 文件: `src/gui/{mainwindow,configdialog}.{h,cpp}`、`src/main.cpp`、`scripts/package-windows.ps1`、`scripts/package-linux.sh`、`.github/workflows/release.yml`
- 故障链: `qApp` 未声明（缺 `#include <QApplication>`）→ `undefined reference to ServerManager::running()`（头里声明了没定义，改内联）→ 端到端排查时 GUI「活着但没拉起 server」，根因是日志只进控件、stdout 无输出（补 qInfo 镜像 + errorOccurred 后才看见 `Please check the availability of match sources`）→ release 资产从 `releases/download` 下载挂死（改 codeload 源码 + app.js 目录形态跑通）→ Release job 因默认 token 无 `contents: write` 失败，rerun 又复用旧 workflow 定义（删 tag 重打才生效）
- 验证: 端到端实测日志 `server 启动: node .../app.js -a 127.0.0.1 -p 23332 -o netease kuwo` + `server 已退出 (exit=1, normal)`（normal 退出正确未触发退避重启）；v0.1.0 Release success，产出 `unmdesk-v0.1.0-linux-x64.tar.gz`、`unmdesk-v0.1.0-win-x64.zip`

## [20:35] 动作: 复盘落盘（dev-expert Step 6）
- 落盘: ERR-001~003、SUC-001~002、`project_memory.md`、索引（脚本生成）
- 待办: 等用户 Win10 实测；M2（AppImage/systemd/证书）在反馈后开工
