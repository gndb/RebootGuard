#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <shellapi.h>
#include "GuardState.h"
#include "SessionOptions.h"
#include "resources.h"
#ifndef GUARD_TEST_INSTANCE
#include "StartupLink.h"
#endif

#ifdef GUARD_TEST_INSTANCE
static const wchar_t ClassName[] = L"RebootGuard.Minimal.2026.Test";
static const wchar_t MutexName[] = L"Local\\RebootGuard.Minimal.2026.Test";
static DWORD testPrivilegeError = ERROR_SUCCESS;
static unsigned long testCancellationCalls = 0;
static ULONGLONG testElapsed = 0;
static bool testCancelOnce = false;
static bool testResumeFailure = false;
#else
static const wchar_t ClassName[] = L"RebootGuard.Minimal.2026";
static const wchar_t MutexName[] = L"Local\\RebootGuard.Minimal.2026";
#endif
static const wchar_t AppName[] = L"重启保护";
static const UINT TrayMessage = WM_APP + 1;
static const UINT ShowMenuMessage = WM_APP + 2;
static const UINT EnableCommand = 1001, ReleaseCommand = 1002, ExitCommand = 1003;
static const UINT PauseCommand = 1005, AwakeCommand = 1006;
static const UINT_PTR PollTimer = 1, TrayRetryTimer = 2, ResumeTimer = 3;
static GuardState guard;
static SessionOptions options;
static DWORD resumeError = ERROR_SUCCESS;
static NOTIFYICONDATAW tray = {};
static UINT taskbarCreated;
static bool trayPresent = false;
static bool blockReasonRegistered = false;
static HICON activeIcon, releasedIcon, errorIcon;

static ULONGLONG Now() {
#ifdef GUARD_TEST_INSTANCE
    return GetTickCount64() + testElapsed;
#else
    return GetTickCount64();
#endif
}

static void ErrorBox(HWND window, const wchar_t* action, DWORD error) {
    wchar_t message[256];
    wsprintfW(message, L"%s\nWindows 错误码：%lu\n未获得完整保护。", action, error);
    MessageBoxW(window, message, AppName, MB_OK | MB_ICONERROR);
}

static DWORD EnableShutdownPrivilege() {
#ifdef GUARD_TEST_INSTANCE
    return testPrivilegeError;
#else
    HANDLE token = nullptr;
    if (!OpenProcessToken(GetCurrentProcess(), TOKEN_ADJUST_PRIVILEGES | TOKEN_QUERY, &token))
        return GetLastError();
    TOKEN_PRIVILEGES privileges = {};
    privileges.PrivilegeCount = 1;
    if (!LookupPrivilegeValueW(nullptr, SE_SHUTDOWN_NAME, &privileges.Privileges[0].Luid)) {
        DWORD error = GetLastError();
        CloseHandle(token);
        return error;
    }
    privileges.Privileges[0].Attributes = SE_PRIVILEGE_ENABLED;
    SetLastError(ERROR_SUCCESS);
    BOOL adjusted = AdjustTokenPrivileges(token, FALSE, &privileges, 0, nullptr, nullptr);
    DWORD error = GetLastError();
    CloseHandle(token);
    return adjusted ? error : (error ? error : ERROR_ACCESS_DENIED);
#endif
}

static unsigned long CancelPending() {
#ifdef GUARD_TEST_INSTANCE
    // Native UI tests register a real block reason, but never cancel a system shutdown.
    ++testCancellationCalls;
    if (testCancelOnce) { testCancelOnce = false; return ERROR_SUCCESS; }
    return ERROR_NO_SHUTDOWN_IN_PROGRESS;
#else
    if (AbortSystemShutdownW(nullptr)) return ERROR_SUCCESS;
    return GetLastError();
#endif
}

