#include "StackerPanel.h"

#include "Globals.h"
#include "Json.h"
#include "LatinLayouts.h"
#include "PanelChrome.h"
#include "Settings.h"

#include <windowsx.h>

#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

namespace {

constexpr wchar_t kClass[] = L"TTimeStackerPanel";
constexpr int kCols = 8;
constexpr int kCellW = 56;      // readable on 96-DPI (macOS 42 feels tiny here)
constexpr int kCellH = 64;
constexpr int kPreviewH = 140;
constexpr int kArtColW = 220;
constexpr int kPresetH = 32;
constexpr int kFooterH = 52;
constexpr int kGap = 6;

int ContentPad(int dpi) { return ttime_panel::ContentInset(dpi); }
constexpr UINT kMsgHide = WM_USER + 70;

ttime_panel::ImageBits g_stackerArt;
bool g_stackerArtTried = false;

void EnsureStackerArt() {
    if (g_stackerArtTried) return;
    g_stackerArtTried = true;
    const std::wstring dir = ttime_panel::FindAssetsDir();
    if (dir.empty()) return;
    if (ttime_panel::IsBrutalStyle()) {
        if (!ttime_panel::LoadImageFile(dir + L"\\stacker-art-brutal.png", &g_stackerArt))
            ttime_panel::LoadImageFile(dir + L"\\stacker-art-brutal.webp", &g_stackerArt);
    } else {
        ttime_panel::LoadImageFile(dir + L"\\stacker-art.webp", &g_stackerArt);
    }
}

struct Preset {
    const wchar_t *label;
    const char *keys;  // space-separated EWTS keys for ttime_stacker_use_preset
};

constexpr Preset kPresets[] = {
    {L"kṣa", "k Sh"},     {L"jña", "j ny"},    {L"ṣṭha", "Sh Th"}, {L"stra", "s t r"},
    {L"ddhya", "d dh y"}, {L"kṣma", "k Sh m"}, {L"rgya", "r g y"}, {L"bsgrub", "b s g r"},
};

// Letters of one alphabet array: [{"key":"k","example":"ཀ"}, …].
void AppendLetters(const ttime_json::Value &alphabet, const char *name,
                   std::vector<StackerPanel::Letter> *out) {
    for (const ttime_json::Value &item : alphabet.Array(name)) {
        const std::string key = item.String("key");
        if (key.empty()) continue;
        const std::string example = item.String("example", key);
        StackerPanel::Letter L;
        L.key = key;
        L.example = Utf8ToWide(example.empty() ? key.c_str() : example.c_str());
        L.label = Utf8ToWide(key.c_str());
        out->push_back(std::move(L));
    }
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

StackerPanel::StackerPanel() : stacker_(ttime_stacker_new(ttime_settings::OutputPrecomposed())) {}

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

void StackerPanel::SetOnSelectTab(SelectTabFn fn, void *user) {
    onSelectTab_ = fn;
    onSelectTabUser_ = user;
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
    if (hwnd_) {
        ttime_panel::SaveWindowOrigin(hwnd_);
        ShowWindow(hwnd_, SW_HIDE);
    }
    if (onClose_) onClose_(onCloseUser_);
}

void StackerPanel::Toggle() {
    if (IsVisible())
        Hide();
    else
        Show();
}

void StackerPanel::EnsureWindow() {
    if (hwnd_) return;
    WNDCLASSW wc = {};
    wc.lpfnWndProc = WndProc;
    wc.hInstance = g_hInst;
    wc.lpszClassName = kClass;
    wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
    wc.hbrBackground = nullptr;
    RegisterClassW(&wc);
    hwnd_ = CreateWindowExW(WS_EX_TOOLWINDOW | WS_EX_TOPMOST | WS_EX_NOACTIVATE, kClass, L"Stacker",
                            WS_POPUP, 0, 0, 100, 100, nullptr, nullptr, g_hInst, this);
    ttime_panel::ApplyRoundedCorners(hwnd_);
}

void StackerPanel::LoadAlphabet() {
    if (!consonants_.empty()) return;
    char *json = ttime_stack_alphabet_json();
    if (!json) return;

    ttime_json::Value alphabet;
    const bool parsed = ttime_json::Parse(json, &alphabet);
    ttime_string_free(json);
    if (!parsed) return;
    AppendLetters(alphabet, "consonants", &consonants_);
    AppendLetters(alphabet, "subjoinedOnly", &consonants_);  // one grid, like macOS
    AppendLetters(alphabet, "vowels", &vowels_);
    AppendLetters(alphabet, "marks", &marks_);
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

    ttime_json::Value state;
    const bool parsed = ttime_json::Parse(json, &state);
    ttime_string_free(json);
    if (parsed) {
        const std::vector<std::string> layers = state.Strings("layers");
        for (size_t i = 0; i < layers.size(); i++) {
            if (i) layersLine_ += L" + ";
            layersLine_ += Utf8ToWide(layers[i].c_str());
        }
        typed_ = Utf8ToWide(state.String("typed").c_str());
        hint_ = Utf8ToWide(state.String("hint").c_str());

        // result: {"kind":"built","text":…,"shortest":…}, {"kind":"failed","error":…} or empty
        if (const ttime_json::Value *r = state.Get("result")) {
            resultKind_ = r->String("kind");
            if (resultKind_ == "built") {
                preview_ = Utf8ToWide(r->String("text").c_str());
                shortest_ = Utf8ToWide(r->String("shortest").c_str());
            } else if (resultKind_ == "failed" && hint_.empty()) {
                hint_ = Utf8ToWide(r->String("error").c_str());
            }
        }
    }

    if (hint_.empty()) {
        hint_ = L"Click letters or type EWTS · Space confirms · Enter inserts · Esc closes";
    }
}

void StackerPanel::RebuildHits(int clientW) {
    hits_.clear();
    EnsureStackerArt();
    const int pad = ContentPad(dpi_);
    const int contentW = clientW > 0 ? clientW : ttime_panel::NavigatorWidth(dpi_);
    const int headerH = ttime_panel::HeaderHeight(dpi_);
    const int previewH = ttime_panel::ScalePx(kPreviewH, dpi_);
    const int cellW = ttime_panel::ScalePx(kCellW, dpi_);
    const int cellH = ttime_panel::ScalePx(kCellH, dpi_);
    const int gap = ttime_panel::ScalePx(kGap, dpi_);
    const int btnH = ttime_panel::ScalePx(32, dpi_);

    int y = headerH + ttime_panel::ScalePx(12, dpi_);

    {
        Hit insertBtn;
        insertBtn.kind = HitKind::Insert;
        insertBtn.rc = {contentW - pad - ttime_panel::ScalePx(100, dpi_), y + ttime_panel::ScalePx(8, dpi_),
                        contentW - pad, y + ttime_panel::ScalePx(8, dpi_) + btnH};
        hits_.push_back(insertBtn);
        Hit clearBtn;
        clearBtn.kind = HitKind::Clear;
        clearBtn.rc = {insertBtn.rc.left - ttime_panel::ScalePx(12 + 88, dpi_), insertBtn.rc.top,
                       insertBtn.rc.left - ttime_panel::ScalePx(12, dpi_), insertBtn.rc.bottom};
        hits_.push_back(clearBtn);
    }
    y += previewH + ttime_panel::ScalePx(12, dpi_);

    int px = pad;
    const int presetH = ttime_panel::ScalePx(kPresetH, dpi_);
    for (int i = 0; i < static_cast<int>(sizeof(kPresets) / sizeof(kPresets[0])); i++) {
        const int bw = ttime_panel::ScalePx(64, dpi_);
        if (px + bw > contentW - pad) {
            px = pad;
            y += presetH + gap;
        }
        Hit h;
        h.kind = HitKind::Preset;
        h.index = i;
        h.key = kPresets[i].keys;
        h.rc = {px, y, px + bw, y + presetH};
        hits_.push_back(h);
        px += bw + gap;
    }
    y += presetH + pad;

    for (size_t i = 0; i < consonants_.size(); i++) {
        const int col = static_cast<int>(i) % kCols;
        const int row = static_cast<int>(i) / kCols;
        Hit h;
        h.kind = HitKind::Consonant;
        h.index = static_cast<int>(i);
        h.key = consonants_[i].key;
        h.rc = {pad + col * (cellW + gap), y + row * (cellH + gap), 0, 0};
        h.rc.right = h.rc.left + cellW;
        h.rc.bottom = h.rc.top + cellH;
        hits_.push_back(h);
    }
    const int consRows =
        consonants_.empty() ? 0 : (static_cast<int>(consonants_.size()) + kCols - 1) / kCols;
    y += consRows * (cellH + gap) + pad;

    {
        Hit a;
        a.kind = HitKind::Vowel;
        a.index = -1;
        a.key.clear();
        a.rc = {pad, y, pad + cellW, y + cellH};
        hits_.push_back(a);
        for (size_t i = 0; i < vowels_.size(); i++) {
            Hit h;
            h.kind = HitKind::Vowel;
            h.index = static_cast<int>(i);
            h.key = vowels_[i].key;
            h.rc = {pad + static_cast<int>(i + 1) * (cellW + gap), y,
                    pad + static_cast<int>(i + 1) * (cellW + gap) + cellW, y + cellH};
            hits_.push_back(h);
        }
    }
    y += cellH + gap + 4;

    for (size_t i = 0; i < marks_.size(); i++) {
        Hit h;
        h.kind = HitKind::Mark;
        h.index = static_cast<int>(i);
        h.key = marks_[i].key;
        h.rc = {pad + static_cast<int>(i) * (cellW + gap), y,
                pad + static_cast<int>(i) * (cellW + gap) + cellW, y + cellH};
        hits_.push_back(h);
    }
}

void StackerPanel::Place() {
    if (!hwnd_) return;
    dpi_ = static_cast<int>(ttime_panel::GetWindowDpiSafe(hwnd_));
    EnsureStackerArt();
    const int headerH = ttime_panel::HeaderHeight(dpi_);
    const int previewH = ttime_panel::ScalePx(kPreviewH, dpi_);
    const int cellH = ttime_panel::ScalePx(kCellH, dpi_);
    const int gap = ttime_panel::ScalePx(kGap, dpi_);
    const int consRows =
        consonants_.empty() ? 1 : (static_cast<int>(consonants_.size()) + kCols - 1) / kCols;
    const int pad = ContentPad(dpi_);
    const int contentH =
        headerH + ttime_panel::ScalePx(12, dpi_) + previewH + ttime_panel::ScalePx(12, dpi_) +
        ttime_panel::ScalePx(kPresetH, dpi_) + pad + consRows * (cellH + gap) + pad +
        (cellH + gap) + 4 + cellH + ttime_panel::ScalePx(kFooterH, dpi_);
    const int w = ttime_panel::NavigatorWidth(dpi_);
    const int remembered = ttime_panel::LoadHeight(ttime_panel::PanelTab::Stacker, dpi_);
    const int floor = ttime_panel::MinHeight(ttime_panel::PanelTab::Stacker, dpi_);
    const int h = (std::max)(floor, (std::max)(contentH, remembered));
    ttime_panel::SaveHeight(ttime_panel::PanelTab::Stacker, h);
    RebuildHits(w);
    ttime_panel::PlaceWindow(hwnd_, w, h);
    InvalidateRect(hwnd_, nullptr, TRUE);
}

void StackerPanel::Show() {
    EnsureWindow();
    g_stackerArtTried = false;
    g_stackerArt = {};
    EnsureStackerArt();
    LoadAlphabet();
    latinHkl_ = ttime_settings::ResolveLatinHkl();
    if (stacker_) {
        ttime_stacker_set_precomposed(stacker_, ttime_settings::OutputPrecomposed());
        ttime_stacker_clear(stacker_);
        ttime_stacker_set_hint(
            stacker_,
            "Click letters or type EWTS · Space confirms · Enter inserts · Tab cycles · Esc closes");
    }
    ReloadState();
    Place();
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
    case VK_TAB:
        if (onSelectTab_)
            onSelectTab_(ttime_panel::NextTab(ttime_panel::PanelTab::Stacker), onSelectTabUser_);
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
    case WM_DPICHANGED:
        self->dpi_ = HIWORD(wParam);
        self->Place();
        return 0;
    case WM_ERASEBKGND:
        return 1;
    case WM_PAINT: {
        PAINTSTRUCT ps = {};
        HDC hdc = BeginPaint(hwnd, &ps);
        RECT rc = {};
        GetClientRect(hwnd, &rc);
        self->dpi_ = static_cast<int>(ttime_panel::GetWindowDpiSafe(hwnd));
        const ttime_panel::Theme th = ttime_panel::CurrentTheme();
        ttime_panel::FillRectColor(hdc, rc, th.paper);
        const int headerH = ttime_panel::HeaderHeight(self->dpi_);
        ttime_panel::PaintHeader(hdc, rc.right, self->dpi_, ttime_panel::PanelTab::Stacker);

        HFONT uiFont = ttime_panel::MakeUiFont(ttime_panel::ScalePx(14, self->dpi_), true);
        HFONT old = reinterpret_cast<HFONT>(SelectObject(hdc, uiFont));
        SetBkMode(hdc, TRANSPARENT);
        const int radius = ttime_panel::ScalePx(th.cellRadius, self->dpi_);
        const int pad = ContentPad(self->dpi_);

        HFONT glyphFont = ttime_panel::MakeTibetanFont(ttime_panel::ScalePx(24, self->dpi_));
        HFONT smallGlyph = ttime_panel::MakeTibetanFont(ttime_panel::ScalePx(22, self->dpi_));
        HFONT capFont = th.brutal
                            ? ttime_panel::MakeSerifFont(ttime_panel::ScalePx(12, self->dpi_), false)
                            : ttime_panel::MakeUiFont(ttime_panel::ScalePx(12, self->dpi_), true);

        auto paintChip = [&](const RECT &r, const wchar_t *label, bool primary) {
            ttime_panel::Color fill = primary ? th.selection : th.surface;
            ttime_panel::Color border = th.controlBorder;
            ttime_panel::FillRoundRectSoft(hdc, r, radius, fill, th.paper,
                                           primary ? nullptr : &border);
            SetTextColor(hdc, primary ? th.selectedInk.Ref() : th.ink.Ref());
            SelectObject(hdc, uiFont);
            DrawTextW(hdc, label, -1, const_cast<RECT *>(&r),
                      DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
        };

        for (const auto &h : self->hits_) {
            switch (h.kind) {
            case HitKind::Insert:
                paintChip(h.rc, L"Insert", true);
                break;
            case HitKind::Clear:
                paintChip(h.rc, L"Clear", false);
                break;
            case HitKind::Preset: {
                const wchar_t *lab = L"?";
                if (h.index >= 0 &&
                    h.index < static_cast<int>(sizeof(kPresets) / sizeof(kPresets[0]))) {
                    lab = kPresets[h.index].label;
                }
                paintChip(h.rc, lab, false);
                break;
            }
            case HitKind::Consonant: {
                if (h.index < 0 || h.index >= static_cast<int>(self->consonants_.size())) break;
                const Letter &L = self->consonants_[static_cast<size_t>(h.index)];
                const bool match =
                    !self->stacker_ || ttime_stacker_matches(self->stacker_, L.key.c_str());
                ttime_panel::Color fill = match ? th.tile : th.dimmedFill;
                ttime_panel::Color border = th.controlBorder;
                ttime_panel::FillRoundRectSoft(hdc, h.rc, radius, fill, th.paper, &border);
                SetTextColor(hdc, match ? th.ink.Ref() : th.mutedText.Ref());
                RECT glyphRc = h.rc;
                glyphRc.bottom = h.rc.top + ttime_panel::ScalePx(40, self->dpi_);
                SelectObject(hdc, glyphFont);
                DrawTextW(hdc, L.example.c_str(), -1, &glyphRc,
                          DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
                SelectObject(hdc, capFont);
                SetTextColor(hdc, th.glyphCaption.Ref());
                RECT cap = h.rc;
                cap.top = h.rc.top + ttime_panel::ScalePx(40, self->dpi_);
                DrawTextW(hdc, L.label.c_str(), -1, &cap,
                          DT_CENTER | DT_TOP | DT_SINGLELINE | DT_NOPREFIX | DT_END_ELLIPSIS);
                break;
            }
            case HitKind::Vowel: {
                ttime_panel::Color border = th.controlBorder;
                ttime_panel::FillRoundRectSoft(hdc, h.rc, radius, th.tile, th.paper, &border);
                SetTextColor(hdc, th.ink.Ref());
                RECT glyphRc = h.rc;
                glyphRc.bottom = h.rc.top + ttime_panel::ScalePx(40, self->dpi_);
                SelectObject(hdc, smallGlyph);
                if (h.key.empty()) {
                    DrawTextW(hdc, L"a", -1, &glyphRc,
                              DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
                    SelectObject(hdc, capFont);
                    SetTextColor(hdc, th.glyphCaption.Ref());
                    RECT cap = h.rc;
                    cap.top = h.rc.top + ttime_panel::ScalePx(40, self->dpi_);
                    DrawTextW(hdc, L"a", -1, &cap, DT_CENTER | DT_TOP | DT_SINGLELINE | DT_NOPREFIX);
                } else if (h.index >= 0 && h.index < static_cast<int>(self->vowels_.size())) {
                    const Letter &L = self->vowels_[static_cast<size_t>(h.index)];
                    DrawTextW(hdc, L.example.c_str(), -1, &glyphRc,
                              DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
                    SelectObject(hdc, capFont);
                    SetTextColor(hdc, th.glyphCaption.Ref());
                    RECT cap = h.rc;
                    cap.top = h.rc.top + ttime_panel::ScalePx(40, self->dpi_);
                    DrawTextW(hdc, L.label.c_str(), -1, &cap,
                              DT_CENTER | DT_TOP | DT_SINGLELINE | DT_NOPREFIX | DT_END_ELLIPSIS);
                }
                break;
            }
            case HitKind::Mark: {
                if (h.index < 0 || h.index >= static_cast<int>(self->marks_.size())) break;
                const Letter &L = self->marks_[static_cast<size_t>(h.index)];
                ttime_panel::Color border = th.controlBorder;
                ttime_panel::FillRoundRectSoft(hdc, h.rc, radius, th.tile, th.paper, &border);
                SetTextColor(hdc, th.ink.Ref());
                RECT glyphRc = h.rc;
                glyphRc.bottom = h.rc.top + ttime_panel::ScalePx(40, self->dpi_);
                SelectObject(hdc, smallGlyph);
                DrawTextW(hdc, L.example.c_str(), -1, &glyphRc,
                          DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
                SelectObject(hdc, capFont);
                SetTextColor(hdc, th.glyphCaption.Ref());
                RECT cap = h.rc;
                cap.top = h.rc.top + ttime_panel::ScalePx(40, self->dpi_);
                DrawTextW(hdc, L.label.c_str(), -1, &cap,
                          DT_CENTER | DT_TOP | DT_SINGLELINE | DT_NOPREFIX | DT_END_ELLIPSIS);
                break;
            }
            default:
                break;
            }
        }

        // Compose header: illustration (aspect-fit) | large stack preview + actions.
        EnsureStackerArt();
        const int artW = ttime_panel::ScalePx(kArtColW, self->dpi_);
        const int gutter = ttime_panel::ScalePx(16, self->dpi_);
        const int previewH = ttime_panel::ScalePx(kPreviewH, self->dpi_);
        const int composeTop = headerH + ttime_panel::ScalePx(12, self->dpi_);
        if (g_stackerArt.w > 0) {
            ttime_panel::DrawImageContain(hdc, g_stackerArt, pad, composeTop, artW, previewH,
                                          th.paper);
        }
        const int prevLeft = pad + artW + gutter;
        RECT prev = {prevLeft, composeTop, rc.right - ttime_panel::ScalePx(200, self->dpi_),
                     composeTop + previewH - ttime_panel::ScalePx(32, self->dpi_)};
        HFONT previewFont =
            ttime_panel::MakeTibetanFont(ttime_panel::ScalePx(th.brutal ? 56 : 52, self->dpi_));
        SelectObject(hdc, previewFont);
        SetTextColor(hdc, th.ink.Ref());
        std::wstring previewLine = self->preview_.empty() ? L"—" : self->preview_;
        if (!self->typed_.empty()) {
            previewLine += L"  [";
            previewLine += self->typed_;
            previewLine += L"]";
        }
        DrawTextW(hdc, previewLine.c_str(), -1, &prev,
                  DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX | DT_END_ELLIPSIS);
        DeleteObject(previewFont);

        SelectObject(hdc, uiFont);
        SetTextColor(hdc, th.secondaryText.Ref());
        RECT layerRc = {prevLeft, composeTop + previewH - ttime_panel::ScalePx(28, self->dpi_),
                        rc.right - ttime_panel::ScalePx(200, self->dpi_),
                        composeTop + previewH};
        std::wstring layerText = self->layersLine_.empty() ? L"(empty)" : self->layersLine_;
        if (!self->shortest_.empty()) {
            layerText += L"  ·  ";
            layerText += self->shortest_;
        }
        DrawTextW(hdc, layerText.c_str(), -1, &layerRc,
                  DT_LEFT | DT_TOP | DT_SINGLELINE | DT_NOPREFIX | DT_END_ELLIPSIS);

        const int footerH = ttime_panel::ScalePx(kFooterH, self->dpi_);
        RECT footer = {pad, rc.bottom - footerH + ttime_panel::ScalePx(12, self->dpi_),
                       rc.right - pad, rc.bottom - ttime_panel::ScalePx(14, self->dpi_)};
        HFONT hintF = ttime_panel::MakeUiFont(ttime_panel::ScalePx(13, self->dpi_), false);
        SelectObject(hdc, hintF);
        SetTextColor(hdc, th.mutedText.Ref());
        DrawTextW(hdc, self->hint_.c_str(), -1, &footer,
                  DT_LEFT | DT_WORDBREAK | DT_NOPREFIX | DT_END_ELLIPSIS);
        DeleteObject(hintF);

        HPEN borderPen = CreatePen(PS_SOLID, th.brutal ? 1 : 2, th.panelBorder.Ref());
        HGDIOBJ oldP = SelectObject(hdc, borderPen);
        HGDIOBJ oldB = SelectObject(hdc, GetStockObject(NULL_BRUSH));
        Rectangle(hdc, 0, 0, rc.right, rc.bottom);
        SelectObject(hdc, oldB);
        SelectObject(hdc, oldP);
        DeleteObject(borderPen);

        DeleteObject(glyphFont);
        DeleteObject(smallGlyph);
        DeleteObject(capFont);
        SelectObject(hdc, old);
        DeleteObject(uiFont);
        EndPaint(hwnd, &ps);
        return 0;
    }
    case WM_LBUTTONDOWN: {
        const int x = GET_X_LPARAM(lParam);
        const int y = GET_Y_LPARAM(lParam);
        RECT crc = {};
        GetClientRect(hwnd, &crc);
        const int headerHit =
            ttime_panel::HitHeader(x, y, crc.right, self->dpi_, ttime_panel::PanelTab::Stacker);
        if (headerHit == ttime_panel::kHitClose) {
            self->Hide();
            return 0;
        }
        if (headerHit >= 0 && headerHit < ttime_panel::kTabCount) {
            if (self->onSelectTab_)
                self->onSelectTab_(ttime_panel::TabFromIndex(headerHit), self->onSelectTabUser_);
            return 0;
        }
        if (headerHit == ttime_panel::kHitDrag) {
            ttime_panel::DragBegin(&self->drag_, hwnd);
            return 0;
        }
        const Hit *hit = self->HitAt(x, y);
        if (!hit || !self->stacker_) {
            ttime_panel::DragBegin(&self->drag_, hwnd);
            return 0;
        }
        switch (hit->kind) {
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
    case WM_MOUSEMOVE:
        if (self->drag_.active) {
            ttime_panel::DragUpdate(&self->drag_, hwnd);
            return 0;
        }
        break;
    case WM_LBUTTONUP:
        if (self->drag_.active) {
            ttime_panel::DragEnd(&self->drag_, hwnd);
            return 0;
        }
        break;
    case WM_CAPTURECHANGED:
        if (self->drag_.active && reinterpret_cast<HWND>(lParam) != hwnd) self->drag_.active = false;
        return 0;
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
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}
