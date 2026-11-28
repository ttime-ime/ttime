#include "StackerPanel.h"

#include "Globals.h"
#include "LatinLayouts.h"
#include "Settings.h"

#include <windowsx.h>

#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

namespace {

constexpr wchar_t kClass[] = L"TTimeStackerPanel";
constexpr int kCols = 10;
constexpr int kCellW = 44;
constexpr int kCellH = 48;
constexpr int kPad = 8;
constexpr int kHeaderH = 28;
constexpr int kPreviewH = 52;
constexpr int kPresetH = 28;
constexpr int kActionH = 32;
constexpr int kFooterH = 36;
constexpr int kGap = 3;
constexpr UINT kMsgHide = WM_USER + 70;

struct Preset {
    const wchar_t *label;
    const char *keys;  // space-separated EWTS keys for ttime_stacker_use_preset
};

constexpr Preset kPresets[] = {
    {L"kṣa", "k Sh"},     {L"jña", "j ny"},      {L"ṣṭha", "Sh Th"},
    {L"stra", "s t r"},   {L"ddhya", "d dh y"},  {L"kṣma", "k Sh m"},
    {L"rgya", "r g y"},   {L"bsgrub", "b s g r"},
};

bool JsonStringField(const char *json, const char *key, std::string *out) {
    if (!json || !key || !out) return false;
    std::string needle = std::string("\"") + key + "\":";
    const char *p = strstr(json, needle.c_str());
    if (!p) return false;
    p += needle.size();
    while (*p == ' ') p++;
    if (*p == 'n' && strncmp(p, "null", 4) == 0) {
        out->clear();
        return true;
    }
    if (*p != '"') return false;
    p++;
    out->clear();
    while (*p && *p != '"') {
        if (*p == '\\' && p[1]) {
            p++;
            out->push_back(*p++);
        } else {
            out->push_back(*p++);
        }
    }
    return true;
}

// Walk each {"key","example"} object inside "name":[ … ].
void ForEachLetterObject(const char *json, const char *arrayName,
                         void (*fn)(const char *obj, size_t len, void *user), void *user) {
    std::string needle = std::string("\"") + arrayName + "\":";
    const char *p = strstr(json, needle.c_str());
    if (!p) return;
    p = strchr(p, '[');
    if (!p) return;
    p++;
    while (*p) {
        while (*p == ' ' || *p == ',' || *p == '\n' || *p == '\r') p++;
        if (*p == ']') break;
        if (*p != '{') break;
        const char *start = p;
        int depth = 0;
        do {
            if (*p == '{') depth++;
            else if (*p == '}') depth--;
            else if (*p == '"') {
                p++;
                while (*p && *p != '"') {
                    if (*p == '\\' && p[1]) p++;
                    p++;
                }
            }
            if (*p) p++;
        } while (*p && depth > 0);
        fn(start, static_cast<size_t>(p - start), user);
    }
}

// Walk string values inside "name":["a","b",…] (layers / marks in state JSON).
void ForEachJsonString(const char *json, const char *arrayName,
                       void (*fn)(const char *s, size_t len, void *user), void *user) {
    std::string needle = std::string("\"") + arrayName + "\":";
    const char *p = strstr(json, needle.c_str());
    if (!p) return;
    p = strchr(p, '[');
    if (!p) return;
    p++;
    while (*p) {
        while (*p == ' ' || *p == ',' || *p == '\n' || *p == '\r') p++;
        if (*p == ']') break;
        if (*p != '"') break;
        p++;
        const char *start = p;
        while (*p && *p != '"') {
            if (*p == '\\' && p[1]) p++;
            p++;
        }
        fn(start, static_cast<size_t>(p - start), user);
        if (*p == '"') p++;
    }
}

// Local letter type for alphabet parse (mirrors StackerPanel::Letter fields).
struct AlphaLetter {
    std::string key;
    std::wstring example;
    std::wstring label;
};

struct AlphaCtx {
    std::vector<AlphaLetter> *out;
};

void OnLetterObject(const char *obj, size_t len, void *user) {
    auto *ctx = static_cast<AlphaCtx *>(user);
    std::string slice(obj, len);
    std::string key, example;
    JsonStringField(slice.c_str(), "key", &key);
    JsonStringField(slice.c_str(), "example", &example);
    if (key.empty()) return;
    AlphaLetter L;
    L.key = key;
    L.example = Utf8ToWide(example.empty() ? key.c_str() : example.c_str());
    L.label = Utf8ToWide(key.c_str());
    ctx->out->push_back(std::move(L));
}

void OnLayerString(const char *s, size_t len, void *user) {
    auto *out = static_cast<std::vector<std::wstring> *>(user);
    std::string slice(s, len);
    out->push_back(Utf8ToWide(slice.c_str()));
}

bool Down(int vk) { return (GetKeyState(vk) & 0x8000) != 0; }

HFONT MakeGlyphFont(int px) {
    HFONT f = CreateFontW(px, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                          OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
                          DEFAULT_PITCH | FF_DONTCARE, L"Microsoft Himalaya");
    if (!f) {
        f = CreateFontW(px, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                        OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
                        DEFAULT_PITCH | FF_DONTCARE, L"Noto Sans Tibetan");
    }
    return f;
}

void DrawFramed(HDC hdc, const RECT &rc, bool fillHighlight) {
    if (fillHighlight) {
        FillRect(hdc, &rc, reinterpret_cast<HBRUSH>(COLOR_HIGHLIGHT + 1));
    } else {
        FrameRect(hdc, &rc, reinterpret_cast<HBRUSH>(COLOR_GRAYTEXT + 1));
    }
}

}  // namespace

