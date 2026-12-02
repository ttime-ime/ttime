#include "TextService.h"

#include "AccentPanel.h"
#include "ConvertFn.h"
#include "ConvertLogic.h"
#include "DebugLog.h"
#include "DisplayAttribute.h"
#include "EditSessions.h"
#include "Globals.h"
#include "Guids.h"
#include "Json.h"
#include "KeyMap.h"
#include "Settings.h"
#include "SuggestionPanel.h"

#include <shellapi.h>

#include <cstdlib>
#include <cstring>
#include <new>
#include <string>
#include <vector>

namespace {

// Sessions run synchronously when TSF allows it and are queued otherwise (inside
// focus notifications, for example), in request order per context.
constexpr DWORD kSessionFlags = TF_ES_ASYNCDONTCARE | TF_ES_READWRITE;

HRESULT Request(TfClientId client, ITfContext *pic, ITfEditSession *session) {
    if (!pic || !session) return E_INVALIDARG;
    HRESULT hrSession = S_OK;
    HRESULT hr = pic->RequestEditSession(client, session, kSessionFlags, &hrSession);
    session->Release();
    return FAILED(hr) ? hr : hrSession;
}

bool IsShift(WPARAM vk) { return vk == VK_SHIFT || vk == VK_LSHIFT || vk == VK_RSHIFT; }

// {"words":["a","b"],"selected":0,"buffer":"…"} from ttime_composer_suggestion_json.
bool ParseSuggestionJson(const char *json, std::vector<std::wstring> *words, int *selected) {
    ttime_json::Value v;
    if (!ttime_json::Parse(json, &v)) return false;
    words->clear();
    for (const std::string &w : v.Strings("words")) words->push_back(Utf8ToWide(w.c_str()));
    *selected = v.Int("selected", 0);
    return !words->empty();
}

// {"options":["ṛ","ṝ"],"selected":n|null}; selected is -1 when null.
bool ParseAccentJson(const char *json, std::vector<std::wstring> *options, int *selected) {
    ttime_json::Value v;
    if (!ttime_json::Parse(json, &v)) return false;
    options->clear();
    for (const std::string &o : v.Strings("options")) options->push_back(Utf8ToWide(o.c_str()));
    *selected = v.IsNull("selected") ? -1 : v.Int("selected", -1);
    return !options->empty();
}

}  // namespace

TextService::TextService() {
    DllAddRef();
    // The per-thread suggestion and accent popups are wired when shown, not here: TSF
    // also creates unactivated instances (to ask for display attributes), which must
    // not take them over.
    navigator_.SetCallbacks(&TextService::OnNavigatorClosed, &TextService::OnNavigatorSelectTab,
                            &TextService::OnNavigatorInsert, this);
    toolbar_.SetCallbacks(&TextService::OnToolbarMode, &TextService::OnToolbarLock,
                          &TextService::OnToolbarSymbols, &TextService::OnToolbarStacker,
                          &TextService::OnToolbarDictionary, &TextService::OnToolbarConvert, this);
}

TextService::~TextService() {
    StopAccentHoldTimer();
    if (accentTimerHwnd_) {
        DestroyWindow(accentTimerHwnd_);
        accentTimerHwnd_ = nullptr;
    }
    toolbar_.Hide();
    navigator_.Hide();
    if (suggestCtx_) {
        suggestCtx_->Release();
        suggestCtx_ = nullptr;
    }
    if (accentCtx_) {
        accentCtx_->Release();
        accentCtx_ = nullptr;
    }
    if (panelCtx_) {
        panelCtx_->Release();
        panelCtx_ = nullptr;
    }
    if (composition_) composition_->Release();
    DllRelease();
}

STDMETHODIMP TextService::QueryInterface(REFIID riid, void **ppvObj) {
    if (!ppvObj) return E_INVALIDARG;
    *ppvObj = nullptr;

    if (IsEqualIID(riid, IID_IUnknown) || IsEqualIID(riid, IID_ITfTextInputProcessor) ||
        IsEqualIID(riid, IID_ITfTextInputProcessorEx)) {
        *ppvObj = static_cast<ITfTextInputProcessorEx *>(this);
    } else if (IsEqualIID(riid, IID_ITfKeyEventSink)) {
        *ppvObj = static_cast<ITfKeyEventSink *>(this);
    } else if (IsEqualIID(riid, IID_ITfThreadMgrEventSink)) {
        *ppvObj = static_cast<ITfThreadMgrEventSink *>(this);
    } else if (IsEqualIID(riid, IID_ITfCompositionSink)) {
        *ppvObj = static_cast<ITfCompositionSink *>(this);
    } else if (IsEqualIID(riid, IID_ITfDisplayAttributeProvider)) {
        *ppvObj = static_cast<ITfDisplayAttributeProvider *>(this);
    } else if (IsEqualIID(riid, IID_ITfFunctionProvider)) {
        *ppvObj = static_cast<ITfFunctionProvider *>(this);
    } else {
        return E_NOINTERFACE;
    }
    AddRef();
    return S_OK;
}

STDMETHODIMP_(ULONG) TextService::AddRef() { return InterlockedIncrement(&ref_); }

STDMETHODIMP_(ULONG) TextService::Release() {
    LONG c = InterlockedDecrement(&ref_);
    if (c == 0) delete this;
    return c;
}

// --- Activation ---------------------------------------------------------------

STDMETHODIMP TextService::Activate(ITfThreadMgr *pThreadMgr, TfClientId tfClientId) {
    return ActivateEx(pThreadMgr, tfClientId, 0);
}

STDMETHODIMP TextService::ActivateEx(ITfThreadMgr *pThreadMgr, TfClientId tfClientId,
                                     DWORD /*dwFlags*/) {
    if (!pThreadMgr) return E_INVALIDARG;
    threadMgr_ = pThreadMgr;
    threadMgr_->AddRef();
    clientId_ = tfClientId;

    if (!InitThreadMgrEventSink() || !InitKeyEventSink()) {
        Deactivate();
        return E_FAIL;
    }
    InitFunctionProvider();
    InitDisplayAttributeAtom();
    host_.OnActivate();
    activated_ = true;
    SyncPreservedAltKeys();
    SyncToolbar();
    return S_OK;
}

STDMETHODIMP TextService::Deactivate() {
    // Clear first so the navigator's close → RestoreHostFocus does not SyncToolbar.
    activated_ = false;
    accentHeldVk_ = 0;
    StopAccentHoldTimer();
    navigator_.Hide();
    // The popups belong to this thread; its text service is going away.
    SuggestionPanel::DestroyForCurrentThread();
    AccentPanel::DestroyForCurrentThread();
    toolbar_.Hide();
    if (suggestCtx_) {
        suggestCtx_->Release();
        suggestCtx_ = nullptr;
    }
    if (accentCtx_) {
        accentCtx_->Release();
        accentCtx_ = nullptr;
    }
    if (panelCtx_) {
        panelCtx_->Release();
        panelCtx_ = nullptr;
    }
    if (threadMgr_) {
        ITfDocumentMgr *doc = nullptr;
        if (SUCCEEDED(threadMgr_->GetFocus(&doc)) && doc) {
            ITfContext *ctx = nullptr;
            if (SUCCEEDED(doc->GetTop(&ctx)) && ctx) {
                CommitPendingInto(ctx);
                ctx->Release();
            }
            doc->Release();
        }
    }
    if (composition_) {  // no document to finish it in
        composition_->Release();
        composition_ = nullptr;
    }
    host_.Reset();

    ClearPreservedAltKeys();
    UninitFunctionProvider();
    UninitKeyEventSink();
    UninitThreadMgrEventSink();
    if (threadMgr_) {
        threadMgr_->Release();
        threadMgr_ = nullptr;
    }
    clientId_ = TF_CLIENTID_NULL;
    lastTest_ = {};
    return S_OK;
}

namespace {

// Per-thread: WH_KEYBOARD runs on the host app's UI thread where this TIP lives.
thread_local TextService *g_optionHookSvc = nullptr;

LRESULT CALLBACK OptionSysKeyHook(int code, WPARAM wParam, LPARAM lParam) {
    TextService *svc = g_optionHookSvc;
    HHOOK hook = svc ? svc->OptionSysKeyHookHandle() : nullptr;
    if (code < 0 || !svc) return CallNextHookEx(hook, code, wParam, lParam);
    if (ttime_settings::SchemeId() == 0) return CallNextHookEx(hook, code, wParam, lParam);

    const bool keyUp = (lParam & (1u << 31)) != 0;
    const WPARAM vk = wParam;
    // Alt itself is handled by PreserveKey; do not re-enter here.
    if (ttime_keymap::IsAltKey(vk)) return CallNextHookEx(hook, code, wParam, lParam);

    const bool altDown = (GetKeyState(VK_MENU) & 0x8000) != 0;
    if (!altDown && !keyUp) return CallNextHookEx(hook, code, wParam, lParam);
    // While Alt is down, letter keys are SYSKEY and skip ITfKeyEventSink. Handle
    // them here. Also eat matching ups so the app does not see a stray key-up.
    if (!altDown && keyUp) return CallNextHookEx(hook, code, wParam, lParam);

    if (svc->HandleOptionSysKey(vk, lParam, !keyUp)) return 1;
    return CallNextHookEx(hook, code, wParam, lParam);
}

}  // namespace

bool TextService::InitKeyEventSink() {
    ITfKeystrokeMgr *ksm = nullptr;
    if (FAILED(threadMgr_->QueryInterface(IID_ITfKeystrokeMgr, (void **)&ksm))) return false;
    HRESULT hr = ksm->AdviseKeyEventSink(clientId_, static_cast<ITfKeyEventSink *>(this), TRUE);
    ksm->Release();
    return SUCCEEDED(hr);
}

