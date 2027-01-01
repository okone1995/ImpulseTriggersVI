// xinput1_4.dll loader proxy for the CNF build (cnf.exe).
// Forwards XInput to Windows' own XInput1_4.dll and loads
// ..\mods\ImpulseTriggersVI.dll into the process. XInputSetState is captured
// by the mod when it is active so CNF's grip rumble is merged with triggers.
#include <windows.h>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <cwchar>
#include <string>

namespace {
HMODULE g_self = nullptr;
HMODULE g_real = nullptr;
HMODULE g_mod = nullptr;

using GetStateFn = DWORD (WINAPI*)(DWORD, void*);
using SetStateFn = DWORD (WINAPI*)(DWORD, const void*);
using GetCapsFn = DWORD (WINAPI*)(DWORD, DWORD, void*);
using EnableFn = void (WINAPI*)(BOOL);
using GetBatteryFn = DWORD (WINAPI*)(DWORD, BYTE, void*);
using GetKeystrokeFn = DWORD (WINAPI*)(DWORD, DWORD, void*);
using GetAudioDeviceIdsFn = DWORD (WINAPI*)(DWORD, LPWSTR, UINT*, LPWSTR, UINT*);
using NotifyRumbleFn = int (*)(unsigned short, unsigned short, unsigned int);

GetStateFn g_get_state = nullptr;
SetStateFn g_set_state = nullptr;
GetCapsFn g_get_caps = nullptr;
EnableFn g_enable = nullptr;
GetBatteryFn g_get_battery = nullptr;
GetKeystrokeFn g_get_keystroke = nullptr;
GetAudioDeviceIdsFn g_get_audio = nullptr;
NotifyRumbleFn g_notify = nullptr;

SRWLOCK g_log_lock = SRWLOCK_INIT;
volatile LONG g_resolving = 0;

std::wstring module_path(HMODULE module) {
    wchar_t path[MAX_PATH]{};
    const DWORD n = GetModuleFileNameW(module, path, MAX_PATH);
    return std::wstring(path, n);
}

std::wstring directory_of(const std::wstring& path) {
    const auto slash = path.find_last_of(L"\\/");
    return slash == std::wstring::npos ? L"." : path.substr(0, slash);
}

const std::wstring& proxy_log_path() {
    static std::wstring cached = directory_of(directory_of(module_path(g_self))) +
                                 L"\\logs\\xinput_proxy.log";
    return cached;
}

void log_line(const char* fmt, ...) {
    char body[512]{};
    va_list args;
    va_start(args, fmt);
    const int n = std::vsnprintf(body, sizeof(body), fmt, args);
    va_end(args);
    if (n <= 0) return;
    SYSTEMTIME st{};
    GetLocalTime(&st);
    char line[768]{};
    const int len = std::snprintf(line, sizeof(line), "%04u-%02u-%02u %02u:%02u:%02u.%03u  %s\r\n",
                                  st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond,
                                  st.wMilliseconds, body);
    if (len <= 0) return;
    AcquireSRWLockExclusive(&g_log_lock);
    HANDLE file = CreateFileW(proxy_log_path().c_str(), FILE_APPEND_DATA,
                              FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_ALWAYS,
                              FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file != INVALID_HANDLE_VALUE) {
        DWORD written = 0;
        WriteFile(file, line, static_cast<DWORD>(len), &written, nullptr);
        CloseHandle(file);
    }
    ReleaseSRWLockExclusive(&g_log_lock);
}

template <typename T>
T real_proc(const char* name) {
    if (!g_real) return nullptr;
    return reinterpret_cast<T>(GetProcAddress(g_real, name));
}

void resolve_real() {
    if (g_real) return;
    if (InterlockedCompareExchange(&g_resolving, 1, 0) != 0) {
        while (InterlockedCompareExchange(&g_resolving, 0, 0) != 0) Sleep(0);
        return;
    }
    wchar_t sys[MAX_PATH]{};
    const UINT n = GetSystemDirectoryW(sys, MAX_PATH);
    if (n && n < MAX_PATH) {
        std::wstring full(sys, n);
        full += L"\\XInput1_4.dll";
        HMODULE h = LoadLibraryW(full.c_str());
        if (h && h != g_self) {
            g_real = h;
            g_get_state = real_proc<GetStateFn>("XInputGetState");
            g_set_state = real_proc<SetStateFn>("XInputSetState");
            g_get_caps = real_proc<GetCapsFn>("XInputGetCapabilities");
            g_enable = real_proc<EnableFn>("XInputEnable");
            g_get_battery = real_proc<GetBatteryFn>("XInputGetBatteryInformation");
            g_get_keystroke = real_proc<GetKeystrokeFn>("XInputGetKeystroke");
            g_get_audio = real_proc<GetAudioDeviceIdsFn>("XInputGetAudioDeviceIds");
            log_line("real XInput loaded: %ls (getState=%p setState=%p)", full.c_str(),
                     reinterpret_cast<void*>(g_get_state), reinterpret_cast<void*>(g_set_state));
        } else {
            log_line("ERROR: could not load real XInput from %ls (handle=%p self=%p)", full.c_str(), h, g_self);
        }
    }
    InterlockedExchange(&g_resolving, 0);
}

DWORD WINAPI loader_thread(LPVOID) {
    Sleep(100);
    std::wstring bin = directory_of(module_path(g_self));
    std::wstring mods_path = bin + L"\\..\\mods";
    wchar_t mods_dir[1024]{};
    if (GetFullPathNameW(mods_path.c_str(), 1024, mods_dir, nullptr) == 0) {
        log_line("ERROR: cannot resolve mods folder");
        return 0;
    }
    std::wstring pattern = std::wstring(mods_dir) + L"\\*.dll";
    WIN32_FIND_DATAW fd{};
    HANDLE find = FindFirstFileW(pattern.c_str(), &fd);
    if (find == INVALID_HANDLE_VALUE) {
        log_line("ERROR: no mods folder or no DLLs at %ls (err=%lu)", mods_dir, GetLastError());
        return 0;
    }
    int loaded = 0;
    int failed = 0;
    do {
        if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) continue;
        std::wstring full = std::wstring(mods_dir) + L"\\" + fd.cFileName;
        HMODULE module = LoadLibraryW(full.c_str());
        if (!module) {
            ++failed;
            log_line("ERROR: LoadLibrary failed for %ls (err=%lu)", full.c_str(), GetLastError());
            continue;
        }
        ++loaded;
        log_line("mod loaded: %ls", full.c_str());
        if (lstrcmpiW(fd.cFileName, L"ImpulseTriggersVI.dll") == 0) {
            g_mod = module;
            g_notify = reinterpret_cast<NotifyRumbleFn>(GetProcAddress(g_mod, "ImpulseTriggersVI_XInputRumble"));
            log_line("ImpulseTriggersVI notify=%p", reinterpret_cast<void*>(g_notify));
        }
    } while (FindNextFileW(find, &fd));
    FindClose(find);
    log_line("mods: %d loaded, %d failed", loaded, failed);
    return 0;
}

