#pragma once

#include <windows.h>

// Small always-on-top strip while T-Time is active: Tibetan / Latin / Symbols /
// Stacker / Settings. Does not take focus (WS_EX_NOACTIVATE). One instance per
// text service.
class ModeToolbar {
public:
    using ModeFn = void (*)(bool latin, void *user);
    using SettingsFn = void (*)(void *user);
    using SymbolsFn = void (*)(void *user);
    using StackerFn = void (*)(void *user);

    ModeToolbar() = default;
    ~ModeToolbar();

    ModeToolbar(const ModeToolbar &) = delete;
    ModeToolbar &operator=(const ModeToolbar &) = delete;

    void SetCallbacks(ModeFn onMode, SettingsFn onSettings, SymbolsFn onSymbols,
                      StackerFn onStacker, void *user);
    // Show or refresh when ShowToolbar is on; hide otherwise.
    void Sync(bool visible, bool latin);
    void Hide();

private:
    HWND hwnd_ = nullptr;
    HWND tibetanBtn_ = nullptr;
    HWND latinBtn_ = nullptr;
    HWND symbolsBtn_ = nullptr;
    HWND stackerBtn_ = nullptr;
    HWND settingsBtn_ = nullptr;
    ModeFn onMode_ = nullptr;
    SettingsFn onSettings_ = nullptr;
    SymbolsFn onSymbols_ = nullptr;
    StackerFn onStacker_ = nullptr;
    void *user_ = nullptr;
    bool latin_ = false;

    void EnsureWindow();
    void Place();
    void RefreshButtons();
    static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);
};

// Opens TTime.exe next to the loaded TTimeTSF.dll (or Program Files).
void LaunchTTimeSettings();
