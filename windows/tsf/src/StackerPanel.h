#pragma once

#include <windows.h>

#include <string>
#include <vector>

#include "ttime.h"

// Non-activating Stacker: build a Tibetan stack by clicking letters or typing EWTS.
// Open from the toolbar or Alt+Shift+` (same idea as macOS Option+Shift+`).
class StackerPanel {
public:
    using InsertFn = void (*)(const wchar_t *utf16, void *user);
    using CloseFn = void (*)(void *user);

    StackerPanel();
    ~StackerPanel();

    StackerPanel(const StackerPanel &) = delete;
    StackerPanel &operator=(const StackerPanel &) = delete;

    void SetOnInsert(InsertFn fn, void *user);
    void SetOnClose(CloseFn fn, void *user);
    void ShowNear(POINT nearScreen);
    void Hide();
    void ToggleNear(POINT nearScreen);
    bool IsVisible() const;

    // Returns true if the key was handled (caller should eat it).
    bool HandleKey(WPARAM vk, LPARAM lParam);

    // One letter, vowel or mark from the core's alphabet (public so the JSON reading
    // in StackerPanel.cpp can build them).
    struct Letter {
        std::string key;       // UTF-8 EWTS key for the FFI
        std::wstring example;  // Tibetan sample glyph
        std::wstring label;    // key as wide (button caption)
    };

private:

    enum class HitKind { None, Close, Insert, Clear, Consonant, Vowel, Mark, Preset };

    struct Hit {
        RECT rc{};
        HitKind kind = HitKind::None;
        int index = -1;
        std::string key;  // for consonant/vowel/mark/preset
    };

    HWND hwnd_ = nullptr;
    HHOOK keyHook_ = nullptr;
    ttime_stacker *stacker_ = nullptr;
    HKL latinHkl_ = nullptr;

    std::vector<Letter> consonants_;
    std::vector<Letter> vowels_;
    std::vector<Letter> marks_;

    std::wstring layersLine_;
    std::wstring preview_;
    std::wstring shortest_;
    std::wstring hint_;
    std::wstring typed_;
    std::string resultKind_;  // empty / built / failed

    std::vector<Hit> hits_;
    InsertFn onInsert_ = nullptr;
    void *onInsertUser_ = nullptr;
    CloseFn onClose_ = nullptr;
    void *onCloseUser_ = nullptr;

    void EnsureWindow();
    void LoadAlphabet();
    void ReloadState();
    void RebuildHits(int clientW);
    void Place(POINT nearScreen);
    void DoInsert();
    void DoClear();
    void InstallKeyHook();
    void RemoveKeyHook();
    bool VkToUtf8(WPARAM vk, LPARAM lParam, char *utf8, int cap);
    const Hit *HitAt(int x, int y) const;
    static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);
    static LRESULT CALLBACK KeyHookProc(int code, WPARAM wParam, LPARAM lParam);
    static StackerPanel *hookOwner_;
};