// --- StackerPanel ------------------------------------------------------------

StackerPanel *StackerPanel::hookOwner_ = nullptr;

StackerPanel::StackerPanel()
    : stacker_(ttime_stacker_new(ttime_settings::OutputPrecomposed())) {}

StackerPanel::~StackerPanel() {
    RemoveKeyHook();
    if (hwnd_) DestroyWindow(hwnd_);
    ttime_stacker_free(stacker_);
    stacker_ = nullptr;
}

void StackerPanel::SetOnInsert(InsertFn fn, void *user) {
    onInsert_ = fn;
    onInsertUser_ = user;
}

void StackerPanel::SetOnClose(CloseFn fn, void *user) {
    onClose_ = fn;
    onCloseUser_ = user;
}

bool StackerPanel::IsVisible() const { return hwnd_ && IsWindowVisible(hwnd_); }

void StackerPanel::InstallKeyHook() {
    if (keyHook_) return;
    hookOwner_ = this;
    keyHook_ = SetWindowsHookExW(WH_KEYBOARD, KeyHookProc, nullptr, GetCurrentThreadId());
}

void StackerPanel::RemoveKeyHook() {
    if (keyHook_) {
        UnhookWindowsHookEx(keyHook_);
        keyHook_ = nullptr;
    }
    if (hookOwner_ == this) hookOwner_ = nullptr;
}

LRESULT CALLBACK StackerPanel::KeyHookProc(int code, WPARAM wParam, LPARAM lParam) {
    if (code == HC_ACTION && hookOwner_ && hookOwner_->IsVisible()) {
        const bool keyUp = (lParam & (1 << 31)) != 0;
        if (!keyUp && hookOwner_->HandleKey(wParam, lParam)) {
            return 1;
        }
    }
    return CallNextHookEx(hookOwner_ ? hookOwner_->keyHook_ : nullptr, code, wParam, lParam);
}

void StackerPanel::Hide() {
    RemoveKeyHook();
    if (hwnd_) ShowWindow(hwnd_, SW_HIDE);
    if (onClose_) onClose_(onCloseUser_);
}

void StackerPanel::ToggleNear(POINT nearScreen) {
    if (IsVisible()) Hide();
    else ShowNear(nearScreen);
}

void StackerPanel::EnsureWindow() {
    if (hwnd_) return;
    WNDCLASSW wc = {};
    wc.lpfnWndProc = WndProc;
    wc.hInstance = g_hInst;
    wc.lpszClassName = kClass;
    wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
    wc.hbrBackground = reinterpret_cast<HBRUSH>(COLOR_WINDOW + 1);
    RegisterClassW(&wc);
    hwnd_ = CreateWindowExW(WS_EX_TOOLWINDOW | WS_EX_TOPMOST | WS_EX_NOACTIVATE, kClass, L"Stacker",
                            WS_POPUP | WS_BORDER, 0, 0, 100, 100, nullptr, nullptr, g_hInst, this);
}

