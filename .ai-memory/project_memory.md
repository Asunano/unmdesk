# 项目记忆：unmdesk（UNMDesk —— 跨平台 UnblockNeteaseMusic 桌面客户端）

> L3 项目级记忆（规则 / 约束 / 已核实事实 / 未决项指针），随项目提交。
> 过程与证据 → `.ai-memory/{YYYYMMDD}/daily.md`；本文件只放「一个月后仍成立且值得读」的条目。
> 负样本册 `errors/`（索引 `error_index.md`）｜正样本册 `success/`（索引 `success_index.md`）
> 纪律：未验证推断禁入本文件；待确认项单列文末。

## 项目事实（2026-12-15 实测）

- 形态：Qt 6.4 / C++17 / CMake 单仓双端（Windows + Linux）桌面客户端；`core/`（ServerManager + ServerConfig，平台无关）+ `gui/`（主窗/配置窗/托盘）。仓库 `Asunano/unmdesk`，本地 `/home/agentuser/unmdesk`。
- 内核用上游 `UnblockNeteaseMusic/server` 的预编译单文件（当前引 v0.29.0：`unblockneteasemusic-win-x64.exe` / `-linux-x64`），**壳不内嵌 Node 运行时**；ServerManager 探测两种部署形态：`unblock*/server*` 目录含 `app.js`（用系统 node）或 `unblock*` 可执行文件（直启）。
- 本地验证环境：Ubuntu 容器，`qt6-base-dev libxkbcommon-dev cmake g++ make` 装齐后本机可编译；无显示环境用 `QT_QPA_PLATFORM=offscreen xvfb-run -a`。Windows 侧只能靠 GitHub Actions 构建（本机无法交叉编译 Qt/MSVC）。
- 本网络端点差异：`api.github.com`、`codeload.github.com` 通；`releases/download` 资产下载与 `git push` 会挂死 / `GnuTLS recv error (-110)`，push 需 3 次重试；未认证调 API 会 rate limit，token 存 `/root/.git-credentials`（只记位置不记值）。
- 当前版本：v0.1.0 已发布（双平台 zip/tar.gz 资产上线）。M0/M1 完成，M2（Linux 发行：AppImage + systemd 自启 + 证书）**等用户 Win10 实测反馈后**才开始。

## 项目约定（Convention）

- **范围**：Windows + Linux 一套源码；Docker 挂账 M3（届时加 headless CLI + 账户密码鉴权）；macOS 不做（无设备验证）。
- **体积红线**：GUI 目标 ≤25 MB/平台；否决 Electron/WinUI 这类 50 MB+ 运行时（用户既有约束）。
- **宿主重启策略**（沿用 DroidBox 验证过的参数）：指数退避 1s→60s 封顶，连败 8 次放弃，存活 >60s 清零计数；**只有 CrashExit 才重启**，normal 退出不重启。
- **日志出口单一**：日志统一走 `onLog`，控件与 `qInfo` 同时输出（见 ERR-002 / SUC-002）；托管外部进程必接 `finished` + `errorOccurred`。
- **默认端口 23332、监听 127.0.0.1**，避开 8080（上游 README 亦如此建议）。
- **更新检查 URL 指向自己仓库**的 raw `update.json`，不指回原项目（fork 后用户检查更新不该跳原作者 Release）。
- 交付节奏：每批 = 代码 + 本地/CI 验证 + 显式列出「未验证项」；Windows 真机行为未验证前不得称「已完整测试」。

## 未决条目（指针，不重复内容）

- v0.1.0 尚未收到用户 Win10 实测结论（托盘/关窗缩托盘/主窗日志/代理能否听歌）；Windows 包体积未对照 25 MB 红线。见 `.ai-memory/20261215/daily.md`。
- M2 全部未做：AppImage/linuxdeployqt、systemd 用户服务、证书安装（Windows `certutil` 提权 / Linux NSS DB）——证书是全平台最硬的一块。
- 上游 issue #46（证书安装失败）属壳侧工作量，未排期；#44（海外 IP）/#47（歌词）属引擎侧，靠升级 upstream 版本回应。
- `.ai-memory/` 未纳入 git（`.gitignore` 未声明）也未提交；`project_memory.md` 按约定应随项目提交。
- 仓库无自动化测试：回归目前只靠 offscreen 冒烟 + 用户真机反馈。

## 待确认（AI 外推，未确认，禁当规则执行）

- 用户 GitHub PAT 两次在聊天里出现过，已建议本轮测完 revoke；是否改为只放 `/root/.git-credentials` 常态化，未见答复。
