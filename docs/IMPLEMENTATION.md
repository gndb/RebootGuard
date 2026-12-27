# RebootGuard 的工作方式

[中文使用说明](../README.md) · [English quick start](../README.en.md)

RebootGuard 是当前用户会话中的 Win32 托盘程序。命名互斥体将每个会话限制为一个实例。再次运行 EXE 会请求已有实例打开菜单。主线程通过隐藏的顶层窗口接收会话和定时器消息。程序不联网，不安装系统服务，也不更改 Windows 更新策略或电源计划。

## 两条保护路径

| 路径 | 行为 | 限制 |
| --- | --- | --- |
| 普通会话结束 | 用 `ShutdownBlockReasonCreate` 注册说明。保护开启时对 `WM_QUERYENDSESSION` 返回 `FALSE`，暂停或解除后返回 `TRUE`。 | 普通关机、重启和注销都可能触发。Windows 可以强制结束会话，其他应用也可能已开始退出。 |
| 本机关机倒计时 | 请求在自身令牌中启用 `SE_SHUTDOWN_NAME`。成功后立即检查一次，随后由约 1 秒的窗口定时器调用 `AbortSystemShutdownW(nullptr)`。 | 只对系统仍允许取消的倒计时有效。消息调度可能延迟，零秒或极短的倒计时可能无法取消。 |

两条路径都不区分请求来源。收到 `WM_ENDSESSION(FALSE)` 后程序继续运行。收到 `WM_ENDSESSION(TRUE)` 后清理资源并退出。登录前和注销后没有后台服务提供保护。