void StackerPanel::LoadAlphabet() {
    if (!consonants_.empty()) return;
    char *json = ttime_stack_alphabet_json();
    if (!json) return;

    std::vector<AlphaLetter> cons, sub, vows, marks;
    AlphaCtx cctx{&cons}, sctx{&sub}, vctx{&vows}, mctx{&marks};
    ForEachLetterObject(json, "consonants", OnLetterObject, &cctx);
    ForEachLetterObject(json, "subjoinedOnly", OnLetterObject, &sctx);
    ForEachLetterObject(json, "vowels", OnLetterObject, &vctx);
    ForEachLetterObject(json, "marks", OnLetterObject, &mctx);
    ttime_string_free(json);

    auto toPanel = [](std::vector<AlphaLetter> &src, std::vector<Letter> *dst) {
        for (auto &a : src) {
            Letter L;
            L.key = std::move(a.key);
            L.example = std::move(a.example);
            L.label = std::move(a.label);
            dst->push_back(std::move(L));
        }
    };
    toPanel(cons, &consonants_);
    toPanel(sub, &consonants_);  // one grid, like macOS
    toPanel(vows, &vowels_);
    toPanel(marks, &marks_);
}

void StackerPanel::ReloadState() {
    layersLine_.clear();
    preview_.clear();
    shortest_.clear();
    hint_.clear();
    typed_.clear();
    resultKind_.clear();
    if (!stacker_) return;

    char *json = ttime_stacker_state_json(stacker_);
    if (!json) return;

    std::vector<std::wstring> layers;
    ForEachJsonString(json, "layers", OnLayerString, &layers);
    for (size_t i = 0; i < layers.size(); i++) {
        if (i) layersLine_ += L" + ";
        layersLine_ += layers[i];
    }

    std::string typed, hint;
    JsonStringField(json, "typed", &typed);
    JsonStringField(json, "hint", &hint);
    typed_ = Utf8ToWide(typed.c_str());
    hint_ = Utf8ToWide(hint.c_str());

    // result: {"kind":"built","text":…,"shortest":…} or empty/failed
    const char *rp = strstr(json, "\"result\":");
    if (rp) {
        std::string kind;
        JsonStringField(rp, "kind", &kind);
        resultKind_ = kind;
        if (kind == "built") {
            std::string text, shortest;
            JsonStringField(rp, "text", &text);
            JsonStringField(rp, "shortest", &shortest);
            preview_ = Utf8ToWide(text.c_str());
            shortest_ = Utf8ToWide(shortest.c_str());
        } else if (kind == "failed") {
            std::string err;
            JsonStringField(rp, "error", &err);
            if (hint_.empty()) hint_ = Utf8ToWide(err.c_str());
        }
    }

    ttime_string_free(json);

    if (hint_.empty()) {
        hint_ = L"Click letters or type EWTS · Space confirms · Enter inserts · Esc closes";
    }
}