void TextService::UninitKeyEventSink() {
    if (!threadMgr_) return;
    ITfKeystrokeMgr *ksm = nullptr;
    if (SUCCEEDED(threadMgr_->QueryInterface(IID_ITfKeystrokeMgr, (void **)&ksm))) {
        ksm->UnadviseKeyEventSink(clientId_);
        ksm->Release();
    }
}

void TextService::UninstallOptionSysKeyHook() {
    if (optionSysKeyHook_) {
        UnhookWindowsHookEx(optionSysKeyHook_);
        optionSysKeyHook_ = nullptr;
        ttime_settings::DebugLogA("syskey-hook: uninstalled");
    }
    if (g_optionHookSvc == this) g_optionHookSvc = nullptr;
}

void TextService::InstallOptionSysKeyHook() {
    if (optionSysKeyHook_) return;
    g_optionHookSvc = this;
    optionSysKeyHook_ =
        SetWindowsHookExW(WH_KEYBOARD, OptionSysKeyHook, nullptr, GetCurrentThreadId());
    char line[80] = {};
    wsprintfA(line, "syskey-hook: installed ok=%d", optionSysKeyHook_ ? 1 : 0);
    ttime_settings::DebugLogA(line);
}

void TextService::ClearPreservedAltKeys() {
    UninstallOptionSysKeyHook();
    if (!altKeysPreserved_ || !threadMgr_ || clientId_ == TF_CLIENTID_NULL) {
        altKeysPreserved_ = false;
        return;
    }
    ITfKeystrokeMgr *ksm = nullptr;
    if (SUCCEEDED(threadMgr_->QueryInterface(IID_ITfKeystrokeMgr, (void **)&ksm)) && ksm) {
        TF_PRESERVEDKEY keys[] = {
            {VK_MENU, TF_MOD_IGNORE_ALL_MODIFIER},
            {VK_LMENU, TF_MOD_IGNORE_ALL_MODIFIER},
            {VK_RMENU, TF_MOD_IGNORE_ALL_MODIFIER},
        };
        const GUID *guids[] = {&GUID_TTimePreservedAlt, &GUID_TTimePreservedLAlt,
                               &GUID_TTimePreservedRAlt};
        for (int i = 0; i < 3; i++) ksm->UnpreserveKey(*guids[i], &keys[i]);
        ksm->Release();
    }
    altKeysPreserved_ = false;
    ttime_settings::DebugLogA("preserved-alt: cleared");
}

void TextService::SyncPreservedAltKeys() {
    const bool want = ttime_settings::SchemeId() != 0;
    if (!want) {
        ClearPreservedAltKeys();
        return;
    }
    if (!threadMgr_ || clientId_ == TF_CLIENTID_NULL) return;
    if (!altKeysPreserved_) {
        ITfKeystrokeMgr *ksm = nullptr;
        if (FAILED(threadMgr_->QueryInterface(IID_ITfKeystrokeMgr, (void **)&ksm)) || !ksm) return;
        TF_PRESERVEDKEY keys[] = {
            {VK_MENU, TF_MOD_IGNORE_ALL_MODIFIER},
            {VK_LMENU, TF_MOD_IGNORE_ALL_MODIFIER},
            {VK_RMENU, TF_MOD_IGNORE_ALL_MODIFIER},
        };
        const GUID *guids[] = {&GUID_TTimePreservedAlt, &GUID_TTimePreservedLAlt,
                               &GUID_TTimePreservedRAlt};
        HRESULT hr = S_OK;
        for (int i = 0; i < 3; i++) {
            HRESULT one = ksm->PreserveKey(clientId_, *guids[i], &keys[i], L"T-Time Option", 13);
            if (FAILED(one)) hr = one;
        }
        ksm->Release();
        altKeysPreserved_ = SUCCEEDED(hr);
        char line[80] = {};
        wsprintfA(line, "preserved-alt: sync want=1 ok=%d hr=0x%08X", altKeysPreserved_ ? 1 : 0,
                  (unsigned)hr);
        ttime_settings::DebugLogA(line);
    }
    InstallOptionSysKeyHook();
}

bool TextService::HandleOptionSysKey(WPARAM wParam, LPARAM lParam, bool isDown) {
    if (!activated_ || !threadMgr_) return false;
    // Skip pure modifiers other than Alt (already filtered): still ignore Win/Ctrl alone.
    if (wParam == VK_CONTROL || wParam == VK_LCONTROL || wParam == VK_RCONTROL ||
        wParam == VK_LWIN || wParam == VK_RWIN || wParam == VK_SHIFT || wParam == VK_LSHIFT ||
        wParam == VK_RSHIFT) {
        return false;
    }

    ITfDocumentMgr *doc = nullptr;
    ITfContext *pic = nullptr;
    if (FAILED(threadMgr_->GetFocus(&doc)) || !doc) return false;
    const HRESULT topHr = doc->GetTop(&pic);
    doc->Release();
    if (FAILED(topHr) || !pic) return false;

    ttime_outcome outcome = {};
    const bool eaten = host_.HandleKey(wParam, lParam, isDown, &outcome);
    char line[96] = {};
    wsprintfA(line, "syskey-hook: vk=%u down=%d eaten=%d", (unsigned)wParam, isDown ? 1 : 0,
              eaten ? 1 : 0);
    ttime_settings::DebugLogA(line);
    if (isDown && eaten) ApplyOutcome(pic, outcome);
    ttime_outcome_free(&outcome);
    pic->Release();
    // Always swallow Alt+letter so the app menu / SYSKEY path does not also fire.
    return true;
}

bool TextService::InitFunctionProvider() {
    ITfSourceSingle *source = nullptr;
    if (FAILED(threadMgr_->QueryInterface(IID_ITfSourceSingle, (void **)&source)) || !source) {
        return false;
    }
    HRESULT hr = source->AdviseSingleSink(clientId_, IID_ITfFunctionProvider,
                                          static_cast<ITfFunctionProvider *>(this));
    source->Release();
    functionProviderAdvised_ = SUCCEEDED(hr);
    if (!functionProviderAdvised_) {
        ttime_settings::DebugLogA("convert: AdviseSingleSink(ITfFunctionProvider) failed");
    }
    return functionProviderAdvised_;
}

void TextService::UninitFunctionProvider() {
    if (!threadMgr_ || !functionProviderAdvised_) return;
    ITfSourceSingle *source = nullptr;
    if (SUCCEEDED(threadMgr_->QueryInterface(IID_ITfSourceSingle, (void **)&source)) && source) {
        source->UnadviseSingleSink(clientId_, IID_ITfFunctionProvider);
        source->Release();
    }
    functionProviderAdvised_ = false;
}

bool TextService::InitThreadMgrEventSink() {
    ITfSource *source = nullptr;
    if (FAILED(threadMgr_->QueryInterface(IID_ITfSource, (void **)&source))) return false;
    HRESULT hr = source->AdviseSink(IID_ITfThreadMgrEventSink,
                                    static_cast<ITfThreadMgrEventSink *>(this), &threadMgrCookie_);
    source->Release();
    return SUCCEEDED(hr);
}

void TextService::UninitThreadMgrEventSink() {
    if (!threadMgr_ || threadMgrCookie_ == TF_INVALID_COOKIE) return;
    ITfSource *source = nullptr;
    if (SUCCEEDED(threadMgr_->QueryInterface(IID_ITfSource, (void **)&source))) {
        source->UnadviseSink(threadMgrCookie_);
        source->Release();
    }
    threadMgrCookie_ = TF_INVALID_COOKIE;
}

void TextService::InitDisplayAttributeAtom() {
    ITfCategoryMgr *catMgr = nullptr;
    if (SUCCEEDED(CoCreateInstance(CLSID_TF_CategoryMgr, nullptr, CLSCTX_INPROC_SERVER,
                                   IID_ITfCategoryMgr, (void **)&catMgr))) {
        if (FAILED(catMgr->RegisterGUID(GUID_TTimeDisplayAttribute, &displayAtom_))) {
            displayAtom_ = TF_INVALID_GUIDATOM;
        }
        catMgr->Release();
    }
}

// --- Keys ---------------------------------------------------------------------

STDMETHODIMP TextService::OnSetFocus(BOOL fForeground) {
    // The key-sink "foreground" bit flickers during activate and while typing in
    // some hosts. Do not hide the OOP toolbar here — Hide races with PostMessage
    // Show and leaves the shared host stuck invisible. Hide only on Deactivate
    // (leaving T-Time) and on document-focus loss below.
    if (fForeground) {
        host_.ReloadPrefs();
        SyncPreservedAltKeys();
        SyncToolbar();
    }
    return S_OK;
}

STDMETHODIMP TextService::OnTestKeyDown(ITfContext *pic, WPARAM wParam, LPARAM lParam,
                                        BOOL *pfEaten) {
    return HandleKey(pic, wParam, lParam, TRUE, pfEaten, true);
}

STDMETHODIMP TextService::OnTestKeyUp(ITfContext *pic, WPARAM wParam, LPARAM lParam,
                                      BOOL *pfEaten) {
    return HandleKey(pic, wParam, lParam, FALSE, pfEaten, true);
}

STDMETHODIMP TextService::OnKeyDown(ITfContext *pic, WPARAM wParam, LPARAM lParam, BOOL *pfEaten) {
    return HandleKey(pic, wParam, lParam, TRUE, pfEaten, false);
}

