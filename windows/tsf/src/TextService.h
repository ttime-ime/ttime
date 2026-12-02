#pragma once

#include <ctffunc.h>
#include <msctf.h>
#include <windows.h>

#include <string>

#include "AccentPanel.h"
#include "ComposerHost.h"
#include "NavigatorClient.h"
#include "ToolbarClient.h"

class TextService : public ITfTextInputProcessorEx,
                    public ITfKeyEventSink,
                    public ITfThreadMgrEventSink,
                    public ITfCompositionSink,
                    public ITfDisplayAttributeProvider,
                    public ITfFunctionProvider {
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

    // ITfFunctionProvider (reconversion for Word-class context menus)
    STDMETHODIMP GetType(GUID *pguid) override;
    STDMETHODIMP GetDescription(BSTR *pbstrDesc) override;
    STDMETHODIMP GetFunction(REFGUID rguid, REFIID riid, IUnknown **ppunk) override;

    TfClientId GetClientId() const { return clientId_; }
    bool IsComposing() const { return composition_ != nullptr; }
    HHOOK OptionSysKeyHookHandle() const { return optionSysKeyHook_; }
    // Called from the per-thread WH_KEYBOARD hook (Alt+letter SYSKEY path).
    bool HandleOptionSysKey(WPARAM wParam, LPARAM lParam, bool isDown);

    // Called from edit sessions, with a valid cookie.
    HRESULT CommitAt(TfEditCookie ec, ITfContext *pic, const std::wstring &text,
                     const std::wstring &replacing, ITfComposition *composition);
    HRESULT SetCompositionAt(TfEditCookie ec, ITfContext *pic, const std::wstring &text);
    void CancelCompositionAt(TfEditCookie ec);
    HRESULT ReplaceSelectionAt(TfEditCookie ec, ITfContext *pic, const std::wstring &text);

    // Converter (toolbar Convert + reconversion). No global shortcut: Ctrl+Shift+Y
    // collides with common apps; use the toolbar or Word's reconversion menu.
    void ConvertSelectionInPlace(ITfContext *pic);
    std::wstring ReadRangeTextSync(ITfRange *range);
    HRESULT ApplyConvertToRange(ITfRange *range, int direction /* ConvertLogic::Direction */);
    void OpenConverterWindow(const std::wstring &seed);

private:
    LONG ref_ = 1;
    ITfThreadMgr *threadMgr_ = nullptr;
    TfClientId clientId_ = TF_CLIENTID_NULL;
    DWORD threadMgrCookie_ = TF_INVALID_COOKIE;
    bool functionProviderAdvised_ = false;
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
    // Claim Alt for Option under direct schemes (Unpreserve on EWTS / deactivate).
    void SyncPreservedAltKeys();
    void ClearPreservedAltKeys();
    void InstallOptionSysKeyHook();
    void UninstallOptionSysKeyHook();
    bool altKeysPreserved_ = false;
    HHOOK optionSysKeyHook_ = nullptr;
    bool InitThreadMgrEventSink();
    void UninitThreadMgrEventSink();
    bool InitFunctionProvider();
    void UninitFunctionProvider();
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
    HRESULT RequestReplaceSelection(ITfContext *pic, std::wstring text);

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
    void ToggleLastTab(ITfContext *pic);
    // Open one navigator tab (closes the other two). Used by toolbar, shortcuts, and tab clicks.
    void ShowNavigatorTab(ttime_panel::PanelTab tab, ITfContext *pic);
    ITfContext *FocusedDocumentContext();
    void InsertSymbol(const wchar_t *utf16);
    void InsertStackerText(const wchar_t *utf16);
    // Selection text and up to `beforeMax` chars before the caret (for dictionary).
    bool ReadDictionaryContext(ITfContext *pic, std::wstring *selection, std::wstring *before,
                               std::wstring *after);
    // Full selection text (grows past the dictionary's 255-char peek).
    bool ReadSelectionText(ITfContext *pic, std::wstring *selection);
    ttime_dictionary::Request DictionaryRequest(ITfContext *pic);
    // Symbols or Stacker on show (their keys and clicks come from the document).
    bool PaletteOpen() const;
    void RememberHostFocus();
    // Gives the keyboard back to the document the navigator was opened from; `keep`
    // remembers it still (the navigator stays open on another tab).
    void RestoreHostFocus(bool keep = false);

    // Paste already-converted Unicode via the clipboard when TSF SetText failed.
    // Never synthesizes Ctrl+C (that can interrupt consoles or copy a whole line).
    bool ClipboardPasteConverted(const std::wstring &converted);

    static void OnToolbarMode(bool latin, void *user);
    static void OnToolbarLock(void *user);
    static void OnToolbarSymbols(void *user);
    static void OnToolbarStacker(void *user);
    static void OnToolbarDictionary(void *user);
    static void OnToolbarConvert(void *user);
    static void OnNavigatorInsert(uint32_t kind, const wchar_t *utf16, void *user);
    static void OnNavigatorClosed(void *user);
    static void OnNavigatorSelectTab(ttime_panel::PanelTab tab, void *user);

    ITfContext *suggestCtx_ = nullptr;  // held while the suggestion panel is shown
    ITfContext *accentCtx_ = nullptr;   // document that was focused when accents opened
    ITfContext *panelCtx_ = nullptr;    // document that was focused when the navigator opened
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
    // The navigator window (Symbols, Stacker, Dictionary), in TTime.exe.
    NavigatorClient navigator_;
};

HRESULT CreateTextService(IUnknown **ppunk);