void StackerPanel::RebuildHits(int clientW) {
    hits_.clear();
    const int contentW = clientW > 0 ? clientW : (kPad * 2 + kCols * kCellW + (kCols - 1) * kGap);
    int y = kHeaderH;

    // Close
    Hit close;
    close.kind = HitKind::Close;
    close.rc = {contentW - 56, 2, contentW - 4, kHeaderH - 2};
    hits_.push_back(close);

    // Preview strip: layers are clickable to remove
    y += 4;
    {
        Hit insertBtn;
        insertBtn.kind = HitKind::Insert;
        insertBtn.rc = {contentW - 140, y, contentW - kPad, y + 24};
        hits_.push_back(insertBtn);
        Hit clearBtn;
        clearBtn.kind = HitKind::Clear;
        clearBtn.rc = {contentW - 220, y, contentW - 148, y + 24};
        hits_.push_back(clearBtn);
    }
    y += kPreviewH;

    // Presets
    int px = kPad;
    for (int i = 0; i < static_cast<int>(sizeof(kPresets) / sizeof(kPresets[0])); i++) {
        const int bw = 52;
        if (px + bw > contentW - kPad) {
            px = kPad;
            y += kPresetH + 2;
        }
        Hit h;
        h.kind = HitKind::Preset;
        h.index = i;
        h.key = kPresets[i].keys;
        h.rc = {px, y, px + bw, y + kPresetH - 4};
        hits_.push_back(h);
        px += bw + kGap;
    }
    y += kPresetH + kPad;

    // Consonant grid
    for (size_t i = 0; i < consonants_.size(); i++) {
        const int col = static_cast<int>(i) % kCols;
        const int row = static_cast<int>(i) / kCols;
        Hit h;
        h.kind = HitKind::Consonant;
        h.index = static_cast<int>(i);
        h.key = consonants_[i].key;
        h.rc = {kPad + col * (kCellW + kGap), y + row * (kCellH + kGap), 0, 0};
        h.rc.right = h.rc.left + kCellW;
        h.rc.bottom = h.rc.top + kCellH;
        hits_.push_back(h);
    }
    const int consRows =
        consonants_.empty() ? 0 : (static_cast<int>(consonants_.size()) + kCols - 1) / kCols;
    y += consRows * (kCellH + kGap) + kPad;

    // Vowels (inherent a first as empty key)
    {
        Hit a;
        a.kind = HitKind::Vowel;
        a.index = -1;
        a.key.clear();
        a.rc = {kPad, y, kPad + kCellW, y + kCellH};
        hits_.push_back(a);
        for (size_t i = 0; i < vowels_.size(); i++) {
            Hit h;
            h.kind = HitKind::Vowel;
            h.index = static_cast<int>(i);
            h.key = vowels_[i].key;
            h.rc = {kPad + static_cast<int>(i + 1) * (kCellW + kGap), y,
                    kPad + static_cast<int>(i + 1) * (kCellW + kGap) + kCellW, y + kCellH};
            hits_.push_back(h);
        }
    }
    y += kCellH + kGap + 4;

    // Marks
    for (size_t i = 0; i < marks_.size(); i++) {
        Hit h;
        h.kind = HitKind::Mark;
        h.index = static_cast<int>(i);
        h.key = marks_[i].key;
        h.rc = {kPad + static_cast<int>(i) * (kCellW + kGap), y,
                kPad + static_cast<int>(i) * (kCellW + kGap) + kCellW, y + kCellH};
        hits_.push_back(h);
    }
}

void StackerPanel::Place(POINT nearScreen) {
    if (!hwnd_) return;
    const int consRows =
        consonants_.empty() ? 1 : (static_cast<int>(consonants_.size()) + kCols - 1) / kCols;
    const int gridW = kPad * 2 + kCols * kCellW + (kCols - 1) * kGap;
    const int vowelRows = 1;
    const int markRows = marks_.empty() ? 0 : 1;
    const int h = kHeaderH + kPreviewH + kPresetH + kPad +
                  consRows * (kCellH + kGap) + kPad + vowelRows * (kCellH + kGap) + 4 +
                  markRows * (kCellH + kGap) + kFooterH + kPad;
    const int w = gridW;

    RebuildHits(w);

    int x = nearScreen.x;
    int y = nearScreen.y + 8;
    MONITORINFO mi = {sizeof(mi)};
    HMONITOR mon = MonitorFromPoint(nearScreen, MONITOR_DEFAULTTONEAREST);
    if (GetMonitorInfoW(mon, &mi)) {
        if (x + w > mi.rcWork.right) x = mi.rcWork.right - w;
        if (x < mi.rcWork.left) x = mi.rcWork.left;
        if (y + h > mi.rcWork.bottom) y = nearScreen.y - h - 8;
        if (y < mi.rcWork.top) y = mi.rcWork.top;
    }
    SetWindowPos(hwnd_, HWND_TOPMOST, x, y, w, h, SWP_NOACTIVATE | SWP_SHOWWINDOW);
    InvalidateRect(hwnd_, nullptr, TRUE);
}