STDMETHODIMP TextService::OnKeyUp(ITfContext *pic, WPARAM wParam, LPARAM lParam, BOOL *pfEaten) {
    return HandleKey(pic, wParam, lParam, FALSE, pfEaten, false);
}

STDMETHODIMP TextService::OnPreservedKey(ITfContext * /*pic*/, REFGUID rguid, BOOL *pfEaten) {
    if (!pfEaten) return E_INVALIDARG;
    *pfEaten = FALSE;
    // Direct-scheme Option: swallow Alt so the host does not enter menu mode.
    if (ttime_settings::SchemeId() != 0 && (IsEqualGUID(rguid, GUID_TTimePreservedAlt) ||
                                            IsEqualGUID(rguid, GUID_TTimePreservedLAlt) ||
                                            IsEqualGUID(rguid, GUID_TTimePreservedRAlt))) {
        *pfEaten = TRUE;
        ttime_settings::DebugLogA("preserved-alt: eaten");
    }
    return S_OK;
}

STDMETHODIMP TextService::GetDescription(BSTR *pbstrDesc) {
    if (!pbstrDesc) return E_INVALIDARG;
    *pbstrDesc = SysAllocString(L"T-Time");
    return *pbstrDesc ? S_OK : E_OUTOFMEMORY;
}

STDMETHODIMP TextService::GetType(GUID *pguid) {
    if (!pguid) return E_INVALIDARG;
    // Sample IME / Mozc return the tip CLSID here.
    *pguid = CLSID_TTimeTextService;
    return S_OK;
}

STDMETHODIMP TextService::GetFunction(REFGUID rguid, REFIID riid, IUnknown **ppunk) {
    if (!ppunk) return E_INVALIDARG;
    *ppunk = nullptr;
    // Apps typically pass GUID_NULL for the group; reject other groups.
    if (!IsEqualGUID(rguid, GUID_NULL)) return E_NOINTERFACE;
    if (IsEqualIID(riid, IID_ITfFnReconversion)) {
        ITfFnReconversion *fn = nullptr;
        HRESULT hr = CreateConvertFnReconversion(this, &fn);
        if (FAILED(hr)) return hr;
        *ppunk = fn;
        return S_OK;
    }
    return E_NOINTERFACE;
}

HRESULT TextService::HandleKey(ITfContext *pic, WPARAM wParam, LPARAM lParam, BOOL isDown,
                               BOOL *pfEaten, bool fromTest) {
    if (!pfEaten) return E_INVALIDARG;
    *pfEaten = FALSE;
    if (!pic) return S_OK;

    // The OnKey* that follows an OnTestKey* for the same event: already processed.
    if (!fromTest && lastTest_.valid && lastTest_.wParam == wParam && lastTest_.lParam == lParam &&
        lastTest_.down == isDown) {
        lastTest_.valid = false;
        *pfEaten = lastTest_.eaten;
        return S_OK;
    }

    // The navigator takes keys while open (before the composer): the tab on show says
    // which (Tab moves to the next tab, Esc closes; the Dictionary takes only those).
    if (isDown && navigator_.IsVisible() && navigator_.HandleKey(wParam, lParam)) {
        *pfEaten = TRUE;
        if (fromTest) lastTest_ = {true, wParam, lParam, isDown, TRUE};
        return S_OK;
    }

    const bool accentWasOpen = host_.AccentOpen();
    ttime_outcome outcome = {};
    bool eaten = host_.HandleKey(wParam, lParam, isDown != FALSE, &outcome);

    // Held letter released while the accent strip is open: pick the highlighted
    // variant if the user moved onto one (arrows / Tab), same as macOS.
    if (!isDown && accentHeldVk_ && wParam == accentHeldVk_) {
        accentHeldVk_ = 0;
        ttime_outcome accentOut = {};
        if (host_.ChooseHighlightedAccent(&accentOut) && accentOut.handled) {
            ttime_outcome_free(&outcome);
            outcome = accentOut;
            eaten = true;
        } else {
            ttime_outcome_free(&accentOut);
        }
    }

    // TSF only delivers OnKey* for keys that OnTestKey* marks eaten. Shift taps must
    // see both press and release, so we eat Shift here. Applications still observe
    // Shift via GetKeyState (Shift+click, Shift+arrow); we insert nothing for it.
    //
    // Direct schemes (Dzongkha, PRC, …) use Alt / AltGr as the Option layer
    // (decision 0004). If we leave Alt to the app, Notepad enters menu mode and
    // option letters never arrive. Eat every Alt under a direct scheme; EWTS
    // still leaves Alt+F to the application. GetKeyState still sees the keys.
    const int schemeId = ttime_settings::SchemeId();
    const bool eatAlt = schemeId != 0 && ttime_keymap::IsAltKey(wParam);
    *pfEaten = (eaten || IsShift(wParam) || eatAlt) ? TRUE : FALSE;
    if (fromTest) lastTest_ = {true, wParam, lParam, isDown, *pfEaten};

    // DebugKeys: raw key path (no characters). Log every down (Test and Key): the
    // first eat-Alt build logged only fromTest, and Notepad never produced those
    // lines even while physical letters arrived on OnKeyDown.
    if (isDown) {
        const unsigned sc = (unsigned)((lParam >> 16) & 0xFF);
        const int ext = (lParam & (1 << 24)) ? 1 : 0;
        const int ralt = (GetKeyState(VK_RMENU) & 0x8000) ? 1 : 0;
        const int lalt = (GetKeyState(VK_LMENU) & 0x8000) ? 1 : 0;
        const int menu = (GetKeyState(VK_MENU) & 0x8000) ? 1 : 0;
        char line[192] = {};
        wsprintfA(line,
                  "key vk=%u sc=%u ext=%d test=%d scheme=%d eaten=%d eatAlt=%d menu=%d lalt=%d "
                  "ralt=%d latin=%d",
                  (unsigned)wParam, sc, ext, fromTest ? 1 : 0, schemeId, *pfEaten ? 1 : 0,
                  eatAlt ? 1 : 0, menu, lalt, ralt, host_.IsLatin() ? 1 : 0);
        ttime_settings::DebugLogA(line);
    }

    HRESULT hr = ApplyOutcome(pic, outcome);
    ttime_outcome_free(&outcome);
    if (host_.TakeSymbolsToggle()) ToggleLastTab(pic);

    // Remember only the letter that opened the strip (not later arrows / Tab).
    if (isDown) {
        const bool accentOpen = host_.AccentOpen();
        if (accentOpen && !accentWasOpen) {
            accentHeldVk_ = wParam;
            StopAccentHoldTimer();
        } else if (!accentOpen) {
            accentHeldVk_ = 0;
            // TSF often never sends auto-repeat; arm a hold timer after the first
            // letter so a long press still opens the strip.
            if (host_.AccentHoldVk() == wParam &&
                ttime_accent_has_variants(host_.AccentHoldUtf8())) {
                StartAccentHoldTimer(pic);
            } else {
                StopAccentHoldTimer();
            }
        }
    } else {
        if (wParam == accentTimerVk_) StopAccentHoldTimer();
    }

    if (!PaletteOpen()) {
        RefreshSuggestions(pic);
        RefreshAccents(pic);
    }
    SyncToolbar();
    return hr;
}

// Applies insert/marked even when the key is not eaten: Return commits the pending
// syllable and then the application gets the key, as on macOS.
HRESULT TextService::ApplyOutcome(ITfContext *pic, const ttime_outcome &outcome) {
    const std::wstring insert = Utf8ToWide(outcome.insert);
    const std::wstring marked = Utf8ToWide(outcome.marked);
    const std::wstring replacing = Utf8ToWide(outcome.replacing);

    HRESULT hr = S_OK;
    if (!insert.empty() || !replacing.empty()) {
        hr = RequestCommit(pic, insert, replacing, nullptr);
    }
    if (!marked.empty()) {
        HRESULT hr2 = RequestSetComposition(pic, marked);
        if (SUCCEEDED(hr)) hr = hr2;
    } else if (insert.empty() && outcome.handled && IsComposing()) {
        // The run was emptied (Backspace) or cancelled (Escape).
        hr = RequestCancelComposition(pic);
    }
    return hr;
}

namespace {

// Reads the screen rectangle of the composition (or, with none, of the selection) through
// TSF, which works in applications that draw their own caret (browsers, Electron, Word).
class CaretRectEditSession : public EditSessionBase {
public:
    CaretRectEditSession(TextService *service, ITfContext *context, ITfComposition *composition,
                         RECT *out)
        : EditSessionBase(service, context), composition_(composition), out_(out) {}

    STDMETHODIMP DoEditSession(TfEditCookie ec) override {
        ITfRange *range = nullptr;
        if (composition_) {
            composition_->GetRange(&range);
        } else {
            TF_SELECTION sel = {};
            ULONG fetched = 0;
            if (SUCCEEDED(context_->GetSelection(ec, TF_DEFAULT_SELECTION, 1, &sel, &fetched)) &&
                fetched == 1) {
                range = sel.range;
            }
        }
        if (!range) return E_FAIL;
        ITfContextView *view = nullptr;
        HRESULT hr = context_->GetActiveView(&view);
        if (SUCCEEDED(hr) && view) {
            BOOL clipped = FALSE;
            hr = view->GetTextExt(ec, range, out_, &clipped);
            view->Release();
        }
        range->Release();
        if (SUCCEEDED(hr) && out_->left == 0 && out_->top == 0 && out_->right == 0 &&
            out_->bottom == 0) {
            hr = E_FAIL;  // the application does not know (yet)
        }
        return hr;
    }

private:
    ITfComposition *composition_;
    RECT *out_;
};

}  // namespace

