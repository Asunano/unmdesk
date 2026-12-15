# 错误索引（确定性定位：命中触发词 → 只读对应单条）

> 每行以 `年/月/` 前缀开头（直接定位 `errors/<年>/<月>/ERR-XXX.md`）；根因分类等字段存单条文件，索引不重复列。
> 索引＝生成物，禁手工编辑；改单条后重跑 `python scripts/err_index_gen.py --out <记忆根>/error_index.md`。

## 活跃坑
2026/12/ERR-001 | CMake Generate step failed/add_executable/undefined reference to main/target_include_directories/xkbcommon | CMake 报 `undefined reference to main` 时真因常在 configure 阶段（源清单里列了不存在的 .cpp、缺 XKB、缺 include 目录）；只看 tail 会把「配置失败」误读成链接错误，连做两次无效重建。
2026/12/ERR-002 | qInfo/errorOccurred/readyReadStandardOutput/QProcess/QT_QPA_PLATFORM/offscreen/日志窗 | GUI 把子进程日志只写进日志控件时，无头端到端测试什么都看不到；QProcess 启动失败只发 errorOccurred，不接就是静默失败——先补观测面再排查。
2026/12/ERR-003 | contents: write/permissions/softprops/action-gh-release/GITHUB_TOKEN/rerun/workflow_run | 默认 GITHUB_TOKEN 无写 Release 权限，release job 须显式 `permissions: contents: write`；改完 workflow 再 rerun 旧 run 仍按旧定义执行，必须删 tag 重打才生效。

## 归档区
（单条数≥30 / 索引>50 行 / 单条>500 行 ⇒ 触发归档评审；实际迁移限「末核>12个月且非环境级」或「连续 12 个月零复用且 Recurrence-Count=1」，索引移入此处；单条不移动目录）
