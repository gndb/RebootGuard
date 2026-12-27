# RebootGuard

**[Download v1.2.0 · Windows x64 ZIP](https://github.com/gndb/RebootGuard/releases/download/v1.2.0/RebootGuard-1.2.0-windows-x64.zip)** · [Latest release and checksum](https://github.com/gndb/RebootGuard/releases/latest) · [简体中文](README.md)

RebootGuard helps protect long-running jobs from ordinary shutdown, restart and sign-out requests. It also tries to cancel pending shutdown and restart countdowns. It runs from a single EXE, starts with protection on and never initiates a restart.

> **Save checkpoints regularly.** Forced restarts, critical system operations and very short countdowns can still interrupt work. RebootGuard treats requests from Windows Update, other software and you alike. It leaves Windows Update settings unchanged.

## Get started

1. **Extract and run.** Unzip the download to a folder you plan to keep. Double-click `RebootGuard.exe`. If PowerShell says `running scripts is disabled`, skip the optional installer. No policy changes are needed.
2. **Check the shield.** Click it in the notification area or hidden icons. If you cannot find it, run the EXE again. A running instance will open its menu.
3. **Start at sign-in if needed.** Check **登录时启动** and keep the EXE in place. A check mark means the current user has a matching startup shortcut. If the app does not start next time, check Startup apps in Task Manager.

![RebootGuard tray menu in Chinese](assets/menu.png)

The menu is in Chinese. Use these labels to find each command.

| Goal | Tray menu |
| --- | --- |
| Pause briefly | Choose **暂停保护 10 分钟**. Shutdown, restart and sign-out can proceed during this time. Protection returns after ten minutes. Choose **开启保护** to resume early. |
| Restart manually | Choose **解除保护（不重启）**, then restart from the Windows Start menu. If you keep working, choose **开启保护** to resume. Protection defaults to on at the next launch. |
| Run overnight | With protection on, check **防止自动睡眠** to request that Windows stay awake while idle. This is off by default and lasts only for this run. It stays on when you pause or disable protection. Uncheck it or exit the app to stop it. |
| Check cancellations | **取消记录** shows local times for the last five successful countdown cancellations, excluding ordinary session vetoes. The history stays in memory and disappears on exit. No log is written. |

**Locking the screen or turning the display off** leaves protection active while you are signed in and the PC is awake. The idle sleep option lets the display turn off. It cannot prevent sleep caused by closing the lid, pressing the power button or choosing Sleep. The app cannot keep running during sleep or hibernation. Signing out ends protection.

![Green pause, gray play and orange warning icons](assets/preview.png)

| Icon | Meaning |
| --- | --- |
| Green pause | Protection is on. |
| Gray play | Protection is paused or off. |
| Orange warning | Check the error code. **倒计时取消不可用** means only the session-end check remains active. **恢复失败** means the app will retry after the pause expires. |

## Install, upgrade or remove

- **Optional installer.** To copy the program to `%LOCALAPPDATA%\RebootGuard` and create desktop and startup shortcuts, run `.\install.ps1` from the extracted folder if your policy allows scripts. The installer refuses to overwrite existing files. Portable users can skip it.
- **Upgrade.** Wait for your job to finish. Choose **退出并解除保护** to exit, back up the old EXE, replace it at the same path and run the new EXE. Protection stops during replacement. Disable startup first if moving the EXE. If you created a shortcut manually for v1.0.0, avoid adding a second one.
- **Remove.** Uncheck **登录时启动** before exiting, then delete the EXE and its desktop shortcut. For manual startup shortcuts, press `Win + R`, enter `shell:startup` and verify the target before deleting. Exiting alone keeps the startup setting.

## Build and test

Use Windows x64, PowerShell, Visual Studio 2022 or Build Tools with Desktop development with C++, and the Windows SDK. Development is on Windows 11 x64. Windows 10 remains untested.

```powershell
.\build.ps1                   # Compile and test state logic and temporary shortcuts
.\build.ps1 -NativeTests      # Also test windows, tray and timers on an interactive desktop
.\tests\install-tests.ps1     # Test installation and rollback in temporary folders
.\package.ps1 -NativeTests    # Rebuild and verify a release archive in dist
```

Tests do not initiate a real shutdown, restart or sign-out. [Implementation and test scope (Chinese)](docs/IMPLEMENTATION.md) · [Report an issue](https://github.com/gndb/RebootGuard/issues/new/choose)

The source is public. No license has been specified.
