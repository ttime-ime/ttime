#pragma once

#include <windows.h>

// Thin TIP-side client for the out-of-process toolbar (TTime.exe --toolbar).
// Ensures the host is warm once, then show/hide/state are PostMessage only.
class ToolbarClient {
public:
    using ModeFn = void (*)(bool latin, void *user);
    using LockFn = void (*)(void *user);
    using SymbolsFn = void (*)(void *user);
    using StackerFn = void (*)(void *user);
    using DictionaryFn = void (*)(void *user);
    using ConvertFn = void (*)(void *user);

    ToolbarClient() = default;
    ~ToolbarClient();

    ToolbarClient(const ToolbarClient &) = delete;
    ToolbarClient &operator=(const ToolbarClient &) = delete;

    void SetCallbacks(ModeFn onMode, LockFn onLock, SymbolsFn onSymbols, StackerFn onStacker,
                      DictionaryFn onDictionary, ConvertFn onConvert, void *user);

    // Show or refresh when visible; hide otherwise.
    void Sync(bool visible, bool latin, bool locked, bool brutal);
    // Immediate hide (deactivate / destructor).
    void Hide();
    // Brief delay then hide — cancels if Sync(show) arrives first. Use on key-sink
    // focus loss, which flickers during IME activate and would otherwise blank the bar.
    void ScheduleHide();

private:
    HWND callback_ = nullptr;
    ModeFn onMode_ = nullptr;
    LockFn onLock_ = nullptr;
    SymbolsFn onSymbols_ = nullptr;
    StackerFn onStacker_ = nullptr;
    DictionaryFn onDictionary_ = nullptr;
    ConvertFn onConvert_ = nullptr;
    void *user_ = nullptr;
    bool latin_ = false;
    bool locked_ = false;
    bool brutal_ = false;
    UINT_PTR hideTimer_ = 0;

    void CancelHideTimer();
    void EnsureCallback();
    HWND EnsureHost();
    void PostToHost(UINT msg, WPARAM wParam, LPARAM lParam);
    static LRESULT CALLBACK CallbackWndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);
};

// Opens TTime.exe next to the loaded TTimeTSF.dll (or Program Files).
void LaunchTTimeSettings();