static void FormatFailure(wchar_t* message) {
    if (resumeError) {
        wsprintfW(message, L"恢复失败，到期后自动重试（错误 %lu）", resumeError);
        return;
    }
    wsprintfW(message, guard.polling ? L"倒计时取消异常（错误 %lu）" :
        L"仅尽力拦截普通关机、重启和注销，倒计时取消不可用（错误 %lu）", guard.error);
}

static void UpdateAppearance(HWND window) {
    wchar_t failure[128];
    const wchar_t* title = options.Paused() ? L"重启保护：已暂停（到时自动恢复）" :
        !guard.enabled ? L"重启保护：已解除" :
        L"重启保护：已开启（尽力拦截）";
    if (guard.error || resumeError) {
        FormatFailure(failure);
        title = failure;
    }
    SetWindowTextW(window, title);
    lstrcpynW(tray.szTip, title, ARRAYSIZE(tray.szTip));
    tray.hIcon = (guard.error || resumeError) ? errorIcon : (guard.enabled ? activeIcon : releasedIcon);
    tray.uFlags = NIF_ICON | NIF_TIP | NIF_MESSAGE;
    if (trayPresent && !Shell_NotifyIconW(NIM_MODIFY, &tray)) {
        trayPresent = false;
        SetTimer(window, TrayRetryTimer, 2000, nullptr);
    }
}

static void AddTray(HWND window) {
    UpdateAppearance(window);
    // TaskbarCreated can also mean a DPI change, with our icon still present.
    trayPresent = Shell_NotifyIconW(NIM_ADD, &tray) != FALSE ||
        Shell_NotifyIconW(NIM_MODIFY, &tray) != FALSE;
    if (trayPresent) KillTimer(window, TrayRetryTimer);
    else SetTimer(window, TrayRetryTimer, 2000, nullptr);
}

static void Poll(HWND window) {
    if (!guard.polling) return;
    DWORD previousError = guard.error;
    unsigned long previousCount = guard.cancelled;
    guard.Tick(CancelPending);
    if (guard.cancelled != previousCount) {
        SYSTEMTIME localTime;
        GetLocalTime(&localTime);
        options.Record(localTime);
    }
    if (!guard.polling) KillTimer(window, PollTimer);
    if (guard.error != previousError) UpdateAppearance(window);
}

static bool ActivationFailed(HWND window, const wchar_t* action, DWORD code) {
    if (!code) code = ERROR_GEN_FAILURE;
    if (!options.Paused()) ErrorBox(window, action, code);
    else if (resumeError != code) {
        // Keep the timer armed. Do not block unattended recovery with a modal dialog.
        resumeError = code;
        UpdateAppearance(window);
    }
    return false;
}

static bool SetProtection(HWND window, bool enabled) {
    if (enabled == guard.enabled && !options.Paused()) return true;
    if (enabled) {
#ifdef GUARD_TEST_INSTANCE
        if (testResumeFailure && options.Paused())
            return ActivationFailed(window, L"Test failure", ERROR_BUSY);
#endif
        if (!ShutdownBlockReasonCreate(window, L"后台计算正在运行。请先在“重启保护”托盘菜单解除保护。"))
            return ActivationFailed(window, L"无法注册关机拦截理由。", GetLastError());
        blockReasonRegistered = true;
        DWORD privilegeError = EnableShutdownPrivilege();
        if (!privilegeError && !SetTimer(window, PollTimer, 1000, nullptr)) {
            DWORD error = GetLastError();
            ShutdownBlockReasonDestroy(window);
            blockReasonRegistered = false;
            return ActivationFailed(window, L"无法启动倒计时检查。", error);
        }
        guard.SetEnabled(true, privilegeError);
        if (guard.polling) Poll(window);
    } else {
        // KillTimer does not discard already queued WM_TIMER messages.
        guard.SetEnabled(false);
        KillTimer(window, PollTimer);
        if (blockReasonRegistered) ShutdownBlockReasonDestroy(window);
        blockReasonRegistered = false;
    }
    if (options.Paused()) {
        KillTimer(window, ResumeTimer);
        options.ClearPause();
        resumeError = ERROR_SUCCESS;
    }
    UpdateAppearance(window);
    return true;
}