// Where to show popups: the bottom-left of the composition or caret, from TSF when the
// application answers, else the system caret, else the mouse pointer.
POINT TextService::CaretScreenPoint(ITfContext *pic) {
    POINT pt = {};
    if (pic) {
        RECT rc = {};
        auto *s = new (std::nothrow) CaretRectEditSession(this, pic, composition_, &rc);
        if (s) {
            HRESULT hrSession = E_FAIL;
            HRESULT hr = pic->RequestEditSession(clientId_, s, TF_ES_SYNC | TF_ES_READ, &hrSession);
            s->Release();
            if (SUCCEEDED(hr) && SUCCEEDED(hrSession)) {
                pt.x = rc.left;
                pt.y = rc.bottom;
                return pt;
            }
        }
    }
    GUITHREADINFO gi = {sizeof(gi)};
    if (GetGUIThreadInfo(GetCurrentThreadId(), &gi) && gi.hwndCaret) {
        pt.x = gi.rcCaret.left;
        pt.y = gi.rcCaret.bottom;
        ClientToScreen(gi.hwndCaret, &pt);
        return pt;
    }
    GetCursorPos(&pt);
    return pt;
}

void TextService::RefreshSuggestions(ITfContext *pic) {
    char *json = host_.SuggestionJson();
    if (!json) {
        SuggestionPanel::Instance().Hide();
        if (suggestCtx_) {
            suggestCtx_->Release();
            suggestCtx_ = nullptr;
        }
        return;
    }
    std::vector<std::wstring> words;
    int selected = 0;
    if (!ParseSuggestionJson(json, &words, &selected)) {
        ttime_string_free(json);
        SuggestionPanel::Instance().Hide();
        return;
    }
    ttime_string_free(json);

    if (suggestCtx_ != pic) {
        if (suggestCtx_) suggestCtx_->Release();
        suggestCtx_ = pic;
        if (suggestCtx_) suggestCtx_->AddRef();
    }
    SuggestionPanel::Instance().SetOnPick(&TextService::OnSuggestionPick, this);
    SuggestionPanel::Instance().Show(words, selected, CaretScreenPoint(pic));
}

void TextService::OnSuggestionPick(int index, void *user) {
    if (user) static_cast<TextService *>(user)->PickSuggestion(index);
}

void TextService::OnAccentPick(int index, void *user) {
    if (user) static_cast<TextService *>(user)->PickAccent(index);
}

void TextService::PickSuggestion(int index) {
    if (!suggestCtx_) return;
    ttime_outcome outcome = {};
    if (!host_.ChooseSuggestion(index, &outcome)) {
        ttime_outcome_free(&outcome);
        return;
    }
    ApplyOutcome(suggestCtx_, outcome);
    ttime_outcome_free(&outcome);
    RefreshSuggestions(suggestCtx_);
    RefreshAccents(suggestCtx_);
}

void TextService::PickAccent(int index) {
    StopAccentHoldTimer();
    accentHeldVk_ = 0;

    ITfContext *pic = accentCtx_;
    if (pic) pic->AddRef();
    if (!pic && suggestCtx_) {
        pic = suggestCtx_;
        pic->AddRef();
    }
    if (!pic && threadMgr_) {
        ITfDocumentMgr *doc = nullptr;
        if (SUCCEEDED(threadMgr_->GetFocus(&doc)) && doc) {
            doc->GetTop(&pic);
            doc->Release();
        }
    }
    if (!pic) return;

    ttime_outcome outcome = {};
    if (!host_.ChooseAccent(index, &outcome) || !outcome.handled) {
        ttime_settings::DebugLogA("accent pick failed");
        ttime_outcome_free(&outcome);
        pic->Release();
        return;
    }
    ApplyOutcome(pic, outcome);
    ttime_outcome_free(&outcome);
    RefreshSuggestions(pic);
    RefreshAccents(pic);
    pic->Release();
}

void TextService::RefreshAccents(ITfContext *pic) {
    char *json = host_.AccentJson();
    if (!json) {
        AccentPanel::Instance().Hide();
        // Accents may have borrowed the suggestion panel as a fallback UI.
        SuggestionPanel::Instance().SetOnPick(&TextService::OnSuggestionPick, this);
        if (accentCtx_) {
            accentCtx_->Release();
            accentCtx_ = nullptr;
        }
        return;
    }
    std::vector<std::wstring> options;
    int selected = -1;
    if (!ParseAccentJson(json, &options, &selected)) {
        ttime_settings::DebugLogA("accent-json parse failed");  // not the JSON: it shows the letter
        ttime_string_free(json);
        AccentPanel::Instance().Hide();
        return;
    }
    {
        char line[80] = {};
        wsprintfA(line, "accent-show n=%d sel=%d", static_cast<int>(options.size()), selected);
        ttime_settings::DebugLogA(line);
    }
    ttime_string_free(json);

    if (accentCtx_ != pic) {
        if (accentCtx_) accentCtx_->Release();
        accentCtx_ = pic;
        if (accentCtx_) accentCtx_->AddRef();
    }
    AccentPanel::Instance().SetOnPick(&TextService::OnAccentPick, this);
    // Place above the caret: CaretScreenPoint is the bottom of the caret.
    POINT pt = CaretScreenPoint(pic);
    AccentPanel::Instance().Show(options, selected, pt);
    // If the dedicated strip failed to create, fall back to the suggestion list UI
    // (same non-activating popup that already works for Sanskrit words).
    if (!AccentPanel::Instance().IsVisible()) {
        ttime_settings::DebugLogA("accent-panel invisible; suggestion fallback");
        SuggestionPanel::Instance().SetOnPick(&TextService::OnAccentPick, this);
        SuggestionPanel::Instance().Show(options, selected < 0 ? 0 : selected, pt);
    }
}

namespace {
constexpr UINT_PTR kAccentHoldTimerId = 1;
constexpr wchar_t kAccentTimerClass[] = L"TTimeAccentHoldTimer";

int KeyboardHoldDelayMs() {
    // SPI_GETKEYBOARDDELAY: 0=250ms … 3≈1000ms. Use the system delay so the
    // strip appears when a normal key-repeat would start.
    INT delay = 0;
    if (SystemParametersInfoW(SPI_GETKEYBOARDDELAY, 0, &delay, 0)) {
        if (delay < 0) delay = 0;
        if (delay > 3) delay = 3;
        return (delay + 1) * 250;
    }
    return 500;
}
}  // namespace