void StackerPanel::ShowNear(POINT nearScreen) {
    EnsureWindow();
    LoadAlphabet();
    latinHkl_ = ttime_settings::ResolveLatinHkl();
    if (stacker_) {
        ttime_stacker_set_precomposed(stacker_, ttime_settings::OutputPrecomposed());
        ttime_stacker_clear(stacker_);
        ttime_stacker_set_hint(
            stacker_, "Click letters or type EWTS · Space confirms · Enter inserts · Esc closes");
    }
    ReloadState();
    Place(nearScreen);
    InstallKeyHook();
}

void StackerPanel::DoInsert() {
    if (!stacker_) return;
    char *utf8 = ttime_stacker_consume(stacker_);
    if (!utf8) return;
    std::wstring text = Utf8ToWide(utf8);
    ttime_string_free(utf8);
    ReloadState();
    if (hwnd_) InvalidateRect(hwnd_, nullptr, TRUE);
    if (!text.empty() && onInsert_) onInsert_(text.c_str(), onInsertUser_);
}

void StackerPanel::DoClear() {
    if (!stacker_) return;
    ttime_stacker_clear(stacker_);
    ReloadState();
    if (hwnd_) InvalidateRect(hwnd_, nullptr, TRUE);
}

const StackerPanel::Hit *StackerPanel::HitAt(int x, int y) const {
    POINT p{x, y};
    for (const auto &h : hits_) {
        if (PtInRect(&h.rc, p)) return &h;
    }
    return nullptr;
}

bool StackerPanel::VkToUtf8(WPARAM vk, LPARAM lParam, char *utf8, int cap) {
    if (!utf8 || cap < 2) return false;
    // Shortcuts belong to the app; AltGr (Ctrl+Alt) can still type.
    const bool ctrl = Down(VK_CONTROL), alt = Down(VK_MENU);
    if ((ctrl || alt) && !(ctrl && alt)) return false;
    if (Down(VK_LWIN) || Down(VK_RWIN)) return false;

    BYTE state[256];
    if (!GetKeyboardState(state)) return false;
    const HKL hkl = latinHkl_ ? latinHkl_ : GetKeyboardLayout(0);
    UINT sc = (static_cast<UINT>(lParam) >> 16) & 0xFFu;
    if (lParam & (1 << 24)) sc |= 0xE000;
    UINT mapped = MapVirtualKeyExW(sc, MAPVK_VSC_TO_VK_EX, hkl);
    if (!mapped) mapped = static_cast<UINT>(vk);
    WCHAR chars[8] = {};
    int n = ToUnicodeEx(mapped, sc & 0xFFu, state, chars, 8, 0x4, hkl);
    if (n <= 0) return false;
    for (int i = 0; i < n; i++) {
        if (chars[i] < 0x20 || chars[i] == 0x7F) return false;
    }
    int bytes = WideCharToMultiByte(CP_UTF8, 0, chars, n, nullptr, 0, nullptr, nullptr);
    if (bytes <= 0 || bytes >= cap) return false;
    WideCharToMultiByte(CP_UTF8, 0, chars, n, utf8, cap, nullptr, nullptr);
    utf8[bytes] = 0;
    return true;
}