DWORD last_low = 0xFFFFFFFFul;
DWORD last_high = 0xFFFFFFFFul;
unsigned set_log_count = 0;

void log_set_state(unsigned short low, unsigned short high, bool captured) {
    if (set_log_count > 64 && low == last_low && high == last_high) return;
    if (low == last_low && high == last_high && set_log_count > 8) return;
    last_low = low;
    last_high = high;
    ++set_log_count;
    log_line("XInputSetState low=%u high=%u captured=%d", low, high, captured ? 1 : 0);
}
} // namespace

extern "C" DWORD WINAPI XInputGetState(DWORD index, void* state) {
    if (!g_real) resolve_real();
    return g_get_state ? g_get_state(index, state) : ERROR_DEVICE_NOT_CONNECTED;
}

extern "C" DWORD WINAPI XInputSetState(DWORD index, const void* vibration) {
    unsigned short low = 0;
    unsigned short high = 0;
    if (vibration) {
        std::memcpy(&low, vibration, sizeof(low));
        std::memcpy(&high, static_cast<const char*>(vibration) + sizeof(low), sizeof(high));
    }
    if (g_notify && g_notify(low, high, 0)) {
        log_set_state(low, high, true);
        return ERROR_SUCCESS;
    }
    if (!g_real) resolve_real();
    log_set_state(low, high, false);
    return g_set_state ? g_set_state(index, vibration) : ERROR_DEVICE_NOT_CONNECTED;
}

extern "C" DWORD WINAPI XInputGetCapabilities(DWORD index, DWORD flags, void* capabilities) {
    if (!g_real) resolve_real();
    return g_get_caps ? g_get_caps(index, flags, capabilities) : ERROR_DEVICE_NOT_CONNECTED;
}

extern "C" void WINAPI XInputEnable(BOOL enable) {
    if (!g_real) resolve_real();
    if (g_enable) g_enable(enable);
}

extern "C" DWORD WINAPI XInputGetBatteryInformation(DWORD index, BYTE device_type, void* battery) {
    if (!g_real) resolve_real();
    return g_get_battery ? g_get_battery(index, device_type, battery) : ERROR_DEVICE_NOT_CONNECTED;
}

extern "C" DWORD WINAPI XInputGetKeystroke(DWORD index, DWORD reserved, void* keystroke) {
    if (!g_real) resolve_real();
    return g_get_keystroke ? g_get_keystroke(index, reserved, keystroke) : ERROR_DEVICE_NOT_CONNECTED;
}

extern "C" DWORD WINAPI XInputGetAudioDeviceIds(DWORD index, LPWSTR render_id, UINT* render_count,
                                                LPWSTR capture_id, UINT* capture_count) {
    if (!g_real) resolve_real();
    return g_get_audio ? g_get_audio(index, render_id, render_count, capture_id, capture_count)
                       : ERROR_DEVICE_NOT_CONNECTED;
}

BOOL APIENTRY DllMain(HMODULE module, DWORD reason, LPVOID) {
    if (reason == DLL_PROCESS_ATTACH) {
        g_self = module;
        DisableThreadLibraryCalls(module);
        HANDLE thread = CreateThread(nullptr, 0, loader_thread, nullptr, 0, nullptr);
        if (thread) CloseHandle(thread);
    }
    return TRUE;
}