LRESULT CALLBACK TextService::AccentTimerWndProc(HWND hwnd, UINT msg, WPARAM wParam,
                                                 LPARAM lParam) {
    if (msg == WM_TIMER) {
        auto *self = reinterpret_cast<TextService *>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
        if (self) self->OnAccentHoldTimer();
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

void TextService::StartAccentHoldTimer(ITfContext *pic) {
    if (host_.AccentOpen()) return;
    if (!host_.IsLatin() && !host_.CapsLatinHold()) return;
    const char *utf8 = host_.AccentHoldUtf8();
    const WPARAM vk = host_.AccentHoldVk();
    if (!utf8 || !vk || !ttime_accent_has_variants(utf8)) return;

    if (!accentTimerHwnd_) {
        WNDCLASSW wc = {};
        wc.lpfnWndProc = AccentTimerWndProc;
        wc.hInstance = g_hInst;
        wc.lpszClassName = kAccentTimerClass;
        RegisterClassW(&wc);
        accentTimerHwnd_ = CreateWindowExW(0, kAccentTimerClass, L"", 0, 0, 0, 0, 0, HWND_MESSAGE,
                                           nullptr, g_hInst, nullptr);
        if (accentTimerHwnd_) {
            SetWindowLongPtrW(accentTimerHwnd_, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(this));
        }
    }
    if (!accentTimerHwnd_) return;

    StopAccentHoldTimer();
    accentTimerVk_ = vk;
    strncpy_s(accentTimerUtf8_, utf8, _TRUNCATE);
    if (accentTimerCtx_) {
        accentTimerCtx_->Release();
        accentTimerCtx_ = nullptr;
    }
    accentTimerCtx_ = pic;
    if (accentTimerCtx_) accentTimerCtx_->AddRef();

    accentTimerId_ = SetTimer(accentTimerHwnd_, kAccentHoldTimerId,
                              static_cast<UINT>(KeyboardHoldDelayMs()), nullptr);
}

void TextService::StopAccentHoldTimer() {
    if (accentTimerHwnd_ && accentTimerId_) {
        KillTimer(accentTimerHwnd_, accentTimerId_);
        accentTimerId_ = 0;
    }
    accentTimerVk_ = 0;
    accentTimerUtf8_[0] = 0;
    if (accentTimerCtx_) {
        accentTimerCtx_->Release();
        accentTimerCtx_ = nullptr;
    }
}

void TextService::OnAccentHoldTimer() {
    const WPARAM vk = accentTimerVk_;
    char utf8[16] = {};
    strncpy_s(utf8, accentTimerUtf8_, _TRUNCATE);
    ITfContext *pic = accentTimerCtx_;
    if (pic) pic->AddRef();
    StopAccentHoldTimer();

    if (!activated_ || !vk || !utf8[0]) {
        if (pic) pic->Release();
        return;
    }
    // Key no longer held, or strip already open (a real repeat arrived).
    if (!(GetAsyncKeyState(static_cast<int>(vk)) & 0x8000) || host_.AccentOpen()) {
        if (pic) pic->Release();
        return;
    }
    if (PaletteOpen()) {
        if (pic) pic->Release();
        return;
    }

    ttime_outcome outcome = {};
    if (!host_.HoldAccentRepeat(utf8, &outcome)) {
        ttime_outcome_free(&outcome);
        if (pic) pic->Release();
        return;
    }
    if (!pic && threadMgr_) {
        ITfDocumentMgr *doc = nullptr;
        if (SUCCEEDED(threadMgr_->GetFocus(&doc)) && doc) {
            doc->GetTop(&pic);
            doc->Release();
        }
    }
    if (pic) {
        ApplyOutcome(pic, outcome);
        if (host_.AccentOpen()) {
            accentHeldVk_ = vk;
            RefreshSuggestions(pic);
            RefreshAccents(pic);
        }
        pic->Release();
    }
    ttime_outcome_free(&outcome);
}

void TextService::SyncToolbar() {
    if (!activated_) {
        toolbar_.Hide();
        return;
    }
    const bool brutal = ttime_settings::Style() == ttime_settings::kStyleBrutal;
    toolbar_.Sync(ttime_settings::ShowToolbar(), host_.IsLatin(), host_.IsLocked(), brutal);
}

void TextService::OnToolbarMode(bool latin, void *user) {
    auto *self = static_cast<TextService *>(user);
    if (!self) return;
    ttime_outcome outcome = {};
    self->host_.SetLatin(latin, &outcome);
    ttime_outcome_free(&outcome);
    self->SyncToolbar();
}

void TextService::OnToolbarLock(void *user) {
    auto *self = static_cast<TextService *>(user);
    if (!self) return;
    self->host_.ToggleLock();
    self->SyncToolbar();
}

void TextService::OnToolbarDictionary(void *user) {
    auto *self = static_cast<TextService *>(user);
    if (!self) return;
    ITfContext *pic = nullptr;
    if (self->threadMgr_) {
        ITfDocumentMgr *doc = nullptr;
        if (SUCCEEDED(self->threadMgr_->GetFocus(&doc)) && doc) {
            doc->GetTop(&pic);
            doc->Release();
        }
    }
    self->ToggleDictionary(pic);
    if (pic) pic->Release();
}

void TextService::OnToolbarSymbols(void *user) {
    auto *self = static_cast<TextService *>(user);
    if (!self) return;
    ITfContext *pic = nullptr;
    if (self->threadMgr_) {
        ITfDocumentMgr *doc = nullptr;
        if (SUCCEEDED(self->threadMgr_->GetFocus(&doc)) && doc) {
            doc->GetTop(&pic);
            doc->Release();
        }
    }
    self->ToggleSymbols(pic);
    if (pic) pic->Release();
}

void TextService::OnToolbarStacker(void *user) {
    auto *self = static_cast<TextService *>(user);
    if (!self) return;
    ITfContext *pic = nullptr;
    if (self->threadMgr_) {
        ITfDocumentMgr *doc = nullptr;
        if (SUCCEEDED(self->threadMgr_->GetFocus(&doc)) && doc) {
            doc->GetTop(&pic);
            doc->Release();
        }
    }
    self->ToggleStacker(pic);
    if (pic) pic->Release();
}

void TextService::OnToolbarConvert(void *user) {
    auto *self = static_cast<TextService *>(user);
    if (!self) return;
    ITfContext *pic = nullptr;
    if (self->threadMgr_) {
        ITfDocumentMgr *doc = nullptr;
        if (SUCCEEDED(self->threadMgr_->GetFocus(&doc)) && doc) {
            doc->GetTop(&pic);
            doc->Release();
        }
    }
    self->ConvertSelectionInPlace(pic);
    if (pic) pic->Release();
}

void TextService::OnNavigatorInsert(uint32_t kind, const wchar_t *utf16, void *user) {
    auto *self = static_cast<TextService *>(user);
    if (!self) return;
    if (kind == ttime_dictionary::kInsertStack) {
        self->InsertStackerText(utf16);
    } else {
        self->InsertSymbol(utf16);
    }
}

void TextService::RememberHostFocus() {
    panelHostHwnd_ = GetForegroundWindow();
    panelHostFocus_ = GetFocus();
}

void TextService::RestoreHostFocus(bool keep) {
    if (activated_) {
        host_.ReloadPrefs();
        SyncToolbar();
    }
    HWND focus = panelHostFocus_;
    HWND top = panelHostHwnd_;
    if (!keep) {
        panelHostFocus_ = nullptr;
        panelHostHwnd_ = nullptr;
    }
    if (top && IsWindow(top)) {
        SetForegroundWindow(top);
        if (focus && IsWindow(focus)) {
            DWORD curTid = GetCurrentThreadId();
            DWORD fgTid = GetWindowThreadProcessId(top, nullptr);
            if (fgTid && fgTid != curTid) AttachThreadInput(curTid, fgTid, TRUE);
            SetFocus(focus);
            if (fgTid && fgTid != curTid) AttachThreadInput(curTid, fgTid, FALSE);
        }
    }
}

void TextService::OnNavigatorClosed(void *user) {
    auto *self = static_cast<TextService *>(user);
    if (!self) return;
    if (self->panelCtx_) {
        self->panelCtx_->Release();
        self->panelCtx_ = nullptr;
    }
    self->RestoreHostFocus();
}

void TextService::OnNavigatorSelectTab(ttime_panel::PanelTab tab, void *user) {
    auto *self = static_cast<TextService *>(user);
    if (!self) return;
    ITfContext *pic = self->FocusedDocumentContext();
    // The document the navigator was opened from, when focus is in the navigator.
    if (!pic && self->panelCtx_) {
        pic = self->panelCtx_;
        pic->AddRef();
    }
    self->ShowNavigatorTab(tab, pic);
    if (pic) pic->Release();
}

ITfContext *TextService::FocusedDocumentContext() {
    if (!threadMgr_) return nullptr;
    ITfDocumentMgr *doc = nullptr;
    ITfContext *pic = nullptr;
    if (SUCCEEDED(threadMgr_->GetFocus(&doc)) && doc) {
        doc->GetTop(&pic);
        doc->Release();
    }
    return pic;
}

namespace {

// Whether the navigator window (another process) has the foreground: the Dictionary's
// page was clicked into.
bool NavigatorIsForeground() {
    wchar_t cls[64] = {};
    HWND fg = GetForegroundWindow();
    return fg && GetClassNameW(fg, cls, 64) && wcscmp(cls, ttime_dictionary::kHostClassName) == 0;
}

}  // namespace

bool TextService::PaletteOpen() const {
    return navigator_.IsShowing(ttime_panel::PanelTab::Symbols) ||
           navigator_.IsShowing(ttime_panel::PanelTab::Stacker);
}

void TextService::ShowNavigatorTab(ttime_panel::PanelTab tab, ITfContext *pic) {
    CommitPendingInto(pic);
    SuggestionPanel::Instance().Hide();
    AccentPanel::Instance().Hide();
    accentHeldVk_ = 0;
    // Remember the document to return to, unless the navigator itself has the foreground
    // (a tab clicked while reading the Dictionary): the document is remembered already.
    const bool fromNavigator = NavigatorIsForeground();
    if (!fromNavigator) RememberHostFocus();
    if (pic && pic != panelCtx_) {
        if (panelCtx_) panelCtx_->Release();
        panelCtx_ = pic;
        panelCtx_->AddRef();
    }

    // Only the Dictionary needs the text around the caret.
    const ttime_dictionary::Request request = tab == ttime_panel::PanelTab::Dictionary
                                                  ? DictionaryRequest(pic)
                                                  : ttime_dictionary::Request{};
    const bool brutal = ttime_settings::Style() == ttime_settings::kStyleBrutal;
    navigator_.Show(tab, request, brutal);
    // Symbols and Stacker take their keys from the document: give it the keyboard back.
    if (fromNavigator && tab != ttime_panel::PanelTab::Dictionary) RestoreHostFocus(true);
}

void TextService::ToggleSymbols(ITfContext *pic) {
    if (navigator_.IsShowing(ttime_panel::PanelTab::Symbols)) {
        navigator_.Hide();
        return;
    }
    ShowNavigatorTab(ttime_panel::PanelTab::Symbols, pic);
}

void TextService::ToggleStacker(ITfContext *pic) {
    if (navigator_.IsShowing(ttime_panel::PanelTab::Stacker)) {
        navigator_.Hide();
        return;
    }
    ShowNavigatorTab(ttime_panel::PanelTab::Stacker, pic);
}

// Right Shift twice: the tab used last (Symbols until another has been shown).
void TextService::ToggleLastTab(ITfContext *pic) {
    switch (navigator_.Current()) {
    case ttime_panel::PanelTab::Stacker:
        ToggleStacker(pic);
        break;
    case ttime_panel::PanelTab::Dictionary:
        ToggleDictionary(pic);
        break;
    default:
        ToggleSymbols(pic);
        break;
    }
}

void TextService::ToggleDictionary(ITfContext *pic) {
    if (navigator_.IsShowing(ttime_panel::PanelTab::Dictionary)) {
        navigator_.Hide();
        return;
    }
    ShowNavigatorTab(ttime_panel::PanelTab::Dictionary, pic);
}

bool TextService::ReadDictionaryContext(ITfContext *pic, std::wstring *selection,
                                        std::wstring *before, std::wstring *after) {
    if (!pic || !selection || !before || !after) return false;
    selection->clear();
    before->clear();
    after->clear();

    // Sync read so we have the text before launching the panel: the selection, and
    // up to 64 characters either side of it (the dictionary finds the word there).
    class Reader : public EditSessionBase {
    public:
        Reader(TextService *service, ITfContext *context, std::wstring *sel, std::wstring *bef,
               std::wstring *aft)
            : EditSessionBase(service, context), sel_(sel), bef_(bef), aft_(aft) {}
        STDMETHODIMP DoEditSession(TfEditCookie ec) override {
            TF_SELECTION sel = {};
            ULONG fetched = 0;
            if (SUCCEEDED(context_->GetSelection(ec, TF_DEFAULT_SELECTION, 1, &sel, &fetched)) &&
                fetched == 1 && sel.range) {
                wchar_t selBuf[256] = {};
                ULONG got = 0;
                if (SUCCEEDED(sel.range->GetText(ec, 0, selBuf, 255, &got)) && got > 0) {
                    sel_->assign(selBuf, got);
                }
                Read(ec, sel.range, TF_ANCHOR_START, -64, bef_);
                Read(ec, sel.range, TF_ANCHOR_END, 64, aft_);
                sel.range->Release();
            }
            return S_OK;
        }

    private:
        // The text from one end of the selection, `count` characters back (negative)
        // or forward.
        static void Read(TfEditCookie ec, ITfRange *range, TfAnchor end, LONG count,
                         std::wstring *out) {
            ITfRange *r = nullptr;
            if (FAILED(range->Clone(&r)) || !r) return;
            r->Collapse(ec, end);
            LONG moved = 0;
            if (count < 0) {
                r->ShiftStart(ec, count, &moved, nullptr);
            } else {
                r->ShiftEnd(ec, count, &moved, nullptr);
            }
            wchar_t buf[80] = {};
            ULONG got = 0;
            if (SUCCEEDED(r->GetText(ec, 0, buf, 79, &got)) && got > 0) out->assign(buf, got);
            r->Release();
        }

        std::wstring *sel_;
        std::wstring *bef_;
        std::wstring *aft_;
    };

    auto *session = new (std::nothrow) Reader(this, pic, selection, before, after);
    if (!session) return false;
    HRESULT hrSession = S_OK;
    HRESULT hr = pic->RequestEditSession(clientId_, session, TF_ES_SYNC | TF_ES_READ, &hrSession);
    session->Release();
    return SUCCEEDED(hr) && SUCCEEDED(hrSession);
}

bool TextService::ReadSelectionText(ITfContext *pic, std::wstring *selection) {
    if (!pic || !selection) return false;
    selection->clear();

    class Reader : public EditSessionBase {
    public:
        Reader(TextService *service, ITfContext *context, std::wstring *sel)
            : EditSessionBase(service, context), sel_(sel) {}
        STDMETHODIMP DoEditSession(TfEditCookie ec) override {
            TF_SELECTION sel = {};
            ULONG fetched = 0;
            if (FAILED(context_->GetSelection(ec, TF_DEFAULT_SELECTION, 1, &sel, &fetched)) ||
                fetched != 1 || !sel.range) {
                return S_OK;
            }
            // Grow until GetText returns fewer chars than requested (full span).
            ULONG capacity = 256;
            for (;;) {
                std::wstring buf(capacity, L'\0');
                ULONG got = 0;
                HRESULT hr = sel.range->GetText(ec, 0, buf.data(), capacity, &got);
                if (FAILED(hr)) break;
                if (got < capacity) {
                    sel_->assign(buf.data(), got);
                    break;
                }
                if (capacity >= 1024 * 1024) {
                    sel_->assign(buf.data(), got);
                    break;
                }
                capacity *= 2;
            }
            sel.range->Release();
            return S_OK;
        }

    private:
        std::wstring *sel_;
    };

    auto *session = new (std::nothrow) Reader(this, pic, selection);
    if (!session) return false;
    HRESULT hrSession = S_OK;
    HRESULT hr = pic->RequestEditSession(clientId_, session, TF_ES_SYNC | TF_ES_READ, &hrSession);
    session->Release();
    return SUCCEEDED(hr) && SUCCEEDED(hrSession);
}

ttime_dictionary::Request TextService::DictionaryRequest(ITfContext *pic) {
    ttime_dictionary::Request r;
    if (pic) ReadDictionaryContext(pic, &r.selection, &r.before, &r.after);

    // The website view looks up one term: the selection, or the syllable before the caret.
    const std::string selUtf8 = WideToUtf8(r.selection);
    const std::string beforeUtf8 = WideToUtf8(r.before);
    char *termUtf8 = ttime_dictionary_term(selUtf8.empty() ? nullptr : selUtf8.c_str(),
                                           beforeUtf8.empty() ? nullptr : beforeUtf8.c_str());
    r.term = Utf8ToWide(termUtf8);
    if (termUtf8) ttime_string_free(termUtf8);

    char *urlUtf8 = nullptr;
    if (!r.term.empty()) {
        const std::string t = WideToUtf8(r.term);
        urlUtf8 = ttime_dictionary_url(t.c_str());
    } else {
        urlUtf8 = ttime_dictionary_site();
    }
    r.url = Utf8ToWide(urlUtf8);
    if (urlUtf8) ttime_string_free(urlUtf8);
    return r;
}

void TextService::InsertSymbol(const wchar_t *utf16) {
    if (!utf16 || !utf16[0]) return;
    ITfContext *pic = panelCtx_;
    if (!pic && threadMgr_) {
        ITfDocumentMgr *doc = nullptr;
        if (SUCCEEDED(threadMgr_->GetFocus(&doc)) && doc) {
            doc->GetTop(&pic);
            doc->Release();
        }
    } else if (pic) {
        pic->AddRef();
    }
    if (!pic) return;
    CommitPendingInto(pic);
    RequestCommit(pic, utf16, L"", nullptr);
    pic->Release();
}

void TextService::InsertStackerText(const wchar_t *utf16) {
    if (!utf16 || !utf16[0]) return;
    ITfContext *pic = panelCtx_;
    if (!pic && threadMgr_) {
        ITfDocumentMgr *doc = nullptr;
        if (SUCCEEDED(threadMgr_->GetFocus(&doc)) && doc) {
            doc->GetTop(&pic);
            doc->Release();
        }
    } else if (pic) {
        pic->AddRef();
    }
    if (!pic) return;
    CommitPendingInto(pic);
    RequestCommit(pic, utf16, L"", nullptr);
    pic->Release();
}

void TextService::CommitPendingInto(ITfContext *pic) {
    char *pending = host_.CommitAll();
    std::wstring text = Utf8ToWide(pending);
    ttime_string_free(pending);
    // Hand the open composition to the session, so it is finished in this document
    // even if the session runs after focus has moved on.
    ITfComposition *comp = composition_;
    composition_ = nullptr;
    if (text.empty() && !comp) return;
    if (pic) {
        RequestCommit(pic, std::move(text), L"", comp);
    } else if (comp) {
        comp->Release();
    }
}

// --- Edit sessions ------------------------------------------------------------

HRESULT TextService::RequestCommit(ITfContext *pic, std::wstring text, std::wstring replacing,
                                   ITfComposition *composition) {
    auto *s = new (std::nothrow)
        CommitEditSession(this, pic, std::move(text), std::move(replacing), composition);
    if (!s) {
        if (composition) composition->Release();
        return E_OUTOFMEMORY;
    }
    return Request(clientId_, pic, s);
}

HRESULT TextService::RequestSetComposition(ITfContext *pic, std::wstring text) {
    auto *s = new (std::nothrow) SetCompositionEditSession(this, pic, std::move(text));
    return s ? Request(clientId_, pic, s) : E_OUTOFMEMORY;
}

HRESULT TextService::RequestCancelComposition(ITfContext *pic) {
    auto *s = new (std::nothrow) CancelCompositionEditSession(this, pic);
    return s ? Request(clientId_, pic, s) : E_OUTOFMEMORY;
}

HRESULT TextService::RequestReplaceSelection(ITfContext *pic, std::wstring text) {
    auto *s = new (std::nothrow) ReplaceSelectionEditSession(this, pic, std::move(text));
    return s ? Request(clientId_, pic, s) : E_OUTOFMEMORY;
}

HRESULT TextService::ReplaceSelectionAt(TfEditCookie ec, ITfContext *pic,
                                        const std::wstring &text) {
    if (!pic) return E_INVALIDARG;
    TF_SELECTION sel = {};
    ULONG fetched = 0;
    if (FAILED(pic->GetSelection(ec, TF_DEFAULT_SELECTION, 1, &sel, &fetched)) || fetched != 1 ||
        !sel.range) {
        return E_FAIL;
    }
    HRESULT hr = sel.range->SetText(ec, 0, text.c_str(), static_cast<LONG>(text.size()));
    if (SUCCEEDED(hr)) SelectEnd(ec, pic, sel.range);
    sel.range->Release();
    return hr;
}

void TextService::SelectEnd(TfEditCookie ec, ITfContext *pic, ITfRange *range) {
    range->Collapse(ec, TF_ANCHOR_END);
    TF_SELECTION sel = {};
    sel.range = range;
    sel.style.ase = TF_AE_NONE;
    sel.style.fInterimChar = FALSE;
    pic->SetSelection(ec, 1, &sel);
}

void TextService::SetDisplayAttribute(TfEditCookie ec, ITfContext *pic, ITfRange *range, bool on) {
    if (displayAtom_ == TF_INVALID_GUIDATOM) return;
    ITfProperty *prop = nullptr;
    if (FAILED(pic->GetProperty(GUID_PROP_ATTRIBUTE, &prop)) || !prop) return;
    if (on) {
        VARIANT var;
        VariantInit(&var);
        var.vt = VT_I4;
        var.lVal = static_cast<LONG>(displayAtom_);
        prop->SetValue(ec, range, &var);
    } else {
        prop->Clear(ec, range);
    }
    prop->Release();
}

HRESULT TextService::CommitAt(TfEditCookie ec, ITfContext *pic, const std::wstring &text,
                              const std::wstring &replacing, ITfComposition *composition) {
    if (!pic) {
        if (composition) composition->Release();
        return E_INVALIDARG;
    }
    ITfComposition *comp = composition;
    if (!comp) {  // the current one, as of now
        comp = composition_;
        composition_ = nullptr;
    }

    // An open composition holds the provisional text: the committed text takes its place.
    if (comp) {
        ITfRange *range = nullptr;
        HRESULT hr = comp->GetRange(&range);
        if (SUCCEEDED(hr) && range) {
            SetDisplayAttribute(ec, pic, range, false);
            hr = range->SetText(ec, 0, text.c_str(), static_cast<LONG>(text.size()));
            SelectEnd(ec, pic, range);
            range->Release();
        }
        comp->EndComposition(ec);
        comp->Release();
        return hr;
    }

    // Otherwise the text replaces `replacing` just before the caret (a Sanskrit word or a
    // letter given an accent), checked first; if the caret has moved, nothing is replaced.
    if (!replacing.empty()) {
        TF_SELECTION sel = {};
        ULONG fetched = 0;
        if (FAILED(pic->GetSelection(ec, TF_DEFAULT_SELECTION, 1, &sel, &fetched)) ||
            fetched != 1) {
            return E_FAIL;
        }
        ITfRange *range = sel.range;
        range->Collapse(ec, TF_ANCHOR_START);
        LONG moved = 0;
        HRESULT hr = range->ShiftStart(ec, -static_cast<LONG>(replacing.size()), &moved, nullptr);
        std::wstring before(replacing.size() + 1, L'\0');
        ULONG got = 0;
        if (SUCCEEDED(hr) && -moved == static_cast<LONG>(replacing.size())) {
            hr = range->GetText(ec, 0, before.data(), static_cast<ULONG>(replacing.size()), &got);
        }
        before.resize(got);
        if (SUCCEEDED(hr) && before == replacing) {
            hr = range->SetText(ec, 0, text.c_str(), static_cast<LONG>(text.size()));
            if (SUCCEEDED(hr)) SelectEnd(ec, pic, range);
        }
        range->Release();
        return hr;
    }

    if (text.empty()) return S_OK;
    ITfInsertAtSelection *insert = nullptr;
    if (FAILED(pic->QueryInterface(IID_ITfInsertAtSelection, (void **)&insert))) return E_FAIL;
    ITfRange *range = nullptr;
    HRESULT hr =
        insert->InsertTextAtSelection(ec, 0, text.c_str(), static_cast<LONG>(text.size()), &range);
    insert->Release();
    if (SUCCEEDED(hr) && range) {
        SelectEnd(ec, pic, range);
        range->Release();
    }
    return hr;
}

HRESULT TextService::StartCompositionAt(TfEditCookie ec, ITfContext *pic) {
    ITfInsertAtSelection *insert = nullptr;
    if (FAILED(pic->QueryInterface(IID_ITfInsertAtSelection, (void **)&insert))) return E_FAIL;
    ITfRange *range = nullptr;
    HRESULT hr = insert->InsertTextAtSelection(ec, TF_IAS_QUERYONLY, nullptr, 0, &range);
    insert->Release();
    if (FAILED(hr) || !range) return E_FAIL;

    ITfContextComposition *ctxComp = nullptr;
    hr = pic->QueryInterface(IID_ITfContextComposition, (void **)&ctxComp);
    if (SUCCEEDED(hr)) {
        ITfComposition *comp = nullptr;
        hr = ctxComp->StartComposition(ec, range, static_cast<ITfCompositionSink *>(this), &comp);
        ctxComp->Release();
        if (SUCCEEDED(hr) && comp) {
            composition_ = comp;
        } else if (SUCCEEDED(hr)) {
            hr = E_FAIL;  // the application refused a composition
        }
    }
    range->Release();
    return hr;
}

HRESULT TextService::SetCompositionAt(TfEditCookie ec, ITfContext *pic, const std::wstring &text) {
    if (!pic) return E_INVALIDARG;
    if (text.empty()) {
        CancelCompositionAt(ec);
        return S_OK;
    }
    if (!composition_) {
        HRESULT hr = StartCompositionAt(ec, pic);
        if (FAILED(hr)) return hr;
    }
    ITfRange *range = nullptr;
    if (FAILED(composition_->GetRange(&range)) || !range) return E_FAIL;
    HRESULT hr = range->SetText(ec, 0, text.c_str(), static_cast<LONG>(text.size()));
    if (SUCCEEDED(hr)) {
        SetDisplayAttribute(ec, pic, range, true);
        SelectEnd(ec, pic, range);
    }
    range->Release();
    return hr;
}

void TextService::CancelCompositionAt(TfEditCookie ec) {
    if (!composition_) return;
    // Clear the pointer first: ending is our own doing, not a termination.
    ITfComposition *comp = composition_;
    composition_ = nullptr;
    ITfRange *range = nullptr;
    if (SUCCEEDED(comp->GetRange(&range)) && range) {
        range->SetText(ec, 0, L"", 0);
        range->Release();
    }
    comp->EndComposition(ec);
    comp->Release();
}

STDMETHODIMP TextService::OnCompositionTerminated(TfEditCookie /*ecWrite*/,
                                                  ITfComposition *pComposition) {
    // Only reset when the *application* ended our composition (click away, etc.).
    // CommitAt / CancelCompositionAt null composition_ before EndComposition; those
    // callbacks must not wipe an open accent palette.
    if (composition_ && composition_ == pComposition) {
        composition_->Release();
        composition_ = nullptr;
        host_.Reset();
        AccentPanel::Instance().Hide();
        accentHeldVk_ = 0;
        StopAccentHoldTimer();
    }
    return S_OK;
}

// --- Focus --------------------------------------------------------------------

STDMETHODIMP TextService::OnInitDocumentMgr(ITfDocumentMgr * /*pdim*/) { return S_OK; }
STDMETHODIMP TextService::OnUninitDocumentMgr(ITfDocumentMgr * /*pdim*/) { return S_OK; }

STDMETHODIMP TextService::OnSetFocus(ITfDocumentMgr *pdimFocus, ITfDocumentMgr *pdimPrevFocus) {
    if (pdimFocus == pdimPrevFocus) return S_OK;
    // Clicks on Symbols/Stacker/accents can clear document focus briefly; ignore
    // so we do not reset the composer / hide the toolbar mid-palette.
    if (!pdimFocus &&
        (PaletteOpen() || AccentPanel::Instance().IsVisible() || host_.AccentOpen())) {
        return S_OK;
    }

    // Finish what was being typed in the document being left, before anything is typed
    // in the next one.
    ITfContext *prev = nullptr;
    if (pdimPrevFocus) pdimPrevFocus->GetTop(&prev);
    CommitPendingInto(prev);
    if (prev) prev->Release();
    lastTest_ = {};
    if (pdimFocus) {
        // Prefer ReloadPrefs over a full OnActivate when returning from Symbols:
        // OnActivate resets mode memory mid-session. Full activate only when we
        // actually had a previous document (real focus change).
        if (pdimPrevFocus) {
            host_.OnActivate();
        } else {
            host_.ReloadPrefs();
        }
        SyncToolbar();
    } else {
        toolbar_.ScheduleHide();
    }
    return S_OK;
}

STDMETHODIMP TextService::OnPushContext(ITfContext * /*pic*/) { return S_OK; }
STDMETHODIMP TextService::OnPopContext(ITfContext * /*pic*/) { return S_OK; }

// --- Display attributes -------------------------------------------------------

STDMETHODIMP TextService::EnumDisplayAttributeInfo(IEnumTfDisplayAttributeInfo **ppEnum) {
    if (!ppEnum) return E_INVALIDARG;
    *ppEnum = new (std::nothrow) DisplayAttributeEnum();
    return *ppEnum ? S_OK : E_OUTOFMEMORY;
}

STDMETHODIMP TextService::GetDisplayAttributeInfo(REFGUID guid, ITfDisplayAttributeInfo **ppInfo) {
    if (!ppInfo) return E_INVALIDARG;
    *ppInfo = nullptr;
    if (!IsEqualGUID(guid, GUID_TTimeDisplayAttribute)) return E_INVALIDARG;
    *ppInfo = new (std::nothrow) DisplayAttributeInfo();
    return *ppInfo ? S_OK : E_OUTOFMEMORY;
}

// --- Converter ----------------------------------------------------------------

void TextService::ConvertSelectionInPlace(ITfContext *pic) {
    if (!pic) {
        pic = FocusedDocumentContext();
        if (!pic) {
            // No document context and no selection we can read — open the window.
            OpenConverterWindow(L"");
            return;
        }
        ConvertSelectionInPlace(pic);
        pic->Release();
        return;
    }

    CommitPendingInto(pic);
    std::wstring selection;
    if (!ReadSelectionText(pic, &selection) || selection.empty()) {
        // Empty selection: never invent text from the clipboard.
        OpenConverterWindow(L"");
        return;
    }

    const bool pre = ttime_settings::OutputPrecomposed();
    auto result =
        ttime_convert_logic::Convert(selection, ttime_convert_logic::Direction::Auto, pre);
    HRESULT hr = RequestReplaceSelection(pic, result.text);
    if (FAILED(hr)) {
        // We already have the converted text — paste it; never synthesize Ctrl+C.
        if (!ClipboardPasteConverted(result.text)) OpenConverterWindow(selection);
    }
}

std::wstring TextService::ReadRangeTextSync(ITfRange *range) {
    if (!range) return {};
    ITfContext *pic = nullptr;
    if (FAILED(range->GetContext(&pic)) || !pic) return {};

    std::wstring out;
    class Reader : public EditSessionBase {
    public:
        Reader(TextService *service, ITfContext *context, ITfRange *range, std::wstring *out)
            : EditSessionBase(service, context), range_(range), out_(out) {
            if (range_) range_->AddRef();
        }
        ~Reader() override {
            if (range_) range_->Release();
        }
        STDMETHODIMP DoEditSession(TfEditCookie ec) override {
            if (!range_) return E_FAIL;
            ULONG capacity = 256;
            for (;;) {
                std::wstring buf(capacity, L'\0');
                ULONG got = 0;
                HRESULT hr = range_->GetText(ec, 0, buf.data(), capacity, &got);
                if (FAILED(hr)) break;
                if (got < capacity || capacity >= 1024 * 1024) {
                    out_->assign(buf.data(), got);
                    break;
                }
                capacity *= 2;
            }
            return S_OK;
        }

    private:
        ITfRange *range_ = nullptr;
        std::wstring *out_;
    };

    auto *session = new (std::nothrow) Reader(this, pic, range, &out);
    if (!session) {
        pic->Release();
        return {};
    }
    HRESULT hrSession = S_OK;
    pic->RequestEditSession(clientId_, session, TF_ES_SYNC | TF_ES_READ, &hrSession);
    session->Release();
    pic->Release();
    return out;
}

HRESULT TextService::ApplyConvertToRange(ITfRange *range, int direction) {
    if (!range) return E_INVALIDARG;
    std::wstring text = ReadRangeTextSync(range);
    if (text.empty()) return E_FAIL;

    const bool pre = ttime_settings::OutputPrecomposed();
    auto result = ttime_convert_logic::Convert(
        text, static_cast<ttime_convert_logic::Direction>(direction), pre);

    ITfContext *pic = nullptr;
    if (FAILED(range->GetContext(&pic)) || !pic) return E_FAIL;

    class Writer : public EditSessionBase {
    public:
        Writer(TextService *service, ITfContext *context, ITfRange *range, std::wstring text)
            : EditSessionBase(service, context), range_(range), text_(std::move(text)) {
            if (range_) range_->AddRef();
        }
        ~Writer() override {
            if (range_) range_->Release();
        }
        STDMETHODIMP DoEditSession(TfEditCookie ec) override {
            if (!range_) return E_FAIL;
            HRESULT hr = range_->SetText(ec, 0, text_.c_str(), static_cast<LONG>(text_.size()));
            if (SUCCEEDED(hr) && context_) {
                range_->Collapse(ec, TF_ANCHOR_END);
                TF_SELECTION sel = {};
                sel.range = range_;
                sel.style.ase = TF_AE_NONE;
                sel.style.fInterimChar = FALSE;
                context_->SetSelection(ec, 1, &sel);
            }
            return hr;
        }

    private:
        ITfRange *range_ = nullptr;
        std::wstring text_;
    };

    CommitPendingInto(pic);
    auto *session = new (std::nothrow) Writer(this, pic, range, std::move(result.text));
    HRESULT hr = session ? Request(clientId_, pic, session) : E_OUTOFMEMORY;
    pic->Release();
    return hr;
}

namespace {

UINT ExcludeClipboardFormat() {
    static const UINT fmt =
        RegisterClipboardFormatW(L"ExcludeClipboardContentFromMonitorProcessing");
    return fmt;
}

bool IsConsoleLikeForeground() {
    HWND fg = GetForegroundWindow();
    if (!fg) return false;
    wchar_t cls[128] = {};
    if (!GetClassNameW(fg, cls, 128)) return false;
    // Console hosts and common terminals — never SendInput Ctrl+V into these.
    return _wcsicmp(cls, L"ConsoleWindowClass") == 0 ||
           _wcsicmp(cls, L"CASCADIA_HOSTING_WINDOW_CLASS") == 0 ||
           _wcsicmp(cls, L"VirtualConsoleClass") == 0 ||
           _wcsicmp(cls, L"Windows.UI.Core.CoreWindow") == 0;
}

bool SetClipboardUnicodeOnly(const std::wstring &text) {
    if (!OpenClipboard(nullptr)) return false;
    EmptyClipboard();
    // Keep Win+V / cloud clipboard from indexing this transient paste.
    if (UINT fmt = ExcludeClipboardFormat()) {
        HGLOBAL marker = GlobalAlloc(GMEM_MOVEABLE, 1);
        if (marker) {
            void *m = GlobalLock(marker);
            if (m) {
                *static_cast<char *>(m) = 0;
                GlobalUnlock(marker);
                SetClipboardData(fmt, marker);
            } else {
                GlobalFree(marker);
            }
        }
    }
    const size_t bytes = (text.size() + 1) * sizeof(wchar_t);
    HGLOBAL h = GlobalAlloc(GMEM_MOVEABLE, bytes);
    if (!h) {
        CloseClipboard();
        return false;
    }
    void *p = GlobalLock(h);
    if (!p) {
        GlobalFree(h);
        CloseClipboard();
        return false;
    }
    memcpy(p, text.c_str(), bytes);
    GlobalUnlock(h);
    SetClipboardData(CF_UNICODETEXT, h);
    CloseClipboard();
    return true;
}

void ReleaseModifiersAndSendCtrlV() {
    // Release only modifiers that are physically down, so we don't send Ctrl+Shift+V
    // while a chord is held.
    INPUT ups[6] = {};
    UINT n = 0;
    for (WORD vk : {VK_SHIFT, VK_MENU, VK_LWIN, VK_RWIN}) {
        if ((GetAsyncKeyState(vk) & 0x8000) == 0) continue;
        ups[n].type = INPUT_KEYBOARD;
        ups[n].ki.wVk = vk;
        ups[n].ki.dwFlags = KEYEVENTF_KEYUP;
        ++n;
    }
    if (n) SendInput(n, ups, sizeof(INPUT));

    INPUT keys[4] = {};
    keys[0].type = INPUT_KEYBOARD;
    keys[0].ki.wVk = VK_CONTROL;
    keys[1].type = INPUT_KEYBOARD;
    keys[1].ki.wVk = 'V';
    keys[2].type = INPUT_KEYBOARD;
    keys[2].ki.wVk = 'V';
    keys[2].ki.dwFlags = KEYEVENTF_KEYUP;
    keys[3].type = INPUT_KEYBOARD;
    keys[3].ki.wVk = VK_CONTROL;
    keys[3].ki.dwFlags = KEYEVENTF_KEYUP;
    SendInput(4, keys, sizeof(INPUT));
}

}  // namespace

bool TextService::ClipboardPasteConverted(const std::wstring &converted) {
    if (converted.empty()) return false;
    if (IsConsoleLikeForeground()) return false;
    if (!SetClipboardUnicodeOnly(converted)) return false;

    ReleaseModifiersAndSendCtrlV();
    // The converted text stays on the clipboard: restoring the old contents after a
    // fixed delay can race a slow host (Word) and paste the old text instead. The
    // clipboard is flagged to stay out of Win+V history and cloud sync.
    return true;
}

void TextService::OpenConverterWindow(const std::wstring &seed) {
    wchar_t path[MAX_PATH] = {};
    if (!GetModuleFileNameW(g_hInst, path, MAX_PATH)) return;
    wchar_t *slash = wcsrchr(path, L'\\');
    if (!slash) return;
    wcscpy_s(slash + 1, MAX_PATH - (slash + 1 - path), L"TTime.exe");

    std::wstring params = L"--convert";
    std::wstring seedFile;
    if (!seed.empty()) {
        wchar_t tempDir[MAX_PATH] = {};
        wchar_t seedPath[MAX_PATH] = {};
        if (GetTempPathW(MAX_PATH, tempDir) && GetTempFileNameW(tempDir, L"ttc", 0, seedPath)) {
            HANDLE f = CreateFileW(seedPath, GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS,
                                   FILE_ATTRIBUTE_TEMPORARY, nullptr);
            if (f != INVALID_HANDLE_VALUE) {
                DWORD written = 0;
                const std::string utf8 = WideToUtf8(seed);
                WriteFile(f, utf8.data(), static_cast<DWORD>(utf8.size()), &written, nullptr);
                CloseHandle(f);
                params += L" --seed \"";
                params += seedPath;
                params += L"\"";
                seedFile = seedPath;
            } else {
                DeleteFileW(seedPath);
            }
        }
    }

    HINSTANCE launched =
        ShellExecuteW(nullptr, L"open", path, params.c_str(), nullptr, SW_SHOWNORMAL);
    if (reinterpret_cast<INT_PTR>(launched) <= 32 && !seedFile.empty()) {
        DeleteFileW(seedFile.c_str());
    }
}

HRESULT CreateTextService(IUnknown **ppunk) {
    if (!ppunk) return E_INVALIDARG;
    *ppunk = nullptr;
    TextService *svc = new (std::nothrow) TextService();
    if (!svc) return E_OUTOFMEMORY;
    *ppunk = static_cast<ITfTextInputProcessorEx *>(svc);
    return S_OK;
}