bool StackerPanel::HandleKey(WPARAM vk, LPARAM lParam) {
    if (!IsVisible() || !stacker_) return false;

    switch (vk) {
    case VK_ESCAPE:
        if (hwnd_) PostMessageW(hwnd_, kMsgHide, 0, 0);
        return true;
    case VK_RETURN:
        if (!typed_.empty()) {
            ttime_stacker_confirm_typed(stacker_);
            ReloadState();
            InvalidateRect(hwnd_, nullptr, TRUE);
        } else if (resultKind_ == "built") {
            DoInsert();
        } else {
            return false;
        }
        return true;
    case VK_BACK:
        if (!ttime_stacker_backspace(stacker_)) return false;
        ReloadState();
        InvalidateRect(hwnd_, nullptr, TRUE);
        return true;
    case VK_SPACE: {
        // Space confirms typed EWTS (macOS); bare Space does nothing useful.
        char utf8[16] = {};
        if (!VkToUtf8(vk, lParam, utf8, sizeof(utf8))) {
            // Still treat Space as confirm when something is typed.
            if (!typed_.empty()) {
                ttime_stacker_confirm_typed(stacker_);
                ReloadState();
                InvalidateRect(hwnd_, nullptr, TRUE);
                return true;
            }
            return false;
        }
        if (utf8[0] == ' ' || utf8[0] == '+') {
            if (typed_.empty()) return utf8[0] == '+';
            ttime_stacker_confirm_typed(stacker_);
        } else {
            ttime_stacker_type(stacker_, utf8);
        }
        ReloadState();
        InvalidateRect(hwnd_, nullptr, TRUE);
        return true;
    }
    default: {
        char utf8[16] = {};
        if (!VkToUtf8(vk, lParam, utf8, sizeof(utf8))) return false;
        if (utf8[0] == ' ' || utf8[0] == '+') {
            if (typed_.empty()) return utf8[0] == '+';
            ttime_stacker_confirm_typed(stacker_);
        } else {
            ttime_stacker_type(stacker_, utf8);
        }
        ReloadState();
        InvalidateRect(hwnd_, nullptr, TRUE);
        return true;
    }
    }
}

