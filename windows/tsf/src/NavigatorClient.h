#pragma once

#include <windows.h>

#include <cstdint>
#include <string>

#include "DictionaryIpc.h"
#include "PanelChrome.h"

// The text service's side of the navigator window (TTime.exe --dictionary), whose tabs
// are Symbols, Stacker and Dictionary. The window lives in its own process, so that
// WebView2 and the network stay out of the applications you type in; this sends it
// what to show and the keys typed while it is open, and receives the text to insert.
class NavigatorClient {
public:
    using ClosedFn = void (*)(void *user);
    using OpenTabFn = void (*)(ttime_panel::PanelTab tab, void *user);
    using InsertFn = void (*)(uint32_t kind, const wchar_t *utf16, void *user);

    NavigatorClient() = default;
    ~NavigatorClient();

    NavigatorClient(const NavigatorClient &) = delete;
    NavigatorClient &operator=(const NavigatorClient &) = delete;

    void SetCallbacks(ClosedFn closed, OpenTabFn openTab, InsertFn insert, void *user);

    // Shows `tab` (opening the window, or switching to it). `request` is the document's
    // context, which the Dictionary tab looks up.
    void Show(ttime_panel::PanelTab tab, const ttime_dictionary::Request &request, bool brutal);
    void Hide();
    bool IsVisible() const { return visible_; }
    bool IsShowing(ttime_panel::PanelTab tab) const { return visible_ && current_ == tab; }
    ttime_panel::PanelTab Current() const { return current_; }

    // A key typed in the document while the window is open: true if the tab on show
    // used it (the application should not see it).
    bool HandleKey(WPARAM vk, LPARAM lParam);

private:
    HWND callback_ = nullptr;
    ClosedFn onClosed_ = nullptr;
    OpenTabFn onOpenTab_ = nullptr;
    InsertFn onInsert_ = nullptr;
    void *user_ = nullptr;
    bool visible_ = false;
    ttime_panel::PanelTab current_ = ttime_panel::PanelTab::Symbols;
    HKL latinHkl_ = nullptr;

    void EnsureCallback();
    HWND EnsureHost();
    bool SendCopy(ULONG_PTR kind, ttime_panel::PanelTab tab,
                  const ttime_dictionary::Request &request, bool brutal);
    bool Typed(WPARAM vk, LPARAM lParam, char *utf8, int cap);
    static LRESULT CALLBACK CallbackWndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);
};
