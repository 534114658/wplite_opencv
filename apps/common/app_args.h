// Demo 共用的命令行解析。
//
// 为什么单独抽出来：每个 demo 各写一遍 argv 循环的后果是"有的写有的忘"——
// reload_demo 就是这么漏掉的，导致 `--layout=` 静默失效、只能改 build 目录下的副本，
// 而源目录的 layout.xml 和副本各自演化必漂移。这跟以前 `configure_file` 那个坑
// 是同一类问题：同一份内容的两个副本，靠人记不住哪个是真的。
//
// 规矩：**任何要热重载的 demo 都必须调 ParseAppArgs**，不许自己硬编码 exe 同目录路径。
#pragma once

#include "platform/win32/host.h"

#include <windows.h>
#include <shellapi.h>

#include <cwchar>
#include <string>

namespace wplite_demo {

inline std::string Narrow(const std::wstring& w) {
    if (w.empty()) return {};
    const int n =
        WideCharToMultiByte(CP_UTF8, 0, w.c_str(), static_cast<int>(w.size()), nullptr, 0, nullptr, nullptr);
    if (n <= 0) return {};
    std::string s(static_cast<size_t>(n), '\0');
    WideCharToMultiByte(CP_UTF8, 0, w.c_str(), static_cast<int>(w.size()), s.data(), n, nullptr, nullptr);
    return s;
}

// 相对路径按"当前工作目录"解析，转绝对路径更稳（热重载要按绝对路径开文件）
inline std::string ToAbsolute(const std::wstring& path) {
    wchar_t buf[MAX_PATH * 4]{};
    const DWORD cap = static_cast<DWORD>(sizeof(buf) / sizeof(buf[0]));
    const DWORD n = GetFullPathNameW(path.c_str(), cap, buf, nullptr);
    if (n == 0 || n >= cap) return Narrow(path);
    return Narrow(std::wstring(buf, n));
}

// exe 所在目录（带结尾反斜杠）
inline std::string ExeDir() {
    wchar_t exe[MAX_PATH]{};
    GetModuleFileNameW(nullptr, exe, MAX_PATH);
    std::wstring d(exe);
    const size_t s = d.find_last_of(L'\\');
    if (s != std::wstring::npos) d.resize(s + 1);
    return Narrow(d);
}

// 解析 --layout=<路径> / --theme=<名字>。
// 没给 --layout 时返回 false，调用方自行决定回退到内嵌布局还是 exe 同目录的 layout.xml。
// 但**必须**先问过 argv —— 这就是这个函数存在的理由。
inline bool ParseAppArgs(int argc, wchar_t** argv, wp::AppOptions& options, bool& sawLayout) {
    sawLayout = false;
    if (!argv) return false;
    bool touched = false;
    constexpr const wchar_t* kLayoutPrefix = L"--layout=";
    constexpr const wchar_t* kThemePrefix = L"--theme=";
    constexpr size_t kLayoutLen = 9;  // wcslen("--layout=")
    constexpr size_t kThemeLen = 8;   // wcslen("--theme=")
    for (int i = 1; i < argc; ++i) {
        const std::wstring arg = argv[i];
        if (arg.rfind(kLayoutPrefix, 0) == 0) {
            options.layoutPath = ToAbsolute(arg.substr(kLayoutLen));
            sawLayout = true;
            touched = true;
        } else if (arg.rfind(kThemePrefix, 0) == 0) {
            options.theme = Narrow(arg.substr(kThemeLen));
            touched = true;
        }
    }
    return touched;
}

// 从 GetCommandLineW 直接取（省得每个 main 都写 CommandLineToArgvW + LocalFree）
inline bool ParseAppArgs(wp::AppOptions& options, bool& sawLayout) {
    int argc = 0;
    LPWSTR* argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    if (!argv) {
        sawLayout = false;
        return false;
    }
    const bool r = ParseAppArgs(argc, argv, options, sawLayout);
    LocalFree(argv);
    return r;
}

}  // namespace wplite_demo
