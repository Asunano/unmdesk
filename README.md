# UNMDesk

跨平台桌面客户端，用于管理 [UnblockNeteaseMusic/server](https://github.com/UnblockNeteaseMusic/server)（音乐引擎内核）。

Fork 生态说明：功能定位同 [FrzMtrsprt/QtUnblockNeteaseMusic](https://github.com/FrzMtrsprt/QtUnblockNeteaseMusic)（GPL-3.0），但独立实现，目标为 Windows + Linux 双端一套源码。

## 规划

| 阶段 | 内容 | 状态 |
|---|---|---|
| M0 | CMake 骨架 + ServerManager/Config 核心层 + 双平台 CI | ✅ |
| M1 | Windows GUI（托盘/配置/日志）+ server bundle 打包 | 🚧 |
| M2 | Linux 发行（AppImage/deb）+ systemd 自启动 + 证书 | ⏳ |
| M3 | headless CLI + Docker 镜像（含账户密码鉴权） | 挂账 |
| M4 | 多端更新检查、打磨 | ⏳ |

## 构建

需要 Qt 6.4+、CMake 3.16+：

```sh
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release
```

## server 的部署形态（自动探测）

核心层在程序目录下按序探测：

1. `unblock*`/`server*` **目录**（含 `app.js`）→ 用系统 `node` 启动
2. `unblock*` **可执行文件**（上游预编译 bundle）→ 直接启动

## License

GPL-3.0，同上游生态项目。
