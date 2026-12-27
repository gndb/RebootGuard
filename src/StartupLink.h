#pragma once
#include <shlobj.h>
#include <shlwapi.h>
#include <wrl/client.h>
#include <cwchar>

// Only inspect the current user's one named link. Never resolve a missing target
// interactively, follow a reparse point, or replace another installation's link.
namespace StartupLink {
using Microsoft::WRL::ComPtr;
inline constexpr wchar_t description[] = L"重启保护，点击托盘图标可解除保护";
inline constexpr wchar_t legacyDescription[] = L"重启保护：托盘菜单可解除保护；不会主动重启电脑";
// WScript.Shell can lose non-ASCII descriptions on non-Chinese Windows installations.
inline constexpr wchar_t installerDescription[] = L"RebootGuard - Manage restart protection from the tray";

inline HRESULT CheckTarget(HANDLE handle, const wchar_t* exe) {
    BY_HANDLE_FILE_INFORMATION info = {};
    if (!GetFileInformationByHandle(handle, &info)) return HRESULT_FROM_WIN32(GetLastError());
    BYTE bytes[65536];
    if ((info.dwFileAttributes & (FILE_ATTRIBUTE_REPARSE_POINT | FILE_ATTRIBUTE_DIRECTORY)) ||
        info.nFileSizeHigh || !info.nFileSizeLow || info.nFileSizeLow > sizeof(bytes)) return E_INVALIDARG;
    DWORD count = 0;
    if (!ReadFile(handle, bytes, info.nFileSizeLow, &count, nullptr)) return HRESULT_FROM_WIN32(GetLastError());
    if (count != info.nFileSizeLow) return E_FAIL;
    ComPtr<IStream> stream;
    stream.Attach(SHCreateMemStream(bytes, count));
    if (!stream) return E_OUTOFMEMORY;

    ComPtr<IShellLinkW> link;
    ComPtr<IPersistStream> file;
    HRESULT hr = CoCreateInstance(CLSID_ShellLink, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&link));
    if (SUCCEEDED(hr)) hr = link.As(&file);
    if (SUCCEEDED(hr)) hr = file->Load(stream.Get());
    wchar_t target[MAX_PATH] = {}, args[MAX_PATH] = {}, text[MAX_PATH] = {};
    WORD hotkey = 0;
    if (SUCCEEDED(hr)) hr = link->GetPath(target, ARRAYSIZE(target), nullptr, SLGP_RAWPATH);
    if (SUCCEEDED(hr)) hr = link->GetArguments(args, ARRAYSIZE(args));
    if (SUCCEEDED(hr)) hr = link->GetDescription(text, ARRAYSIZE(text));
    if (SUCCEEDED(hr)) hr = link->GetHotkey(&hotkey);
    if (FAILED(hr)) return hr;
    const bool known = !wcscmp(text, description) || !wcscmp(text, legacyDescription) ||
        !wcscmp(text, installerDescription);
    const bool samePath = CompareStringOrdinal(target, -1, exe, -1, TRUE) == CSTR_EQUAL;
#ifdef GUARD_TEST_INSTANCE
    if (!known || !samePath || args[0] || hotkey)
        std::printf("Shortcut mismatch: path=%d, description=%d, arguments=%d, hotkey=%d\n",
            !samePath, !known, !!args[0], !!hotkey);
#endif
    if (args[0] || hotkey || !known || !samePath)
        return HRESULT_FROM_WIN32(ERROR_ALREADY_EXISTS);
    return S_OK;
}

// Validate the same file handle that we remove. Deny writes and renames during the check.
inline HRESULT Inspect(const wchar_t* path, const wchar_t* exe, bool& enabled, bool remove = false) {
    enabled = false;
    HANDLE handle = CreateFileW(path, GENERIC_READ | (remove ? DELETE : 0), FILE_SHARE_READ,
        nullptr, OPEN_EXISTING, FILE_FLAG_OPEN_REPARSE_POINT, nullptr);
    if (handle == INVALID_HANDLE_VALUE) {
        DWORD error = GetLastError();
        return error == ERROR_FILE_NOT_FOUND ? S_OK : HRESULT_FROM_WIN32(error);
    }
    HRESULT hr = CheckTarget(handle, exe);
    if (hr == S_OK && remove) {
        FILE_DISPOSITION_INFO disposition = {TRUE};
        if (!SetFileInformationByHandle(handle, FileDispositionInfo, &disposition, sizeof(disposition)))
            hr = HRESULT_FROM_WIN32(GetLastError());
    }
    CloseHandle(handle);
    enabled = !remove && hr == S_OK;
    return hr;
}

inline HRESULT Set(const wchar_t* path, const wchar_t* exe, bool enable) {
    bool current;
    HRESULT hr = Inspect(path, exe, current, !enable);
    if (FAILED(hr) || !enable || current) return hr;

    ComPtr<IShellLinkW> link;
    ComPtr<IPersistFile> file;
    hr = CoCreateInstance(CLSID_ShellLink, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&link));
    if (SUCCEEDED(hr)) hr = link->SetPath(exe);
    if (SUCCEEDED(hr)) hr = link->SetDescription(description);
    if (SUCCEEDED(hr)) hr = link.As(&file);
    if (FAILED(hr)) return hr;

    // Publish without overwriting a file that appeared since Inspect().
    GUID id;
    wchar_t suffix[40], temporary[MAX_PATH];
    hr = CoCreateGuid(&id);
    if (FAILED(hr)) return hr;
    if (!StringFromGUID2(id, suffix, ARRAYSIZE(suffix)) ||
        wcslen(path) + wcslen(suffix) + 4 >= ARRAYSIZE(temporary))
        return HRESULT_FROM_WIN32(ERROR_FILENAME_EXCED_RANGE);
    wcscpy_s(temporary, path);
    wcscat_s(temporary, suffix);
    wcscat_s(temporary, L".tmp");
    hr = file->Save(temporary, FALSE);
    if (SUCCEEDED(hr) && !MoveFileW(temporary, path))
        hr = HRESULT_FROM_WIN32(GetLastError());
    if (FAILED(hr)) DeleteFileW(temporary);
    return hr;
}

#ifndef GUARD_TEST_INSTANCE
struct MenuEntry {
    wchar_t path[MAX_PATH] = {}, exe[MAX_PATH] = {};
    bool checked = false;
    HRESULT com = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);
    ~MenuEntry() { if (SUCCEEDED(com)) CoUninitialize(); }

    HRESULT Read() {
        if (FAILED(com)) return com;
        DWORD length = GetModuleFileNameW(nullptr, exe, ARRAYSIZE(exe));
        if (!length || length >= ARRAYSIZE(exe)) return HRESULT_FROM_WIN32(ERROR_BAD_PATHNAME);
        HRESULT hr = SHGetFolderPathW(nullptr, CSIDL_STARTUP, nullptr, SHGFP_TYPE_CURRENT, path);
        if (hr != S_OK) return E_FAIL;
        const wchar_t name[] = L"\\重启保护.lnk";
        if (wcslen(path) + ARRAYSIZE(name) > ARRAYSIZE(path))
            return HRESULT_FROM_WIN32(ERROR_FILENAME_EXCED_RANGE);
        wcscat_s(path, name);
        return Inspect(path, exe, checked);
    }
};
#endif
}
