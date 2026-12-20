# Changelog

## v1.4.0

Windows 10 / 11 · x64 and Windows 11 · ARM64 portable builds

- **冲突优先扫描。** Explorer 队列先检查弹窗点名的文件，再扫描目录中的共享冲突。找到的文件会陆续显示。深度扫描会补充可读取的加载模块。手动检测继续列出允许共享删除的占用。
- **按文件筛选和处理。** 可按文件名、进程名或 PID 搜索，切换仅看冲突，跳到下一项。支持正常关闭、强制结束和逐项结果。隐藏的勾选项会保留，但不参加当前操作。
- **批量操作不占用窗口线程。** 先核对并停止原 Explorer 任务，再复查文件身份。只处理确认清单中的文件和空文件夹。
- **只读命令行和诊断。** 使用 `--list --json` 检测多个路径。`--diagnostics` 只输出计数、时间和错误码。托盘可复制当前会话的诊断。
- **分发。** 提供 x64 和 ARM64 便携产物、SHA-256 校验和 GitHub 构建来源证明。提供 WinGet 清单文件，社区源上架状态以 WinGet 为准。发布 EXE 尚未做 Authenticode 签名。

**English** — Explorer reviews prioritize sharing conflicts and stream results. Filter by file name, process or PID. Review individual outcomes, request normal app closure, force quit, or delete explicitly checked files and empty directories. The read-only `--list` CLI supports JSON and redacted diagnostic output.

## v1.3.0

First compact, per-file review with shared-process grouping and a three-state header checkbox.

## v1.2.1

Localized known folders and read-only results for unverified Explorer selections.
