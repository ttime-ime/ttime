#pragma once

#include <windows.h>

#include <string>
#include <vector>

#include "PanelChrome.h"
#include "ttime.h"

// Non-activating floating grid of Tibetan symbols (catalogue lives in ttime-core).
// One tab of the shared navigator (Symbols / Stacker / Dictionary).
class SymbolsPanel {
public:
    using InsertFn = void (*)(const wchar_t *utf16, void *user);
    using CloseFn = void (*)(void *user);
    using SelectTabFn = void (*)(ttime_panel::PanelTab tab, void *user);

    SymbolsPanel();
    ~SymbolsPanel();

    SymbolsPanel(const SymbolsPanel &) = delete;
    SymbolsPanel &operator=(const SymbolsPanel &) = delete;

    void SetOnInsert(InsertFn fn, void *user);
    void SetOnClose(CloseFn fn, void *user);
    void SetOnSelectTab(SelectTabFn fn, void *user);
    void Show();
    void Hide();
    void Toggle();
    bool IsVisible() const;

    // Keyboard while open: returns true if the key was handled (caller should eat it).
    bool HandleNavKey(WPARAM vk);

private:
    struct Entry {
        std::wstring text;
        std::wstring display;
        std::wstring ewts;
        std::wstring name;
    };

    HWND hwnd_ = nullptr;
    HHOOK keyHook_ = nullptr;
    ttime_symbols_model *model_ = nullptr;
    std::vector<Entry> entries_;
    int selected_ = 0;
    std::wstring hint_;
    std::wstring categoryLabel_;
    int dpi_ = USER_DEFAULT_SCREEN_DPI;
    ttime_panel::DragState drag_{};
    InsertFn onInsert_ = nullptr;
    void *onInsertUser_ = nullptr;
    CloseFn onClose_ = nullptr;
    void *onCloseUser_ = nullptr;
    SelectTabFn onSelectTab_ = nullptr;
    void *onSelectTabUser_ = nullptr;

    void EnsureWindow();
    void ReloadState();
    void Place();
    void InsertSelected();
    void InstallKeyHook();
    void RemoveKeyHook();
    int HitTest(int x, int y) const;
    static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);
    static LRESULT CALLBACK KeyHookProc(int code, WPARAM wParam, LPARAM lParam);
    static SymbolsPanel *hookOwner_;
};
