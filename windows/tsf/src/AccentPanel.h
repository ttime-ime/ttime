#pragma once

#include <windows.h>

#include <string>
#include <vector>

// Non-activating horizontal strip of IAST accent variants (hold `a` for `ā`).
// Each variant is a real child button so clicks work with WS_EX_NOACTIVATE
// (same pattern as the mode toolbar).
class AccentPanel {
public:
    using PickFn = void (*)(int index, void *user);

    // This thread's panel. TSF creates a text service per UI thread, and a window
    // belongs to the thread that made it, so each thread has its own.
    static AccentPanel &Instance();
    // Destroys this thread's panel (from its own thread); for the text service's teardown.
    static void DestroyForCurrentThread();

    void SetOnPick(PickFn fn, void *user);
    // `selected` may be -1 when nothing is highlighted yet.
    void Show(const std::vector<std::wstring> &options, int selected, POINT nearScreen);
    void Hide();
    bool IsVisible() const;

private:
    AccentPanel() = default;
    ~AccentPanel();

    AccentPanel(const AccentPanel &) = delete;
    AccentPanel &operator=(const AccentPanel &) = delete;

    void EnsureWindow();
    void RebuildButtons();
    static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);

    HWND hwnd_ = nullptr;
    std::vector<HWND> buttons_;
    std::vector<std::wstring> options_;
    int selected_ = -1;
    PickFn onPick_ = nullptr;
    void *onPickUser_ = nullptr;
};
