#pragma once

#include <windows.h>

#include <string>
#include <vector>

#include "PanelChrome.h"
#include "ttime.h"

// Non-activating Stacker: build a Tibetan stack by clicking letters or typing EWTS.
// One tab of the shared navigator (Symbols / Stacker / Dictionary).
class StackerPanel {
public:
    using InsertFn = void (*)(const wchar_t *utf16, void *user);
    using CloseFn = void (*)(void *user);
    using SelectTabFn = void (*)(ttime_panel::PanelTab tab, void *user);

    StackerPanel();
    ~StackerPanel();

    StackerPanel(const StackerPanel &) = delete;
    StackerPanel &operator=(const StackerPanel &) = delete;

    void SetOnInsert(InsertFn fn, void *user);
    void SetOnClose(CloseFn fn, void *user);
    void SetOnSelectTab(SelectTabFn fn, void *user);
    void Show();
    void Hide();
    void Toggle();
    bool IsVisible() const;

    // Returns true if the key was handled (caller should eat it).
    bool HandleKey(WPARAM vk, LPARAM lParam);

    struct Letter {
        std::string key;
        std::wstring example;
        std::wstring label;
    };

private:
    enum class HitKind { None, Insert, Clear, Consonant, Vowel, Mark, Preset };

    struct Hit {
        RECT rc{};
        HitKind kind = HitKind::None;
        int index = -1;
        std::string key;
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
    std::string resultKind_;

    std::vector<Hit> hits_;
    int dpi_ = USER_DEFAULT_SCREEN_DPI;
    // Alphabet scroll. 0 shows the first letter row. Compose chrome stays fixed.
    int scroll_ = 0;
    int alphabetTop_ = 0;     // client y where letter rows begin
    int lettersBottom_ = 0;  // document y just under the last letter row
    HHOOK mouseHook_ = nullptr;
    ttime_panel::DragState drag_{};
    InsertFn onInsert_ = nullptr;
    void *onInsertUser_ = nullptr;
    CloseFn onClose_ = nullptr;
    void *onCloseUser_ = nullptr;
    SelectTabFn onSelectTab_ = nullptr;
    void *onSelectTabUser_ = nullptr;

    void EnsureWindow();
    void LoadAlphabet();
    void ReloadState();
    void RebuildHits(int clientW);
    void Place();
    void ScrollBy(int dy);
    int AlphabetBottom(int clientH) const;
    int ScrollMax(int clientH) const;
    void DoInsert();
    void DoClear();
    void InstallKeyHook();
    void RemoveKeyHook();
    bool VkToUtf8(WPARAM vk, LPARAM lParam, char *utf8, int cap);
    const Hit *HitAt(int x, int y) const;
    static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);
    static LRESULT CALLBACK KeyHookProc(int code, WPARAM wParam, LPARAM lParam);
    static LRESULT CALLBACK MouseHookProc(int code, WPARAM wParam, LPARAM lParam);
    static StackerPanel *hookOwner_;
};