LRESULT CALLBACK StackerPanel::WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    StackerPanel *self = nullptr;
    if (msg == WM_NCCREATE) {
        auto *cs = reinterpret_cast<CREATESTRUCTW *>(lParam);
        self = static_cast<StackerPanel *>(cs->lpCreateParams);
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
    } else {
        self = reinterpret_cast<StackerPanel *>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    }
    if (!self) return DefWindowProcW(hwnd, msg, wParam, lParam);

    switch (msg) {
    case WM_PAINT: {
        PAINTSTRUCT ps = {};
        HDC hdc = BeginPaint(hwnd, &ps);
        RECT rc = {};
        GetClientRect(hwnd, &rc);
        FillRect(hdc, &rc, reinterpret_cast<HBRUSH>(COLOR_WINDOW + 1));

        HFONT uiFont = reinterpret_cast<HFONT>(GetStockObject(DEFAULT_GUI_FONT));
        HFONT old = reinterpret_cast<HFONT>(SelectObject(hdc, uiFont));
        SetBkMode(hdc, TRANSPARENT);

        RECT header = {kPad, 4, rc.right - 60, kHeaderH};
        SetTextColor(hdc, GetSysColor(COLOR_GRAYTEXT));
        DrawTextW(hdc, L"Stacker", -1, &header,
                  DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);

        HFONT glyphFont = MakeGlyphFont(26);
        HFONT smallGlyph = MakeGlyphFont(20);

        // Draw from hits_ so paint and hit-test stay aligned.
        for (const auto &h : self->hits_) {
            switch (h.kind) {
            case HitKind::Close:
                FrameRect(hdc, &h.rc, reinterpret_cast<HBRUSH>(COLOR_GRAYTEXT + 1));
                SetTextColor(hdc, GetSysColor(COLOR_WINDOWTEXT));
                SelectObject(hdc, uiFont);
                DrawTextW(hdc, L"Close", -1, const_cast<RECT *>(&h.rc),
                          DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
                break;
            case HitKind::Insert:
                FrameRect(hdc, &h.rc, reinterpret_cast<HBRUSH>(COLOR_GRAYTEXT + 1));
                SetTextColor(hdc, GetSysColor(COLOR_WINDOWTEXT));
                SelectObject(hdc, uiFont);
                DrawTextW(hdc, L"Insert", -1, const_cast<RECT *>(&h.rc),
                          DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
                break;
            case HitKind::Clear:
                FrameRect(hdc, &h.rc, reinterpret_cast<HBRUSH>(COLOR_GRAYTEXT + 1));
                SetTextColor(hdc, GetSysColor(COLOR_WINDOWTEXT));
                SelectObject(hdc, uiFont);
                DrawTextW(hdc, L"Clear", -1, const_cast<RECT *>(&h.rc),
                          DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
                break;
            case HitKind::Preset: {
                FrameRect(hdc, &h.rc, reinterpret_cast<HBRUSH>(COLOR_GRAYTEXT + 1));
                SetTextColor(hdc, GetSysColor(COLOR_WINDOWTEXT));
                SelectObject(hdc, uiFont);
                const wchar_t *lab = L"?";
                if (h.index >= 0 &&
                    h.index < static_cast<int>(sizeof(kPresets) / sizeof(kPresets[0]))) {
                    lab = kPresets[h.index].label;
                }
                DrawTextW(hdc, lab, -1, const_cast<RECT *>(&h.rc),
                          DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX | DT_END_ELLIPSIS);
                break;
            }
            case HitKind::Consonant: {
                if (h.index < 0 || h.index >= static_cast<int>(self->consonants_.size())) break;
                const Letter &L = self->consonants_[static_cast<size_t>(h.index)];
                const bool match =
                    !self->stacker_ || ttime_stacker_matches(self->stacker_, L.key.c_str());
                DrawFramed(hdc, h.rc, false);
                SetTextColor(hdc, match ? GetSysColor(COLOR_WINDOWTEXT)
                                        : GetSysColor(COLOR_GRAYTEXT));
                RECT glyphRc = h.rc;
                glyphRc.bottom = h.rc.top + 30;
                if (glyphFont) SelectObject(hdc, glyphFont);
                DrawTextW(hdc, L.example.c_str(), -1, &glyphRc,
                          DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
                SelectObject(hdc, uiFont);
                SetTextColor(hdc, GetSysColor(COLOR_GRAYTEXT));
                RECT cap = h.rc;
                cap.top = h.rc.top + 30;
                DrawTextW(hdc, L.label.c_str(), -1, &cap,
                          DT_CENTER | DT_TOP | DT_SINGLELINE | DT_NOPREFIX | DT_END_ELLIPSIS);
                break;
            }
            case HitKind::Vowel: {
                DrawFramed(hdc, h.rc, false);
                SetTextColor(hdc, GetSysColor(COLOR_WINDOWTEXT));
                RECT glyphRc = h.rc;
                glyphRc.bottom = h.rc.top + 30;
                if (smallGlyph) SelectObject(hdc, smallGlyph);
                if (h.key.empty()) {
                    DrawTextW(hdc, L"a", -1, &glyphRc,
                              DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
                    SelectObject(hdc, uiFont);
                    SetTextColor(hdc, GetSysColor(COLOR_GRAYTEXT));
                    RECT cap = h.rc;
                    cap.top = h.rc.top + 30;
                    DrawTextW(hdc, L"a", -1, &cap,
                              DT_CENTER | DT_TOP | DT_SINGLELINE | DT_NOPREFIX);
                } else if (h.index >= 0 && h.index < static_cast<int>(self->vowels_.size())) {
                    const Letter &L = self->vowels_[static_cast<size_t>(h.index)];
                    DrawTextW(hdc, L.example.c_str(), -1, &glyphRc,
                              DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
                    SelectObject(hdc, uiFont);
                    SetTextColor(hdc, GetSysColor(COLOR_GRAYTEXT));
                    RECT cap = h.rc;
                    cap.top = h.rc.top + 30;
                    DrawTextW(hdc, L.label.c_str(), -1, &cap,
                              DT_CENTER | DT_TOP | DT_SINGLELINE | DT_NOPREFIX | DT_END_ELLIPSIS);
                }
                break;
            }
            case HitKind::Mark: {
                if (h.index < 0 || h.index >= static_cast<int>(self->marks_.size())) break;
                const Letter &L = self->marks_[static_cast<size_t>(h.index)];
                DrawFramed(hdc, h.rc, false);
                SetTextColor(hdc, GetSysColor(COLOR_WINDOWTEXT));
                RECT glyphRc = h.rc;
                glyphRc.bottom = h.rc.top + 30;
                if (smallGlyph) SelectObject(hdc, smallGlyph);
                DrawTextW(hdc, L.example.c_str(), -1, &glyphRc,
                          DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
                SelectObject(hdc, uiFont);
                SetTextColor(hdc, GetSysColor(COLOR_GRAYTEXT));
                RECT cap = h.rc;
                cap.top = h.rc.top + 30;
                DrawTextW(hdc, L.label.c_str(), -1, &cap,
                          DT_CENTER | DT_TOP | DT_SINGLELINE | DT_NOPREFIX | DT_END_ELLIPSIS);
                break;
            }
            default:
                break;
            }
        }

        // Preview text (layers + glyph + typed) left of the action buttons.
        RECT prev = {kPad, kHeaderH + 4, rc.right - 230, kHeaderH + kPreviewH - 4};
        SetTextColor(hdc, GetSysColor(COLOR_WINDOWTEXT));
        if (glyphFont) SelectObject(hdc, glyphFont);
        std::wstring previewLine = self->preview_.empty() ? L"—" : self->preview_;
        if (!self->typed_.empty()) {
            previewLine += L"  [";
            previewLine += self->typed_;
            previewLine += L"]";
        }
        DrawTextW(hdc, previewLine.c_str(), -1, &prev,
                  DT_LEFT | DT_TOP | DT_SINGLELINE | DT_NOPREFIX | DT_END_ELLIPSIS);
        SelectObject(hdc, uiFont);
        SetTextColor(hdc, GetSysColor(COLOR_GRAYTEXT));
        RECT layerRc = {kPad, kHeaderH + 28, rc.right - 230, kHeaderH + kPreviewH};
        std::wstring layerText =
            self->layersLine_.empty() ? L"(empty)" : self->layersLine_;
        if (!self->shortest_.empty()) {
            layerText += L"  ·  ";
            layerText += self->shortest_;
        }
        DrawTextW(hdc, layerText.c_str(), -1, &layerRc,
                  DT_LEFT | DT_TOP | DT_SINGLELINE | DT_NOPREFIX | DT_END_ELLIPSIS);

        RECT footer = {kPad, rc.bottom - kFooterH + 4, rc.right - kPad, rc.bottom - 4};
        SetTextColor(hdc, GetSysColor(COLOR_GRAYTEXT));
        SelectObject(hdc, uiFont);
        DrawTextW(hdc, self->hint_.c_str(), -1, &footer,
                  DT_LEFT | DT_WORDBREAK | DT_NOPREFIX | DT_END_ELLIPSIS);

        if (glyphFont) DeleteObject(glyphFont);
        if (smallGlyph) DeleteObject(smallGlyph);
        SelectObject(hdc, old);
        EndPaint(hwnd, &ps);
        return 0;
    }
    case WM_LBUTTONDOWN: {
        const int x = GET_X_LPARAM(lParam);
        const int y = GET_Y_LPARAM(lParam);
        const Hit *hit = self->HitAt(x, y);
        if (!hit || !self->stacker_) return 0;
        switch (hit->kind) {
        case HitKind::Close:
            self->Hide();
            break;
        case HitKind::Insert:
            self->DoInsert();
            break;
        case HitKind::Clear:
            self->DoClear();
            break;
        case HitKind::Preset:
            ttime_stacker_use_preset(self->stacker_, hit->key.c_str());
            self->ReloadState();
            InvalidateRect(hwnd, nullptr, TRUE);
            break;
        case HitKind::Consonant:
            ttime_stacker_add_layer(self->stacker_, hit->key.c_str());
            self->ReloadState();
            InvalidateRect(hwnd, nullptr, TRUE);
            break;
        case HitKind::Vowel:
            ttime_stacker_set_vowel(self->stacker_, hit->key.c_str());
            self->ReloadState();
            InvalidateRect(hwnd, nullptr, TRUE);
            break;
        case HitKind::Mark:
            ttime_stacker_toggle_mark(self->stacker_, hit->key.c_str());
            self->ReloadState();
            InvalidateRect(hwnd, nullptr, TRUE);
            break;
        default:
            break;
        }
        return 0;
    }
    case kMsgHide:
        self->Hide();
        return 0;
    case WM_MOUSEACTIVATE:
        return MA_NOACTIVATE;
    case WM_DESTROY:
        self->RemoveKeyHook();
        self->hwnd_ = nullptr;
        return 0;
    default:
        return DefWindowProcW(hwnd, msg, wParam, lParam);
    }
}
