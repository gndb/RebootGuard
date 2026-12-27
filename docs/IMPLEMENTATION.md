# RebootGuard 的工作方式

RebootGuard 运行在当前用户会话中。每个会话用一个命名互斥体限制为一个实例。再次运行会请求已有实例显示托盘菜单。程序使用隐藏的顶层窗口接收会话消息，平时由消息循环等待事件。

## 两条保护路径

| 路径 | 工作方式 | 限制 |
| --- | --- | --- |
| 正常会话结束 | 通过 `ShutdownBlockReasonCreate` 注册说明。开启时对 `WM_QUERYENDSESSION` 返回 `FALSE`，解除后返回 `TRUE`。 | Windows 可以强制结束会话。程序无法保证其他应用尚未开始退出。 |
| 关机倒计时 | 在自身令牌中请求启用 `SE_SHUTDOWN_NAME`。成功后立即检查一次，之后用 1 秒窗口定时器调用 `AbortSystemShutdownW(nullptr)`。 | 只对系统仍允许取消的本机倒计时有效。定时器受调度影响，零秒或极短倒计时可能来不及处理。 |

普通关机、重启和注销都可能触发第一条路径。第二条路径成功时才增加菜单内的取消次数。`WM_ENDSESSION(FALSE)` 后继续运行，收到 `WM_ENDSESSION(TRUE)` 后清理托盘图标、定时器和阻止理由，再退出。

相关接口见 [WM_QUERYENDSESSION](https://learn.microsoft.com/en-us/windows/win32/shutdown/wm-queryendsession)、[ShutdownBlockReasonCreate](https://learn.microsoft.com/en-us/windows/win32/api/winuser/nf-winuser-shutdownblockreasoncreate)、[AbortSystemShutdownW](https://learn.microsoft.com/en-us/windows/win32/api/winreg/nf-winreg-abortsystemshutdownw) 和 [WM_TIMER](https://learn.microsoft.com/en-us/windows/win32/winmsg/wm-timer)。

## 状态与异常

- 开启时必须能够注册关机阻止理由。若无法取得倒计时取消权限，v1.1.0 保留普通会话拦截，显示橙色图标和错误码，停止倒计时轮询。
- 运行中遇到 `5` 或 `1314` 也会停用轮询。权限问题排除后，先解除再开启以重新检查权限。`1116` 表示没有待取消的关机，属于正常情况。其他错误会显示在菜单中，程序继续轮询，成功或返回 `1116` 后恢复。
- 手动解除时先关闭保护状态，再停止定时器并撤销阻止理由。已排队的旧定时器消息在解除状态下不会触发取消操作。
- 收到 Explorer 的 `TaskbarCreated` 后尝试重新添加或更新图标。失败时用独立的 2 秒定时器重试。锁屏或熄屏不会关闭保护，程序不阻止睡眠。
- 程序不联网，不管理其他进程，不修改 Windows 更新、服务或电源设置。手动更新需另行配置。

## 登录启动与安装

便携模式直接运行一个 EXE。只有主动选择“登录时启动”才会更改当前用户启动目录里的 `重启保护.lnk`。程序只管理指向当前 EXE、带有已知安装说明且没有参数和热键的同名快捷方式。读取失败、指向别处、未经标记或属于重解析点的文件会保留。删除时验证和移除针对同一文件句柄。选项无法判断 Windows 是否在任务管理器中禁用了启动项。路径过长时需把 EXE 放到较短的固定目录。

可选的 `install.ps1` 优先使用同目录的 EXE，否则使用 `build/` 下的 EXE。它在当前用户目录复制 EXE，创建桌面和启动快捷方式，随后启动程序。复制或创建快捷方式失败时，脚本尝试撤回本次创建且内容未变的文件。已有同名目标时会拒绝覆盖。可先用 `.\install.ps1 -WhatIf` 查看计划。

## 如何复核一次发布

1. 在干净检出中设置 `VERSION` 为三段数字。`build.ps1` 自动定位 MSVC 与 Windows SDK，将版本写入 EXE 的文件属性。
2. 在有 Explorer 托盘的交互式桌面上运行 `.\package.ps1 -NativeTests`。脚本重新编译并执行测试，拒绝覆盖已有同版本产物。无桌面的 Windows CI 运行 `.\package.ps1`，跳过交互式测试。
3. 运行 `.\tests\install-tests.ps1` 检查临时目录的安装和回滚。需要单独复核发布包时，在同一次构建目录中运行 `.\tests\package-tests.ps1`。它比较当前源码文件、构建出的 EXE、包内清单和外部哈希。重编译后 EXE 的字节可能变化。
4. 在 `dist/` 取得版本化的 `.zip` 和 `.zip.sha256`。ZIP 只含 EXE、安装脚本、README、VERSION、图标预览、本说明和 `SHA256SUMS.txt`。用户可用 `Get-FileHash -Algorithm SHA256 .\RebootGuard-1.1.0-windows-x64.zip` 核对下载文件。

| 验证项目 | 实际覆盖 |
| --- | --- |
| 状态逻辑 | 取消次数、无倒计时、权限错误、暂时错误恢复、解除后忽略旧消息 |
| 自启快捷方式 | 在临时目录用真实 Shell 接口创建、读取、移除，检查不同目标和带参数的同名文件受到保护 |
| 原生交互 | 独立窗口、真实定时器、阻止理由、托盘恢复、权限不足和手动恢复。权限调整与取消接口均为模拟，测试不使用真实启动目录。 |
| 安装和发布 | 临时目录下的安装、同名文件冲突、失败回滚、重试，以及版本号、压缩包文件清单和 SHA-256 |

原生测试只向测试进程自己的窗口发送合成会话消息，不发起系统关机、重启或注销。这些检查没有验证真实更新重启、整夜锁屏、下一次登录自启或特定设备的管理策略。
