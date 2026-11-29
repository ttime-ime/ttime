#pragma once

#include <windows.h>

#include <string>
#include <vector>

#include "PanelChrome.h"
#include "ttime.h"

// The Stacker tab of the navigator window (TTime.exe): build a Tibetan stack by
// clicking letters or typing EWTS. A child window that fills the navigator, header
// included; the navigator owns the window, its place and its size.
class StackerPanel {
public:
    using InsertFn = void (*)(const wchar_t *utf16, void *user);
    // The close button or Escape: the navigator should close.
    using CloseFn = void (*)(void *user);
    using SelectTabFn = void (*)(ttime_panel::PanelTab tab, void *user);

    StackerPanel();
    ~StackerPanel();

    StackerPanel(const StackerPanel &) = delete;
    StackerPanel &operator=(const StackerPanel &) = delete;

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

    // A key from the document while this tab is on show: `typed` is what it types on
    // the Latin layout (UTF-8, "" for none), worked out in the application, where the
    // keyboard state is. True if it was used.
    bool HandleKey(WPARAM vk, const char *typed);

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
    HWND parent_ = nullptr;
    ttime_stacker *stacker_ = nullptr;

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
    int alphabetTop_ = 0;    // client y where letter rows begin
    int lettersBottom_ = 0;  // document y just under the last letter row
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
    void ScrollBy(int dy);
    int AlphabetBottom(int clientH) const;
    int ScrollMax(int clientH) const;
    void DoInsert();
    void DoClear();
    void RequestClose();
    const Hit *HitAt(int x, int y) const;
    static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);
};
