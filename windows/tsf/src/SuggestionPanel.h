#pragma once

#include <windows.h>

#include <string>
#include <vector>

// Non-activating popup list for Sanskrit suggestions (Tab / arrows / click).
class SuggestionPanel {
public:
    using PickFn = void (*)(int index, void *user);

    static SuggestionPanel &Instance();

    void SetOnPick(PickFn fn, void *user);
    void Show(const std::vector<std::wstring> &words, int selected, POINT nearScreen);
    void Hide();
    bool IsVisible() const;

private:
    SuggestionPanel() = default;
    ~SuggestionPanel();

    SuggestionPanel(const SuggestionPanel &) = delete;
    SuggestionPanel &operator=(const SuggestionPanel &) = delete;

    void EnsureWindow();
    static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);

    HWND hwnd_ = nullptr;
    std::vector<std::wstring> words_;
    int selected_ = 0;
    PickFn onPick_ = nullptr;
    void *onPickUser_ = nullptr;
};