相关接口见 [WM_QUERYENDSESSION](https://learn.microsoft.com/en-us/windows/win32/shutdown/wm-queryendsession)、[ShutdownBlockReasonCreate](https://learn.microsoft.com/en-us/windows/win32/api/winuser/nf-winuser-shutdownblockreasoncreate)、[AbortSystemShutdownW](https://learn.microsoft.com/en-us/windows/win32/api/winreg/nf-winreg-abortsystemshutdownw) 和 [WM_TIMER](https://learn.microsoft.com/en-us/windows/win32/winmsg/wm-timer)。

## 暂停、防睡眠和取消记录

`src/SessionOptions.h` 管理本次运行的三个选项。退出后不会保存这些状态。

- **暂停保护 10 分钟** 暂停两条保护路径。程序根据系统运行时间判断是否到期，改动本地日期和时间不会改变暂停时长。到期后自动尝试恢复，也可提前选择“开启保护”。即使定时器消息延迟，程序在收到会话结束请求时也会检查是否到期。若恢复时无法注册阻止理由或启动轮询，程序将显示橙色警告，到期后继续重试。直接选择“解除保护（不重启）”则需要手动恢复。程序没有发起重启的操作。
- **防止自动睡眠** 默认关闭。开启时用 `SetThreadExecutionState(ES_CONTINUOUS | ES_SYSTEM_REQUIRED)` 请求系统在空闲时保持清醒，允许显示器熄灭。取消勾选时恢复线程先前的执行状态。暂停或解除重启保护不会撤销这项请求。关闭此选项或退出程序即可停止请求。它不阻止合盖、电源键或手动睡眠。锁屏后只要仍登录且电脑清醒，消息循环可继续运行。睡眠或休眠期间无法处理消息。
- **取消记录** 只在 `AbortSystemShutdownW` 返回成功时计数并记录本地时间。内存最多保留最近 5 条，最新的在前。普通会话拦截、没有倒计时和失败的尝试都不写入记录。程序不写日志。

防睡眠请求使用 Windows 的 [SetThreadExecutionState](https://learn.microsoft.com/en-us/windows/win32/api/winbase/nf-winbase-setthreadexecutionstate) 接口。

## 状态与异常

- 开启时必须能注册关机阻止理由。若无法取得取消倒计时的权限，则保留普通会话拦截，显示橙色图标和错误码，停止轮询。
- 轮询中遇到 `5` 或 `1314` 也会停止轮询。解决权限问题后，先解除再开启以重试。`1116` 表示没有待取消的关机，属于正常情况。其他错误会显示在菜单里，程序继续轮询，成功或返回 `1116` 后恢复正常状态。
- 解除时先关闭保护状态，再停止倒计时定时器并撤销阻止理由。排队中的旧定时器消息在解除状态下不会触发取消操作。
- 收到 Explorer 的 `TaskbarCreated` 后尝试重新添加或更新图标。失败时由独立的 2 秒定时器重试。

## 登录启动与安装

便携版只需一个 EXE。主动勾选“登录时启动”会在当前用户启动目录创建 `重启保护.lnk`。程序只管理指向当前 EXE、带有已知安装说明且没有参数和热键的同名快捷方式。读取失败、指向别处、未经标记或属于重解析点的文件会保留。删除时通过同一文件句柄验证并移除。勾选状态无法判断 Windows 是否禁用了启动项。路径过长时可改用较短的固定目录。

可选的 `install.ps1` 优先使用同目录的 EXE，否则使用 `build/` 下的 EXE。脚本将文件复制到 `%LOCALAPPDATA%\RebootGuard`，创建桌面和启动快捷方式，随后尝试启动程序。已有同名目标时拒绝覆盖。复制或创建快捷方式失败时，脚本尝试撤回本次新建且内容未变的文件。可先用 `.\install.ps1 -WhatIf` 查看计划。

## 构建与发布复核

1. 在干净的源码目录确认 `VERSION` 为三段数字。`build.ps1` 自动定位 MSVC 与 Windows SDK，将版本写入 EXE 的文件属性。程序位于 `src/`，测试位于 `tests/`。图标可用 `scripts/make-icons.ps1` 重新生成。
2. 在有 Explorer 托盘的交互式桌面运行 `.\package.ps1 -NativeTests`。脚本重新编译并验证 ZIP，拒绝覆盖已有同版本产物。Windows CI 运行 `.\package.ps1`，跳过交互测试，并用 Windows PowerShell 5.1 复核打包与安装。
3. 运行 `.\tests\install-tests.ps1` 检查安装和回滚。单独复核发布包时，用同一次构建的目录运行 `.\tests\package-tests.ps1`。它比较源码目录中的文件、构建出的 EXE、包内清单和外部哈希。重新编译后 EXE 的字节可能变化。
4. 在 `dist/` 取得版本化的 `.zip` 和 `.zip.sha256`。ZIP 中的 `SHA256SUMS.txt` 列出其他 8 个文件的哈希，包括 EXE、安装脚本、版本文件、中英文 README、图标预览、菜单截图和本说明。

下载者可在 ZIP 所在目录运行以下命令，将结果与同版本 `.zip.sha256` 文件中的值对照。

```powershell
Get-FileHash -Algorithm SHA256 .\RebootGuard-1.2.0-windows-x64.zip
```

| 验证项目 | 覆盖范围 |
| --- | --- |
| 状态逻辑 | 无倒计时、取消次数、权限错误、临时错误恢复、解除后忽略旧消息 |
| 本次运行的选项 | 用模拟时间和电源请求检查暂停到期、提前恢复、防睡眠状态、请求失败和最近 5 条记录的顺序 |
| 自启快捷方式 | 在临时目录用真实 Shell 接口创建、读取和移除快捷方式，确认不同目标和带参数的同名文件受保护 |
| 原生交互 | 独立窗口、真实定时器、阻止理由、托盘恢复、权限不足和手动恢复。权限调整和取消接口均使用模拟，测试不使用真实启动目录。 |
| 安装与发布 | 临时目录下的安装、同名冲突、失败回滚、重试，以及版本号、压缩包文件清单和 SHA-256 |

原生测试只向测试进程自己的窗口发送合成会话消息，不发起系统关机、重启或注销。上述检查没有验证真实更新重启、整夜锁屏、防睡眠实际效果、下一次登录自启或特定设备的管理策略。
