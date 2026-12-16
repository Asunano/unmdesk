# UNMDesk

桌面上管理 [UnblockNeteaseMusic/server](https://github.com/UnblockNeteaseMusic/server)（音乐引擎内核）的客户端：托盘常驻、图形化配置启动参数、实时日志、崩溃自动重启。

> 独立项目，代码为全新实现（GPL-3.0，见 [LICENSE](LICENSE)）。
>
> **平台状态**：Windows 提供正式发布包（win-x64）。Linux 目前仅支持从源码构建（CI 会构建并运行单元测试）；自包含发行包（AppImage 等）在 M2 路线中，暂不随 Release 发布。

## 功能

- 自动探测并拉起 UnblockNeteaseMusic server：优先使用预编译可执行文件（免 Node），其次 `app.js` 目录形态（需系统 `node`）
- 失败自动退避重启：首次 1s 起、倍增至 60s 封顶，连续 8 次失败后停止；存活超过 60s 清零计数；正常退出不重启
- 启动前端口预检与就绪确认：以 server 的 `Server running @` 日志确认监听成功；端口冲突、`EADDRINUSE` 等错误会给出中文原因，12s 未确认就绪会提示但仍保持可用
- 状态页信息面板：HTTP 代理地址（可复制）+ HTTPS 拦截状态（端口 / CA 信任 / 有效期）+ 当前音源 / 严格模式 + 最近错误，异常状态高亮提示
- 音源可视化选择：12 个音源复选框多选、拖动调整优先级、常用预设（上游默认 / 常用多源 / 单源），并提示未安装 `yt-dlp` / `youtube-dl` 的外部依赖；状态页“切换音源…”与托盘音源子菜单可一键切换（自动重启 server）
- 配置项：监听地址 / HTTP / HTTPS 端口 / 音源优先级 / 严格模式。保存前校验端口冲突、非法音源、非法监听地址；未保存更改提示与离开确认、重启确认、页内结果反馈、恢复默认二次确认
- 非回环监听地址保存前二次确认（server 无身份验证，绑定 `0.0.0.0` 会暴露给局域网）
- 单实例运行；关窗最小化到托盘（首次关闭有托盘提示）；托盘菜单含状态、启停、复制代理地址、音源预设；开机自启带 `--minimized` 直接进托盘
- 实时日志窗（最近 2000 行，UTF-8，按行缓冲）：自动滚动开关、复制全部、清空、打开日志目录；同时写入文件日志（2 MB 轮转）
- 开机自启（Windows HKCU Run / Linux XDG autostart）；深浅双主题；侧栏“检查更新”跳转 Release 页
- CA 证书信任管理：风险确认、安装 / 移除、清理旧同名 CA、有效期/临期/过期提示（Windows 写入系统根证书库；Linux 写入系统 CA 目录并执行 `update-ca-certificates`）

## 使用

1. 下载 Windows 发布包解压运行 `UNMDesk.exe`
2. 主界面确认状态与日志出现 `Server running @ http://127.0.0.1:23332`（日志在“日志”页）
3. 网易云客户端代理设置为 `127.0.0.1:23332`

> 音源留空 = 使用上游默认（`kugou / bodian / migu / ytdlp`）。可选音源：`qq kugou kuwo bodian migu joox youtube youtubedl ytdlp bilibili bilivideo pyncmd`，不区分大小写。
>
> HTTP 代理无需安装证书。新版网易云客户端有更严格的 SSL 校验；如遇连接失败，可在“配置”页开启 HTTPS 端口并安装 UnblockNeteaseMusic 的 CA 证书。
>
> 首页显示的 `127.0.0.1:23332` 始终是填到网易云客户端里的 HTTP 代理入口；HTTPS 端口（如 `55223`）是上游内部用于拦截网易云 HTTPS 请求的监听端口，不需要填到客户端。首页的 HTTPS 状态行会显示它是否就绪以及 CA 是否已受信任。
>
> **CA 证书安全提示**：上游以固定 `ca.crt` 分发给所有用户，对应的私钥并非仅本机持有。把该 CA 装入系统根证书库，意味着持有该私钥的人可能对这台电脑上的任意 HTTPS 站点进行中间人解密。仅在了解并接受风险时安装；随时可在“配置”页取消勾选“信任 CA 证书”来移除。

## 从源码构建

需要 Qt 6.4+（Widgets、Network、Test 模块）、CMake 3.16+、C++17 编译器：

```sh
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release
cd build
ctest -C Release --output-on-failure
```

单元测试（`tests/`）覆盖参数拼装、配置校验与脏数据清洗、证书指纹/有效期解析、PowerShell 命令编码、Desktop Entry 转义，以及 ServerManager 的启停、重启排队、就绪确认、端口占用预检、启动失败恢复、崩溃退避重启（崩溃信号用例在 Unix 上运行）。CI 配置为在 Ubuntu 22.04 与 Windows 2022 上构建并运行测试；Release 流水线在 Windows 上测试、打包并校验上游文件哈希。

## server 部署形态（自动探测）

核心层在程序目录下按序探测：

1. `unblock*` **可执行文件**（上游预编译 bundle）→ 直接启动（优先）
2. `unblock*` / `server*` **目录**（含 `app.js`）→ 用系统 `node` 启动

## server 版本与发布

- 上游 server 版本唯一来源是根目录的 [`SERVER_VERSION`](SERVER_VERSION)：CMake 读取后注入界面页脚，Windows 打包脚本也读取它，不再多处硬编码。
- 发布时间线通过 `scripts/upstream-checksums.json` 固定每个版本 `unblockneteasemusic-win-x64.exe` 与 `ca.crt` 的 SHA-256。升级 server 时：更新 `SERVER_VERSION` 并在该文件登记新版本校验和（缺失时打包脚本直接失败）。
- `scripts/package-windows.ps1` 下载上游资产后强制校验 SHA-256 与文件格式（PE 可执行文件 / PEM 证书），任一不符即中止；完整包附带 `LICENSE`。
- Linux 原先的 tar.gz 打包脚本不自包含 Qt 运行库、用户机器无法直接运行，已移除；待 M2 用 AppImage 等自包含方案补齐后再随 Release 发布。

## 路线

- [x] M0 骨架 + 核心层 + 双平台 CI
- [x] M1 Windows GUI + 打包发布 + 单元测试
- [ ] M2 Linux 发行（AppImage + systemd 自启动 + 证书安装完善）
- [ ] M3 headless CLI + Docker（含账户密码鉴权）

## License

GPL-3.0，见 [LICENSE](LICENSE)。发布的 Windows 包同时包含上游 UnblockNeteaseMusic/server 的预编译二进制与 CA 证书，再分发时请遵守上游项目的许可要求。
