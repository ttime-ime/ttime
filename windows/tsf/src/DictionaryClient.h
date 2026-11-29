#pragma once

#include <windows.h>

#include <string>

#include "PanelChrome.h"

// Thin TIP-side client for the out-of-process dictionary (TTime.exe --dictionary).
class DictionaryClient {
public:
    using ClosedFn = void (*)(void *user);
    using OpenTabFn = void (*)(ttime_panel::PanelTab tab, void *user);

    DictionaryClient() = default;
    ~DictionaryClient();

    DictionaryClient(const DictionaryClient &) = delete;
    DictionaryClient &operator=(const DictionaryClient &) = delete;

    void SetOnClosed(ClosedFn fn, void *user);
    void SetOnOpenTab(OpenTabFn fn, void *user);

    // Show or refresh with the given Steinert URL and display term.
    // Placement uses the shared navigator origin (anchor ignored except as a fallback).
    void Show(const std::wstring &url, const std::wstring &term, bool brutal, POINT anchor);
    void Lookup(const std::wstring &url, const std::wstring &term, bool brutal, POINT anchor);
    void Hide();
    bool IsVisible() const { return visible_; }

private:
    HWND callback_ = nullptr;
    ClosedFn onClosed_ = nullptr;
    OpenTabFn onOpenTab_ = nullptr;
    void *user_ = nullptr;
    bool visible_ = false;

    void EnsureCallback();
    HWND EnsureHost();
    bool SendCopy(ULONG_PTR kind, const std::wstring &url, const std::wstring &term, bool brutal,
                  POINT anchor);
    static LRESULT CALLBACK CallbackWndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);
};
