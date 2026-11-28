#pragma once

#include <windows.h>

#include <string>
#include <vector>

#include "ttime.h"

// Non-activating floating grid of Tibetan symbols (catalogue lives in ttime-core).
// Open from the toolbar or a right-Shift tap; click / Enter inserts `text`.
class SymbolsPanel {
public:
    using InsertFn = void (*)(const wchar_t *utf16, void *user);
    using CloseFn = void (*)(void *user);

    SymbolsPanel();
    ~SymbolsPanel();

    SymbolsPanel(const SymbolsPanel &) = delete;
    SymbolsPanel &operator=(const SymbolsPanel &) = delete;

    void SetOnInsert(InsertFn fn, void *user);
    void SetOnClose(CloseFn fn, void *user);
    void ShowNear(POINT nearScreen);
    void Hide();
    void ToggleNear(POINT nearScreen);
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
    InsertFn onInsert_ = nullptr;
    void *onInsertUser_ = nullptr;
    CloseFn onClose_ = nullptr;
    void *onCloseUser_ = nullptr;

    void EnsureWindow();
    void ReloadState();
    void Place(POINT nearScreen);
    void InsertSelected();
    void InstallKeyHook();
    void RemoveKeyHook();
    RECT CloseButtonRect() const;
    bool HitClose(int x, int y) const;
    int HitTest(int x, int y) const;
    static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);
    static LRESULT CALLBACK KeyHookProc(int code, WPARAM wParam, LPARAM lParam);
    static SymbolsPanel *hookOwner_;
};