static void PauseProtection(HWND window) {
    if (!guard.enabled) return;
    // Keep the guard active if there is no way to resume it automatically.
    if (!SetTimer(window, ResumeTimer, 1000, nullptr)) {
        MessageBoxW(window, L"无法启动恢复计时器，保护仍然开启。", AppName, MB_OK | MB_ICONWARNING);
        return;
    }
    SetProtection(window, false);
    options.Pause(Now());
    UpdateAppearance(window);
}

static void ResumeIfDue(HWND window) {
    if (options.Due(Now())) SetProtection(window, true);
}

static void AppendHistory(HMENU menu) {
    HMENU history = options.Count() ? CreatePopupMenu() : nullptr;
    if (!history) {
        AppendMenuW(menu, MF_STRING | MF_GRAYED, 0, L"取消记录（暂无）");
        return;
    }
    for (unsigned i = 0; i < options.Count(); ++i) {
        const SYSTEMTIME& t = options.Recent(i);
        wchar_t stamp[48];
        wsprintfW(stamp, L"%04u-%02u-%02u  %02u:%02u:%02u", t.wYear, t.wMonth, t.wDay,
            t.wHour, t.wMinute, t.wSecond);
        AppendMenuW(history, MF_STRING | MF_DISABLED, 0, stamp);
    }
    if (!AppendMenuW(menu, MF_POPUP, reinterpret_cast<UINT_PTR>(history), L"取消记录"))
        DestroyMenu(history);
}

static void ShowMenu(HWND window) {
    ResumeIfDue(window);
    HMENU menu = CreatePopupMenu();
    if (!menu) return;
    wchar_t status[128];
    if (guard.error || resumeError) FormatFailure(status);
    else if (guard.enabled) wsprintfW(status, L"保护已开启 · 已取消 %lu 次倒计时", guard.cancelled);
    else if (options.Paused()) {
        unsigned left = options.SecondsLeft(Now());
        wsprintfW(status, L"保护已暂停 · %u 分 %02u 秒后恢复", left / 60, left % 60);
    }
    else lstrcpyW(status, L"保护已解除，可以手动重启");
    AppendMenuW(menu, MF_STRING | MF_DISABLED, 0, status);
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(menu, MF_STRING | (guard.enabled ? MF_CHECKED : 0), EnableCommand, L"开启保护");
    AppendMenuW(menu, MF_STRING | (guard.enabled ? 0 : MF_GRAYED) | (options.Paused() ? MF_CHECKED : 0),
        PauseCommand, L"暂停保护 10 分钟");
    AppendMenuW(menu, MF_STRING | (!guard.enabled && !options.Paused() ? MF_CHECKED : 0),
        ReleaseCommand, L"解除保护（不重启）");
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    AppendHistory(menu);
    AppendMenuW(menu, MF_STRING | (options.Awake() ? MF_CHECKED : 0), AwakeCommand, L"防止自动睡眠");
#ifndef GUARD_TEST_INSTANCE
    constexpr UINT startupCommand = 1004;
    StartupLink::MenuEntry startup;
    HRESULT startupResult = startup.Read();
    AppendMenuW(menu, MF_STRING | (startup.checked ? MF_CHECKED : 0), startupCommand,
        SUCCEEDED(startupResult) ? L"登录时启动" : L"登录时启动（查看问题）");
#endif
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(menu, MF_STRING, ExitCommand, L"退出并解除保护");
    POINT point;
    GetCursorPos(&point);
    SetForegroundWindow(window);
    UINT choice = static_cast<UINT>(TrackPopupMenu(menu, TPM_RETURNCMD | TPM_NONOTIFY | TPM_RIGHTBUTTON,
        point.x, point.y, 0, window, nullptr));
    PostMessageW(window, WM_NULL, 0, 0);
    DestroyMenu(menu);
#ifndef GUARD_TEST_INSTANCE
    if (choice == AwakeCommand) {
        if (!options.SetAwake(!options.Awake(), SetThreadExecutionState))
            MessageBoxW(window, L"无法切换防止自动睡眠，原设置不变。", AppName, MB_OK | MB_ICONWARNING);
        return;
    }
    // Require an actual menu selection. No startup mutation via WM_COMMAND.
    if (choice == startupCommand) {
        if (SUCCEEDED(startupResult))
            startupResult = StartupLink::Set(startup.path, startup.exe, !startup.checked);
        if (FAILED(startupResult)) {
            wchar_t message[256];
            wsprintfW(message, L"无法设置登录启动（0x%08lX）。\n请打开 shell:startup 检查同名快捷方式和路径。"
                L"\n当前保护状态不变。", static_cast<DWORD>(startupResult));
            MessageBoxW(window, message, AppName, MB_OK | MB_ICONWARNING);
        }
        return;
    }
#endif
    if (choice) SendMessageW(window, WM_COMMAND, choice, 0);
}

