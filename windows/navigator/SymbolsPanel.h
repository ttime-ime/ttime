#pragma once

#include <windows.h>

#include <string>
#include <vector>

#include "PanelChrome.h"
#include "ttime.h"

// The Symbols tab of the navigator window (TTime.exe): a grid of Tibetan symbols
// (catalogue in ttime-core). A child window that fills the navigator, header
// included; the navigator owns the window, its place and its size.
class SymbolsPanel {
public:
    using InsertFn = void (*)(const wchar_t *utf16, void *user);
    // The close button or Escape: the navigator should close.
    using CloseFn = void (*)(void *user);
    using SelectTabFn = void (*)(ttime_panel::PanelTab tab, void *user);

    SymbolsPanel();
    ~SymbolsPanel();

    SymbolsPanel(const SymbolsPanel &) = delete;
    SymbolsPanel &operator=(const SymbolsPanel &) = delete;

    void SetOnInsert(InsertFn fn, void *user);
    void SetOnClose(CloseFn fn, void *user);
    void SetOnSelectTab(SelectTabFn fn, void *user);
    // The navigator window this page lives in (call once, before Show).
    void Attach(HWND parent);
    // Fresh state, filling the navigator.
    void Show();
    void Hide();
    // The navigator was resized.
    void Layout();
    bool IsVisible() const;

    // A key from the document while this tab is on show: true if it was used.
    bool HandleNavKey(WPARAM vk, bool shift);

private:
    struct Entry {
        std::wstring text;
        std::wstring display;
        std::wstring ewts;
        std::wstring name;
    };

    HWND hwnd_ = nullptr;
    HWND parent_ = nullptr;
    ttime_symbols_model *model_ = nullptr;
    std::vector<Entry> entries_;
    int selected_ = 0;
    std::wstring hint_;
    std::wstring categoryLabel_;
    int dpi_ = USER_DEFAULT_SCREEN_DPI;
    // How far the table is scrolled (0 shows the first row). The rest stays put.
    int scroll_ = 0;
    ttime_panel::DragState drag_{};
    InsertFn onInsert_ = nullptr;
    void *onInsertUser_ = nullptr;
    CloseFn onClose_ = nullptr;
    void *onCloseUser_ = nullptr;
    SelectTabFn onSelectTab_ = nullptr;
    void *onSelectTabUser_ = nullptr;

    void EnsureWindow();
    void ReloadState();
    void InsertSelected();
    void RequestClose();
    int HitTest(int x, int y) const;
    int Columns() const;
    void ScrollBy(int dy);
    void RevealSelected();
    static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);
};
