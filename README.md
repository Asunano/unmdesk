# UNMDesk

跨平台桌面客户端，用于管理 [UnblockNeteaseMusic/server](https://github.com/UnblockNeteaseMusic/server)（音乐引擎内核）：托盘常驻、图形化配置启动参数、实时日志、崩溃自动重启。目前支持 **Windows + Linux**。

> 独立项目。灵感来自同类工具，代码为全新实现（GPL-3.0）。

## 功能

- 自动探测并拉起 UnblockNeteaseMusic server（预编译可执行文件或 `app.js` + Node 两种形态，均**无需用户装 Node**——预编译形态）
- 崩溃指数退避自动重启（1s 起、60s 封顶、连败 8 次放弃）
- 配置项：监听地址 / HTTP / HTTPS 端口 / 音源优先级 / 严格模式，保存即热重启生效
- 关窗最小化到托盘，server 后台持续服务
- 实时日志窗（最近 2000 行）

## 使用

1. 下载对应平台的发布包解压运行 `UNMDesk`
2. 主界面确认日志出现 `Server running @ http://127.0.0.1:23332`
3. 网易云客户端代理设置为 `127.0.0.1:23332`

> 音源留空 = 使用上游默认（kugou / bodian / migu / ytdlp）。可选音源：`qq kugou kuwo bodian migu joox youtube youtubedl ytdlp bilibili bilivideo pyncmd`。
>
> 新版网易云客户端有更严格的 SSL 校验；如遇连接失败，需启用 HTTPS 端口并把 UnblockNeteaseMusic 的 CA 证书装进系统信任库（后续版本会内置一键安装）。

## 从源码构建

需要 Qt 6.4+、CMake 3.16+：

```sh
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release
```

## server 的部署形态（自动探测）

核心层在程序目录下按序探测：

1. `unblock*`/`server*` **目录**（含 `app.js`）→ 用系统 `node` 启动
2. `unblock*` **可执行文件**（上游预编译 bundle）→ 直接启动

发布包内置上游预编译 bundle，版本随发布记录在 `scripts/` 内。

## 路线

- [x] M0 骨架 + 核心层 + 双平台 CI
- [x] M1 Windows GUI + 打包发布
- [ ] M2 Linux 发行（AppImage + systemd 自启动 + 证书安装）
- [ ] M3 headless CLI + Docker（含账户密码鉴权）

## License

GPL-3.0
