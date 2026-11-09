// Generated C++ file by Il2CppInspector - http://www.djkaty.com - https://github.com/djkaty
// Helper functions

#include "pch-il2cpp.h"

#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <string>
#include <codecvt>
#include <chrono>
#include <format>
#include "helpers.h"

// Log file location
extern const LPCWSTR LOG_FILE;

// Helper function to get the module base address
uintptr_t il2cppi_get_base_address() {
    return (uintptr_t) GetModuleHandleW(L"GameAssembly.dll");
}

// The game may be started with a working directory that is not the game folder (Steam, a launcher, an
// elevated shell). A relative name then resolves somewhere unwritable, and the old code popped a message
// box for every single log line because it kept going after the failure. Resolve an absolute path once.
static bool LogFilePathWritable(const std::wstring& path)
{
    HANDLE h = CreateFileW(path.c_str(), FILE_APPEND_DATA, FILE_SHARE_READ | FILE_SHARE_WRITE, NULL,
                           OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (h == INVALID_HANDLE_VALUE)
        return false;
    CloseHandle(h);
    return true;
}

static const std::wstring& LogFilePath()
{
    static std::wstring cached;
    static bool resolved = false;
    if (resolved)
        return cached;
    resolved = true;

    // 1) next to the injected module - this is the game folder in every normal injection
    wchar_t modulePath[MAX_PATH]{};
    HMODULE self = nullptr;
    if (GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                           reinterpret_cast<LPCWSTR>(&LogFilePath), &self) && self &&
        GetModuleFileNameW(self, modulePath, MAX_PATH))
    {
        std::wstring path(modulePath);
        const size_t slash = path.find_last_of(L"\\/");
        if (slash != std::wstring::npos)
        {
            path.resize(slash + 1);
            path += L"GTFOHax.log";
            if (LogFilePathWritable(path))
            {
                cached = path;
                return cached;
            }
        }
    }

    // 2) %LOCALAPPDATA%\GTFOHax
    wchar_t buffer[MAX_PATH]{};
    if (GetEnvironmentVariableW(L"LOCALAPPDATA", buffer, MAX_PATH))
    {
        std::wstring folder = std::wstring(buffer) + L"\\GTFOHax";
        CreateDirectoryW(folder.c_str(), nullptr);
        std::wstring path = folder + L"\\GTFOHax.log";
        if (LogFilePathWritable(path))
        {
            cached = path;
            return cached;
        }
    }

    // 3) %TEMP%
    if (GetEnvironmentVariableW(L"TEMP", buffer, MAX_PATH))
    {
        std::wstring path = std::wstring(buffer) + L"\\GTFOHax.log";
        if (LogFilePathWritable(path))
        {
            cached = path;
            return cached;
        }
    }

    cached.clear();     // nowhere writable: log writes become no-ops instead of dialogs
    return cached;
}

// Helper function to append text to a file
void il2cppi_log_write(std::string text) {
    const std::wstring& path = LogFilePath();
    if (path.empty())
        return;

    HANDLE hfile = CreateFileW(path.c_str(), FILE_APPEND_DATA, FILE_SHARE_READ | FILE_SHARE_WRITE, NULL,
                               OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);

    if (hfile == INVALID_HANDLE_VALUE)
        return;                                  // silent: a dialog per line is worse than no log

    auto now = std::chrono::system_clock::now();
    std::string dateString = std::format("[{:%Y-%m-%d %H:%M:%S}] ", now);
    DWORD written;
    WriteFile(hfile, dateString.c_str(), (DWORD)dateString.length(), &written, NULL);
    WriteFile(hfile, text.c_str(), (DWORD) text.length(), &written, NULL);
    WriteFile(hfile, "\r\n", 2, &written, NULL);
    CloseHandle(hfile);
}

// Helper function to open a new console window and redirect stdout there
void il2cppi_new_console() {
    AllocConsole();
    freopen_s((FILE**) stdout, "CONOUT$", "w", stdout);
}

// Helper function to convert Il2CppString to std::string
std::string il2cppi_to_string(Il2CppString* str) {
    if (!str || !str->chars || str->length == 0) return "";

    const wchar_t* wstr = reinterpret_cast<const wchar_t*>(str->chars);
    int size_needed = WideCharToMultiByte(CP_UTF8, 0, wstr, str->length, nullptr, 0, nullptr, nullptr);
    if (size_needed <= 0) return "";

    std::string result(size_needed, 0);
    WideCharToMultiByte(CP_UTF8, 0, wstr, str->length, &result[0], size_needed, nullptr, nullptr);
    return result;
}

// Helper function to convert System.String to std::string
std::string il2cppi_to_string(app::String* str) {
    return il2cppi_to_string(reinterpret_cast<Il2CppString*>(str));
}