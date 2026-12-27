#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <cstdio>
#include "StartupLink.h"

// The build script supplies a unique directory. Never use a real Startup folder.
#define CHECK(expr) do { if (!(expr)) { std::printf("FAIL line %d: %s\n", __LINE__, #expr); return 1; } } while (0)

static int CheckLinks(const wchar_t* path, const wchar_t* exe, const wchar_t* other) {
    bool enabled = false;
    CHECK(StartupLink::Inspect(path, exe, enabled) == S_OK && !enabled);
    CHECK(SUCCEEDED(StartupLink::Set(path, exe, true)));
    CHECK(StartupLink::Inspect(path, exe, enabled) == S_OK && enabled);
    CHECK(SUCCEEDED(StartupLink::Set(path, exe, true)));
    CHECK(FAILED(StartupLink::Set(path, other, true)));
    CHECK(FAILED(StartupLink::Set(path, other, false)));
    CHECK(StartupLink::Inspect(path, exe, enabled) == S_OK && enabled);
    CHECK(SUCCEEDED(StartupLink::Set(path, exe, false)));
    CHECK(StartupLink::Inspect(path, exe, enabled) == S_OK && !enabled);

    // A customized shortcut with extra arguments is not ours to remove.
    StartupLink::ComPtr<IShellLinkW> link;
    StartupLink::ComPtr<IPersistFile> file;
    CHECK(SUCCEEDED(CoCreateInstance(CLSID_ShellLink, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&link))));
    CHECK(SUCCEEDED(link->SetPath(exe)));
    CHECK(SUCCEEDED(link.As(&file)));
    CHECK(SUCCEEDED(file->Save(path, FALSE)));
    CHECK(FAILED(StartupLink::Set(path, exe, false))); // Unmarked custom link.
    CHECK(SUCCEEDED(link->SetDescription(StartupLink::legacyDescription)));
    CHECK(SUCCEEDED(file->Save(path, FALSE)));
    CHECK(StartupLink::Inspect(path, exe, enabled) == S_OK && enabled);
    CHECK(SUCCEEDED(link->SetHotkey(MAKEWORD('R', HOTKEYF_CONTROL | HOTKEYF_ALT))));
    CHECK(SUCCEEDED(file->Save(path, FALSE)));
    CHECK(FAILED(StartupLink::Set(path, exe, false)));
    CHECK(SUCCEEDED(link->SetHotkey(0)));
    CHECK(SUCCEEDED(link->SetArguments(L"-custom")));
    CHECK(SUCCEEDED(file->Save(path, FALSE)));
    CHECK(FAILED(StartupLink::Set(path, exe, false)));
    CHECK(GetFileAttributesW(path) != INVALID_FILE_ATTRIBUTES);
    return 0;
}

int wmain(int argc, wchar_t** argv) {
    CHECK(argc == 4);
    // Read the installer output through the same Unicode API used by the tray.
    if (wcscmp(argv[1], L"--inspect") == 0) {
        CHECK(SUCCEEDED(CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED)));
        bool enabled = false;
        HRESULT result = StartupLink::Inspect(argv[2], argv[3], enabled);
        CoUninitialize();
        if (result != S_OK || !enabled) {
            std::printf("Installer shortcut was not recognized (0x%08lX)\n", static_cast<DWORD>(result));
            return 1;
        }
        return 0;
    }
    wchar_t path[MAX_PATH] = {};
    CHECK(swprintf_s(path, L"%s\\重启保护.lnk", argv[1]) > 0);
    CHECK(SUCCEEDED(CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED)));
    CHECK(CreateDirectoryW(argv[1], nullptr));
    int result = CheckLinks(path, argv[2], argv[3]);
    CoUninitialize();
    if (GetFileAttributesW(path) != INVALID_FILE_ATTRIBUTES) CHECK(DeleteFileW(path));
    CHECK(RemoveDirectoryW(argv[1]));
    if (!result) std::puts("Startup shortcut checks in isolated directory: PASS");
    return result;
}
