// 【仅 demo 用】给窗口绑 F2 切主题。
//
// 这不是库能力 —— wplite 的 Window / Application **不含任何快捷键**。
// 库只提供 Application::SetTheme(name)（而且不接受"循环"这种语义），
// 键位和"下一个是谁"都由宿主自己决定：
// 真实产品里可能是"设置里选主题"、"菜单项"、"Ctrl+T"、或者根本不提供。
//
// 这个头文件把 demo 们共用的十几行子类化收在一起，避免每个 app 复制粘贴。
#pragma once

#include "platform/win32/application.h"
#include "platform/win32/window.h"
#include "theme/theme.h"

#include <windows.h>

#include <map>
#include <string>

namespace demo {

// 每个窗口各自的原始 WNDPROC。键盘消息只会到**有焦点的窗口**，
// 所以多窗口场景必须每个窗口都挂，不能用单个全局变量（会互相覆盖）。
inline std::map<HWND, WNDPROC>& ThemeHotkeyPrevProcs() {
    static std::map<HWND, WNDPROC> m;
    return m;
}

// 循环到下一个内置主题 —— "下一个是谁" 由宿主自己算：
// 库只提供 SetTheme(name)，不替调用方决定顺序和循环语义。
inline bool CycleToNextThemeDemo() {
    auto* app = wp::Application::Current();
    if (!app) return false;
    const auto& all = wp::theme::All();
    if (all.empty()) return false;

    size_t idx = 0;
    const std::string cur = app->ThemeName();
    for (size_t i = 0; i < all.size(); ++i) {
        if (all[i].name == cur) {
            idx = i;
            break;
        }
    }
    return app->SetTheme(all[(idx + 1) % all.size()].name);
}

inline LRESULT CALLBACK ThemeHotkeyProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    if (msg == WM_KEYDOWN && wp == VK_F2) {
        if (CycleToNextThemeDemo()) return 0; // 切成功就吃掉，避免系统响一声
    }
    auto& m = ThemeHotkeyPrevProcs();
    auto it = m.find(hwnd);
    if (it != m.end() && it->second) return CallWindowProcW(it->second, hwnd, msg, wp, lp);
    return DefWindowProcW(hwnd, msg, wp, lp);
}

// 在 Show() 之后调用。注意：wplite 用 GWLP_USERDATA 存内部 Impl*，
// 这里只替换 WNDPROC，两者互不干扰。重复调用同一窗口是幂等的。
inline void InstallThemeHotkeyF2(wp::Window& window) {
    HWND hwnd = static_cast<HWND>(window.Handle());
    if (!hwnd) return;
    auto& m = ThemeHotkeyPrevProcs();
    if (m.count(hwnd)) return;
    WNDPROC prev = reinterpret_cast<WNDPROC>(GetWindowLongPtrW(hwnd, GWLP_WNDPROC));
    if (!prev) return;
    m[hwnd] = prev;
    SetWindowLongPtrW(hwnd, GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(ThemeHotkeyProc));
}

} // namespace demo
