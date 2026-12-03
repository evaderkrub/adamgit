#include "platform/platform.h"
#include <SDL3/SDL.h>
#include <windows.h>
#include <dwmapi.h>
#include <string>
#include <utility>

namespace tpl::platform {

std::filesystem::path executable_directory() {
    // Long-path aware: MAX_PATH is too small for a deeply nested Dropbox folder.
    std::wstring buffer(32768, L'\0');
    const DWORD length = GetModuleFileNameW(nullptr, buffer.data(), static_cast<DWORD>(buffer.size()));
    buffer.resize(length);
    return std::filesystem::path(buffer).parent_path();
}

namespace host {

void decorate_window(SDL_Window* window) {
    const HWND hwnd = static_cast<HWND>(SDL_GetPointerProperty(SDL_GetWindowProperties(window), SDL_PROP_WINDOW_WIN32_HWND_POINTER, nullptr));
    if (!hwnd) return;
    // SDL does not pick up the resource icon by itself; without this the
    // taskbar and title bar show the generic application icon.
    for (const auto [kind, size] : {std::pair{ICON_SMALL, 32}, std::pair{ICON_BIG, 256}}) {
        const HANDLE icon = LoadImageW(GetModuleHandleW(nullptr), MAKEINTRESOURCEW(1), IMAGE_ICON, size, size, LR_SHARED);
        if (icon) SendMessageW(hwnd, WM_SETICON, static_cast<WPARAM>(kind), reinterpret_cast<LPARAM>(icon));
    }
}

void set_dark_title_bar(SDL_Window* window, bool dark) {
    const HWND hwnd = static_cast<HWND>(SDL_GetPointerProperty(SDL_GetWindowProperties(window), SDL_PROP_WINDOW_WIN32_HWND_POINTER, nullptr));
    if (!hwnd) return;
    const BOOL value = dark ? TRUE : FALSE;
    // Attribute 20 is DWMWA_USE_IMMERSIVE_DARK_MODE; older SDKs lack the name.
    DwmSetWindowAttribute(hwnd, 20, &value, sizeof(value));
}

}
}
