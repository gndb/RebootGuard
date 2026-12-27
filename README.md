# RebootGuard · 重启保护

Windows x64 托盘工具。渲染、训练模型或运行长任务时，尽力拦截普通关机、重启和注销，并尝试取消尚在倒计时内的关机。程序本身不会发起重启。

**[下载 Windows x64 版](https://github.com/gndb/RebootGuard/releases/latest)** · [工作原理与验证范围](docs/IMPLEMENTATION.md) · [反馈问题](https://github.com/gndb/RebootGuard/issues/new/choose)

> 保护只在程序开启、用户保持登录且电脑清醒时生效。强制重启、关键系统操作和极短倒计时仍可能中断任务。重要计算请定期保存进度。

## 直接运行

1. 在发布页的 **Assets** 中选 `RebootGuard-版本号-windows-x64.zip`。GitHub 自动生成的 `Source code` 包仅供编译。
2. 解压到准备长期保留的目录，例如 `文档\RebootGuard`。双击 `RebootGuard.exe` 即可，无需安装脚本。图标可能收在任务栏的隐藏图标里。
3. 点击盾牌查看状态。需要手动重启时，先选 **解除保护（不重启）**，再从 Windows 开始菜单重启。若继续计算，别忘了选 **开启保护**。

![左起绿色暂停、灰色播放和橙色感叹号，底部展示小尺寸托盘图标](assets/preview.png)

| 托盘状态 | 含义与操作 |
| --- | --- |
| 绿色暂停 | 保护已开启。菜单显示本次运行成功取消的倒计时次数。 |
| 灰色播放 | 已解除。程序还在托盘里，可以随时重新开启。 |
| 橙色感叹号 | 倒计时取消异常。打开菜单看错误码。若提示“倒计时取消不可用”，只保留普通会话拦截。 |

程序不区分请求来自 Windows 更新、其他软件还是你本人。没有图标时，再双击一次 EXE。已有实例会打开菜单，尚未运行时则启动并默认开启保护。

## 登录后自动启动

**v1.1.0 起**，点击托盘盾牌，勾选 **登录时启动**。再次点击可取消。即使 PowerShell 提示 `running scripts is disabled`，也可使用这个选项。它只为当前 EXE 创建快捷方式，请先放好文件，之后保持路径不变。勾选表示快捷方式存在，Windows 启动应用设置仍可单独禁用它。

**v1.0.0 用户**也能免脚本自启。复制固定位置的 EXE，按 `Win + R` 输入 `shell:startup` 并回车，在打开的文件夹里右键选“粘贴快捷方式”（可能在“显示更多选项”下）。只需一种自启方式，无需修改 PowerShell 执行策略。[微软启动应用说明](https://support.microsoft.com/zh-cn/windows/experience/startup-boot/configure-startup-applications-in-windows)

- **锁屏或熄屏**　保持登录且机器没有睡眠时，程序可继续工作。睡眠、休眠期间不持续运行，注销后保护结束。
- **退出与自启**　“退出并解除保护”只结束本次运行。想长期停用，先取消登录启动，再退出。程序没有登录前的系统服务。
- **手动更新**　程序不改 Windows 更新策略、服务或电源设置。想单独控制更新的下载和安装，可参阅 [Windows Update 设置](https://learn.microsoft.com/en-us/windows/deployment/update/waas-wu-settings#configure-automatic-updates)。

<details>
<summary>可选安装脚本、升级与卸载</summary>

如果希望固定安装到 `%LOCALAPPDATA%\RebootGuard` 并创建桌面和当前用户启动快捷方式，可在允许执行脚本的 PowerShell 中进入解压目录，运行 `.\install.ps1`。已有同名文件时脚本会停止。脚本最后尝试启动程序，请在托盘检查状态。若有便携版正在运行，请等任务结束再退出旧实例后安装。已经用托盘或手动方式设置自启时，无需再运行脚本。

**升级**　等计算结束，选“退出并解除保护”，备份原 EXE，再把新 EXE 放到同一位置并双击。替换期间保护暂停。若要更换目录，先取消旧的自启。

**卸载**　取消登录启动后退出，删除自己的 EXE 和桌面快捷方式。手动创建的启动快捷方式请在 `shell:startup` 中移除。若遇到同名冲突，先查看快捷方式属性，确认目标后再处理。

</details>

## 构建和验证

使用 Windows x64、PowerShell、Visual Studio 2022 或 Build Tools 的“使用 C++ 的桌面开发”工作负载和 Windows SDK。无需第三方运行库。开发和交互测试环境为 Windows 11 x64，尚未在 Windows 10 上实测。

```powershell
.\build.ps1 -TestsOnly        # 仅运行状态逻辑测试
.\build.ps1                   # 状态测试、编译单 EXE、临时目录快捷方式测试
.\build.ps1 -NativeTests      # 额外检查真实窗口、托盘和定时器，需要交互桌面
.\tests\install-tests.ps1     # 在临时目录检查安装、冲突、回滚和重试
.\package.ps1 -NativeTests    # 重新构建并验证发布包，输出到 dist
```

程序位于 `src/`，测试位于 `tests/`。图标资源在 `assets/`，可通过 `scripts/make-icons.ps1` 重新生成。测试不会发起真实关机、重启或注销。[实现与测试细节](docs/IMPLEMENTATION.md)

仓库目前未指定开源许可证。
