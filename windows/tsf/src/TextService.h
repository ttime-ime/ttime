#pragma once

#include <msctf.h>
#include <windows.h>

#include <string>

#include "AccentPanel.h"
#include "ComposerHost.h"
#include "DictionaryClient.h"
#include "StackerPanel.h"
#include "SymbolsPanel.h"
#include "ToolbarClient.h"

class TextService : public ITfTextInputProcessorEx,
                    public ITfKeyEventSink,
                    public ITfThreadMgrEventSink,
                    public ITfCompositionSink,
                    public ITfDisplayAttributeProvider {
public:
    TextService();
    ~TextService();

    // IUnknown
    STDMETHODIMP QueryInterface(REFIID riid, void **ppvObj) override;
    STDMETHODIMP_(ULONG) AddRef() override;
    STDMETHODIMP_(ULONG) Release() override;

    // ITfTextInputProcessor
    STDMETHODIMP Activate(ITfThreadMgr *pThreadMgr, TfClientId tfClientId) override;
    STDMETHODIMP Deactivate() override;

    // ITfTextInputProcessorEx
    STDMETHODIMP ActivateEx(ITfThreadMgr *pThreadMgr, TfClientId tfClientId,
                            DWORD dwFlags) override;

    // ITfKeyEventSink
    STDMETHODIMP OnSetFocus(BOOL fForeground) override;
    STDMETHODIMP OnTestKeyDown(ITfContext *pic, WPARAM wParam, LPARAM lParam,
                               BOOL *pfEaten) override;
    STDMETHODIMP OnTestKeyUp(ITfContext *pic, WPARAM wParam, LPARAM lParam, BOOL *pfEaten) override;
    STDMETHODIMP OnKeyDown(ITfContext *pic, WPARAM wParam, LPARAM lParam, BOOL *pfEaten) override;
    STDMETHODIMP OnKeyUp(ITfContext *pic, WPARAM wParam, LPARAM lParam, BOOL *pfEaten) override;
    STDMETHODIMP OnPreservedKey(ITfContext *pic, REFGUID rguid, BOOL *pfEaten) override;

    // ITfThreadMgrEventSink
    STDMETHODIMP OnInitDocumentMgr(ITfDocumentMgr *pdim) override;
    STDMETHODIMP OnUninitDocumentMgr(ITfDocumentMgr *pdim) override;
    STDMETHODIMP OnSetFocus(ITfDocumentMgr *pdimFocus, ITfDocumentMgr *pdimPrevFocus) override;
    STDMETHODIMP OnPushContext(ITfContext *pic) override;
    STDMETHODIMP OnPopContext(ITfContext *pic) override;

    // ITfCompositionSink
    STDMETHODIMP OnCompositionTerminated(TfEditCookie ecWrite,
                                         ITfComposition *pComposition) override;

    // ITfDisplayAttributeProvider (TSF asks a fresh, unactivated instance for these)
    STDMETHODIMP EnumDisplayAttributeInfo(IEnumTfDisplayAttributeInfo **ppEnum) override;
    STDMETHODIMP GetDisplayAttributeInfo(REFGUID guid, ITfDisplayAttributeInfo **ppInfo) override;

    TfClientId GetClientId() const { return clientId_; }
    bool IsComposing() const { return composition_ != nullptr; }

    // Called from edit sessions, with a valid cookie.
    HRESULT CommitAt(TfEditCookie ec, ITfContext *pic, const std::wstring &text,
                     const std::wstring &replacing, ITfComposition *composition);
    HRESULT SetCompositionAt(TfEditCookie ec, ITfContext *pic, const std::wstring &text);
    void CancelCompositionAt(TfEditCookie ec);

private:
    LONG ref_ = 1;
    ITfThreadMgr *threadMgr_ = nullptr;
    TfClientId clientId_ = TF_CLIENTID_NULL;
    DWORD threadMgrCookie_ = TF_INVALID_COOKIE;
    ITfComposition *composition_ = nullptr;
    TfGuidAtom displayAtom_ = TF_INVALID_GUIDATOM;
    ComposerHost host_;
    // False while deactivated so panel OnClose / SyncToolbar cannot re-show the strip.
    bool activated_ = false;

    // TSF calls OnTestKey* first and OnKey* only for a key reported as eaten (including
    // Shift, which we eat so press/release both arrive for tap detection). Keys are
    // processed in OnTestKey* (so a key can commit text and still reach the
    // application, like Return); the matching OnKey* must not process them again.
    struct LastTest {
        bool valid = false;
        WPARAM wParam = 0;
        LPARAM lParam = 0;
        BOOL down = FALSE;
        BOOL eaten = FALSE;
    } lastTest_;

    bool InitKeyEventSink();
    void UninitKeyEventSink();
    bool InitThreadMgrEventSink();
    void UninitThreadMgrEventSink();
    void InitDisplayAttributeAtom();

    HRESULT HandleKey(ITfContext *pic, WPARAM wParam, LPARAM lParam, BOOL isDown, BOOL *pfEaten,
                      bool fromTest);
    HRESULT ApplyOutcome(ITfContext *pic, const ttime_outcome &outcome);
    // Commits what the composer holds into `pic`, finishing the open composition there.
    void CommitPendingInto(ITfContext *pic);

    HRESULT RequestCommit(ITfContext *pic, std::wstring text, std::wstring replacing,
                          ITfComposition *composition);
    HRESULT RequestSetComposition(ITfContext *pic, std::wstring text);
    HRESULT RequestCancelComposition(ITfContext *pic);

    HRESULT StartCompositionAt(TfEditCookie ec, ITfContext *pic);
    void SetDisplayAttribute(TfEditCookie ec, ITfContext *pic, ITfRange *range, bool on);
    void SelectEnd(TfEditCookie ec, ITfContext *pic, ITfRange *range);

    void RefreshSuggestions(ITfContext *pic);
    void RefreshAccents(ITfContext *pic);
    void PickSuggestion(int index);
    void PickAccent(int index);
    void StartAccentHoldTimer(ITfContext *pic);
    void StopAccentHoldTimer();
    void OnAccentHoldTimer();
    static void OnSuggestionPick(int index, void *user);
    static void OnAccentPick(int index, void *user);
    static LRESULT CALLBACK AccentTimerWndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);
    POINT CaretScreenPoint(ITfContext *pic);

    void SyncToolbar();
    void ToggleSymbols(ITfContext *pic);
    void ToggleStacker(ITfContext *pic);
    void ToggleDictionary(ITfContext *pic);
    // Open one navigator tab (closes the other two). Used by toolbar, shortcuts, and tab clicks.
    void ShowNavigatorTab(ttime_panel::PanelTab tab, ITfContext *pic);
    ITfContext *FocusedDocumentContext();
    void InsertSymbol(const wchar_t *utf16);
    void InsertStackerText(const wchar_t *utf16);
    // Selection text and up to `beforeMax` chars before the caret (for dictionary).
    bool ReadDictionaryContext(ITfContext *pic, std::wstring *selection, std::wstring *before,
                               std::wstring *after);
    ttime_dictionary::Request DictionaryRequest(ITfContext *pic);
    void RememberHostFocus();
    void RestoreHostFocus();
    static void OnToolbarMode(bool latin, void *user);
    static void OnToolbarLock(void *user);
    static void OnToolbarSymbols(void *user);
    static void OnToolbarStacker(void *user);
    static void OnToolbarDictionary(void *user);
    static void OnSymbolInsert(const wchar_t *utf16, void *user);
    static void OnSymbolsClosed(void *user);
    static void OnStackerInsert(const wchar_t *utf16, void *user);
    static void OnStackerClosed(void *user);
    static void OnDictionaryClosed(void *user);
    static void OnNavigatorSelectTab(ttime_panel::PanelTab tab, void *user);

    ITfContext *suggestCtx_ = nullptr;  // held while the suggestion panel is shown
    ITfContext *accentCtx_ = nullptr;   // document that was focused when accents opened
    ITfContext *symbolsCtx_ = nullptr;  // document that was focused when Symbols opened
    ITfContext *stackerCtx_ = nullptr;  // document that was focused when Stacker opened
    HWND panelHostHwnd_ = nullptr;      // restore foreground here after a panel closes
    HWND panelHostFocus_ = nullptr;     // child focus (important for Electron / Cursor)
    // VK of the letter being held while the accent strip is open (for key-up pick).
    WPARAM accentHeldVk_ = 0;
    // Message-only window + timer: TSF often never delivers auto-repeat keydowns.
    HWND accentTimerHwnd_ = nullptr;
    UINT_PTR accentTimerId_ = 0;
    WPARAM accentTimerVk_ = 0;
    char accentTimerUtf8_[16] = {};
    ITfContext *accentTimerCtx_ = nullptr;
    ToolbarClient toolbar_;
    DictionaryClient dictionary_;
    SymbolsPanel symbols_;
    StackerPanel stacker_;
    // True while ShowNavigatorTab is closing siblings so On*Closed skips RestoreHostFocus.
    bool switchingNavigator_ = false;
};

HRESULT CreateTextService(IUnknown **ppunk);