static void Cleanup(HWND window) {
    SetProtection(window, false);
#ifndef GUARD_TEST_INSTANCE
    options.SetAwake(false, SetThreadExecutionState);
#endif
    KillTimer(window, TrayRetryTimer);
    if (trayPresent) Shell_NotifyIconW(NIM_DELETE, &tray);
    trayPresent = false;
}

static LRESULT CALLBACK WindowProc(HWND window, UINT message, WPARAM wParam, LPARAM lParam) {
    if (taskbarCreated && message == taskbarCreated) {
        trayPresent = false;
        AddTray(window);
        return 0;
    }
    switch (message) {
#ifdef GUARD_TEST_INSTANCE
    case WM_APP + 100: return testCancellationCalls;
    case WM_APP + 101: testPrivilegeError = static_cast<DWORD>(wParam); return 0;
    case WM_APP + 102: testElapsed += 600001; return 0;
    case WM_APP + 103: testCancelOnce = true; Poll(window); return options.Count();
    case WM_APP + 104: return options.Count();
    case WM_APP + 105: testResumeFailure = wParam != 0; return 0;
#endif
    case WM_QUERYENDSESSION:
        // Includes logoff. Forced/critical shutdown can override this veto.
        // WM_QUERYENDSESSION may arrive before the first timer tick after expiry.
        return (guard.BlocksSession() || options.Due(Now())) ? FALSE : TRUE;
    case WM_ENDSESSION:
        if (wParam) { Cleanup(window); PostQuitMessage(0); }
        return 0;
    case WM_TIMER:
        if (wParam == PollTimer) Poll(window);
        else if (wParam == TrayRetryTimer && !trayPresent) AddTray(window);
        else if (wParam == ResumeTimer) ResumeIfDue(window);
        return 0;
    case WM_POWERBROADCAST:
        if (wParam == PBT_APMRESUMEAUTOMATIC) ResumeIfDue(window);
        return TRUE;
    case TrayMessage:
        if (lParam == WM_RBUTTONUP || lParam == WM_LBUTTONUP) ShowMenu(window);
        return 0;
    case ShowMenuMessage:
        ShowMenu(window);
        return 0;
    case WM_COMMAND:
        if (LOWORD(wParam) == EnableCommand) SetProtection(window, true);
        else if (LOWORD(wParam) == ReleaseCommand) SetProtection(window, false);
        else if (LOWORD(wParam) == PauseCommand) PauseProtection(window);
        else if (LOWORD(wParam) == ExitCommand) DestroyWindow(window);
        return 0;
    case WM_CLOSE:
        // The hidden window is not a user close target; use the explicit tray action.
        return 0;
    case WM_DESTROY:
        Cleanup(window);
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(window, message, wParam, lParam);
}

int WINAPI wWinMain(HINSTANCE instance, HINSTANCE, PWSTR, int) {
    HANDLE mutex = CreateMutexW(nullptr, FALSE, MutexName);
    if (!mutex) { ErrorBox(nullptr, L"无法创建程序实例。", GetLastError()); return 1; }
    if (GetLastError() == ERROR_ALREADY_EXISTS) {
        HWND existing = nullptr;
        for (int attempt = 0; attempt < 20 && !existing; ++attempt) {
            existing = FindWindowW(ClassName, nullptr);
            if (!existing) Sleep(50);
        }
        if (!existing || !PostMessageW(existing, ShowMenuMessage, 0, 0))
            ErrorBox(nullptr, L"无法打开已运行程序的菜单，请查看托盘图标。", existing ? GetLastError() : ERROR_TIMEOUT);
        CloseHandle(mutex);
        return 0;
    }
    if (!SetProcessShutdownParameters(0x3FF, 0)) {
        ErrorBox(nullptr, L"无法设置提前接收关机通知。", GetLastError());
        CloseHandle(mutex);
        return 1;
    }
    activeIcon = LoadIconW(instance, MAKEINTRESOURCEW(IDI_GUARD_ACTIVE));
    releasedIcon = LoadIconW(instance, MAKEINTRESOURCEW(IDI_GUARD_RELEASED));
    errorIcon = LoadIconW(instance, MAKEINTRESOURCEW(IDI_GUARD_ERROR));
    if (!activeIcon || !releasedIcon || !errorIcon) {
        ErrorBox(nullptr, L"无法加载程序图标。", GetLastError());
        CloseHandle(mutex);
        return 1;
    }
    WNDCLASSW windowClass = {};
    windowClass.lpfnWndProc = WindowProc;
    windowClass.hInstance = instance;
    windowClass.hIcon = activeIcon;
    windowClass.lpszClassName = ClassName;
    if (!RegisterClassW(&windowClass)) {
        ErrorBox(nullptr, L"无法注册保护窗口类。", GetLastError());
        CloseHandle(mutex);
        return 1;
    }
    // A hidden top-level window receives session broadcasts; HWND_MESSAGE does not.
    HWND window = CreateWindowExW(0, ClassName, AppName, WS_OVERLAPPED,
        0, 0, 0, 0, nullptr, nullptr, instance, nullptr);
    if (!window) {
        ErrorBox(nullptr, L"无法创建保护窗口。", GetLastError());
        CloseHandle(mutex);
        return 1;
    }
    taskbarCreated = RegisterWindowMessageW(L"TaskbarCreated");
    // Preserve Explorer recovery and the desktop relaunch menu if run elevated.
    // Do not admit WM_COMMAND: lower-integrity callers can only display the menu.
    if (!taskbarCreated ||
        !ChangeWindowMessageFilterEx(window, taskbarCreated, MSGFLT_ALLOW, nullptr) ||
        !ChangeWindowMessageFilterEx(window, ShowMenuMessage, MSGFLT_ALLOW, nullptr)) {
        ErrorBox(window, L"无法配置托盘恢复和菜单入口。", GetLastError());
        DestroyWindow(window);
        CloseHandle(mutex);
        return 1;
    }
    tray.cbSize = sizeof(tray);
    tray.hWnd = window;
    tray.uID = 1;
    tray.uCallbackMessage = TrayMessage;
    AddTray(window);
    if (!SetProtection(window, true)) {
        DestroyWindow(window);
        CloseHandle(mutex);
        return 1;
    }
    MSG message;
    BOOL received;
    while ((received = GetMessageW(&message, nullptr, 0, 0)) > 0) {
        TranslateMessage(&message);
        DispatchMessageW(&message);
    }
    if (IsWindow(window)) { Cleanup(window); DestroyWindow(window); }
    CloseHandle(mutex);
    return received == -1 ? 1 : 0;
}
