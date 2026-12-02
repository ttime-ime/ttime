#include "ttime_engine.h"

#include "keynorm.h"
#include "lexicon_host.h"
#include "prefs.h"

#include <ttime.h>

#include <fcitx-utils/key.h>
#include <fcitx-utils/keysym.h>
#include <fcitx-utils/log.h>
#include <fcitx-utils/rect.h>
#include <fcitx-utils/utf8.h>
#include <fcitx/event.h>
#include <fcitx/inputcontext.h>
#include <fcitx/inputpanel.h>
#include <fcitx/surroundingtext.h>
#include <fcitx/text.h>

#include <json-glib/json-glib.h>

#include <algorithm>
#include <cstring>
#include <ctime>
#include <memory>
#include <sstream>
#include <string>
#include <vector>

namespace ttime {

namespace {

constexpr int kPageSize = 9;
/* Wait past Qt6's zwp_text_input_v2 enter/reset wl_display_sync callback
 * before committing panel text (otherwise QWaylandTextInputv2 discards
 * commit_string with "reset not confirmed"). */
constexpr uint64_t kPendingInsertDelayUs = 80 * 1000;
constexpr int64_t kPendingInsertMaxAgeUs = 5LL * 1000 * 1000;
constexpr int kMaxPendingInsertResetDeferrals = 4;
/* Qt on X11 reports a held key as release/press/release/press. Hold a plain
 * key's release this long so a following press of the same key can cancel it
 * (matches linux/ibus/src/engine.c). */
constexpr uint64_t kRepeatGapUs = 25 * 1000;

const fcitx::KeyList &accentKeys() {
    static const fcitx::KeyList keys{
        fcitx::Key(FcitxKey_1), fcitx::Key(FcitxKey_2), fcitx::Key(FcitxKey_3),
        fcitx::Key(FcitxKey_4), fcitx::Key(FcitxKey_5), fcitx::Key(FcitxKey_6),
        fcitx::Key(FcitxKey_7), fcitx::Key(FcitxKey_8), fcitx::Key(FcitxKey_9)};
    return keys;
}

uint32_t mapModifiers(const fcitx::KeyEvent &keyEvent) {
    uint32_t mods = 0;
    if (keyEvent.isRelease()) mods |= TTIME_MOD_RELEASE;
    const auto states = keyEvent.rawKey().states();
    if (states.test(fcitx::KeyState::Shift)) mods |= TTIME_MOD_SHIFT;
    if (states.test(fcitx::KeyState::Ctrl)) mods |= TTIME_MOD_CONTROL;
    if (states.test(fcitx::KeyState::Alt)) mods |= TTIME_MOD_MOD1;
    if (states.test(fcitx::KeyState::Super)) mods |= TTIME_MOD_SUPER;
    if (states.test(fcitx::KeyState::Meta)) mods |= TTIME_MOD_META;
    return mods;
}

uint32_t mapKeyval(const fcitx::KeyEvent &keyEvent) {
    return static_cast<uint32_t>(keyEvent.rawKey().sym());
}

bool parseStringArray(JsonObject *obj, const char *key, std::vector<std::string> *out) {
    out->clear();
    if (!json_object_has_member(obj, key)) return false;
    JsonArray *arr = json_object_get_array_member(obj, key);
    if (!arr) return false;
    const guint n = json_array_get_length(arr);
    if (n == 0) return false;
    out->reserve(n);
    for (guint i = 0; i < n; i++) {
        const char *s = json_array_get_string_element(arr, i);
        out->emplace_back(s ? s : "");
    }
    return true;
}

char *utf8Slice(const std::string &text, long from, long to) {
    const glong len = g_utf8_strlen(text.c_str(), -1);
    from = CLAMP(from, 0, len);
    to = CLAMP(to, from, len);
    const char *a = g_utf8_offset_to_pointer(text.c_str(), from);
    const char *b = g_utf8_offset_to_pointer(text.c_str(), to);
    return g_strndup(a, static_cast<gsize>(b - a));
}

/* Advance past any shared UTF-8 codepoint prefix between what is already in
 * the document (`replacing`) and what replaces it (`insert`), so prefix
 * completions like "ann" -> "annāda" only commit "āda" without deleting. */
void trimCommonUtf8Prefix(const char *&replacing, const char *&insert) {
    while (*replacing && *insert) {
        const char *rn = g_utf8_next_char(replacing);
        const char *in = g_utf8_next_char(insert);
        const auto rl = static_cast<size_t>(rn - replacing);
        const auto il = static_cast<size_t>(in - insert);
        if (rl != il || std::memcmp(replacing, insert, rl) != 0) break;
        replacing = rn;
        insert = in;
    }
}

/* WaylandIMInputContextV1 silently drops deleteSurroundingText() when
 * surroundingText is invalid or cursor < n (e.g. Firefox GTK3 im-wayland,
 * which does not push surrounding text during plain ASCII typing). Confirm
 * that the cached surrounding text actually ends with `needle` at the caret
 * before relying on deleteSurroundingText(). */
bool surroundingEndsWith(fcitx::InputContext *ic, const char *needle, unsigned int n) {
    if (!ic || !needle || n == 0) return false;
    if (!ic->capabilityFlags().test(fcitx::CapabilityFlag::SurroundingText)) return false;
    const auto &st = ic->surroundingText();
    if (!st.isValid()) return false;
    const unsigned int cursor = st.cursor();
    if (cursor < n) return false;
    const std::string &text = st.text();
    if (fcitx::utf8::length(text) < cursor) return false;
    char *tail = utf8Slice(text, static_cast<long>(cursor - n), static_cast<long>(cursor));
    const bool matches = tail && std::strcmp(tail, needle) == 0;
    g_free(tail);
    return matches;
}

std::string uuidToHex(const fcitx::ICUUID &uuid) {
    static const char *kHex = "0123456789abcdef";
    std::string out;
    out.resize(uuid.size() * 2);
    for (size_t i = 0; i < uuid.size(); i++) {
        out[i * 2] = kHex[(uuid[i] >> 4) & 0xf];
        out[i * 2 + 1] = kHex[uuid[i] & 0xf];
    }
    return out;
}

}  // namespace

TTimeCandidateWord::TTimeCandidateWord(TTimeEngine *engine, LookupKind kind, int index,
                                       std::string text)
    : engine_(engine), kind_(kind), index_(index) {
    setText(fcitx::Text(std::move(text)));
}

void TTimeCandidateWord::select(fcitx::InputContext *inputContext) const {
    engine_->chooseCandidate(inputContext, kind_, index_);
}

TTimeState::TTimeState(TTimeEngine *eng, fcitx::InputContext *inputContext)
    : engine(eng), ic(inputContext), ctxId(uuidToHex(inputContext->uuid())) {
    composer_host_init(&host);
    if (engine) engine->registerState(this);
}

TTimeState::~TTimeState() {
    if (engine) {
        engine->unregisterState(this);
        engine->uiDropCtx(this);
        engine = nullptr;
    }
    composer_host_destroy(&host);
}

TTimeEngine::TTimeEngine(fcitx::Instance *instance)
    : instance_(instance),
      ui_(std::make_unique<UiBridge>(instance)),
      factory_([this](fcitx::InputContext &ic) { return new TTimeState(this, &ic); }) {
    lexicon_host_ensure_loading();
    ui_->setHandler([this](TTimeUiMsg *msg) { onUiMessage(msg); });
    /* A helper that goes away with a panel open must not leave the keyboard captured. */
    ui_->setDisconnectHandler([this] { panelOpen_ = false; });
    instance_->inputContextManager().registerProperty("ttimeState", &factory_);
    surroundingEvent_ =
        instance_->watchEvent(fcitx::EventType::InputContextSurroundingTextUpdated,
                              fcitx::EventWatcherPhase::Default, [this](fcitx::Event &event) {
                                  auto &icEvent = static_cast<fcitx::InputContextEvent &>(event);
                                  auto *ic = icEvent.inputContext();
                                  if (!ic) return;
                                  /* This fires for every IC. Touching the property creates a
                                   * TTimeState (and later a drop_ctx that can spawn ttime-ui), so
                                   * skip ICs that are not using T-Time. */
                                  if (instance_->inputMethodEngine(ic) != this) return;
                                  auto *state = ic->propertyFor(&factory_);
                                  if (state) cacheSurroundingText(ic, state);
                              });
    /* activate() shows the toolbar only for a focused IC. If it ran first, show the
     * toolbar when the focus arrives. Only ICs flagged by activate() are touched. */
    focusInEvent_ =
        instance_->watchEvent(fcitx::EventType::InputContextFocusIn,
                              fcitx::EventWatcherPhase::Default, [this](fcitx::Event &event) {
                                  auto &icEvent = static_cast<fcitx::InputContextEvent &>(event);
                                  auto *ic = icEvent.inputContext();
                                  if (!ic || instance_->inputMethodEngine(ic) != this) return;
                                  auto *state = ic->propertyFor(&factory_);
                                  if (!state || !state->toolbarPending) return;
                                  state->toolbarPending = false;
                                  uiFocusIn(state);
                                  uiShowToolbar(state);
                              });
}

TTimeEngine::~TTimeEngine() {
    focusInEvent_.reset();
    cancelPendingRelease();
    pendingReleaseTimer_.reset();
    cancelPendingInsertTimer();
    pendingInsertTimer_.reset();
    surroundingEvent_.reset();
    for (auto &entry : statesByCtx_) {
        if (entry.second) entry.second->engine = nullptr;
    }
    statesByCtx_.clear();
    ui_.reset();
}

void TTimeEngine::registerState(TTimeState *state) {
    if (!state || state->ctxId.empty()) return;
    statesByCtx_[state->ctxId] = state;
}

void TTimeEngine::unregisterState(TTimeState *state) {
    if (!state) return;
    cancelPendingInsertTimer(state);
    auto it = statesByCtx_.find(state->ctxId);
    if (it != statesByCtx_.end() && it->second == state) statesByCtx_.erase(it);
}

TTimeState *TTimeEngine::stateForCtx(const char *ctx) {
    if (!ctx) return nullptr;
    auto it = statesByCtx_.find(ctx);
    return it == statesByCtx_.end() ? nullptr : it->second;
}

void TTimeEngine::clearPreedit(fcitx::InputContext *ic, TTimeState *state) {
    ic->inputPanel().setClientPreedit(fcitx::Text());
    ic->updatePreedit();
    ic->updateUserInterface(fcitx::UserInterfaceComponent::InputPanel);
    state->composing = false;
}

void TTimeEngine::setPreedit(fcitx::InputContext *ic, TTimeState *state, const char *utf8) {
    if (!utf8 || !utf8[0]) {
        clearPreedit(ic, state);
        return;
    }
    fcitx::Text preedit;
    preedit.append(utf8, fcitx::TextFormatFlag::Underline);
    preedit.setCursor(static_cast<int>(std::strlen(utf8)));
    ic->inputPanel().setClientPreedit(preedit);
    ic->updatePreedit();
    ic->updateUserInterface(fcitx::UserInterfaceComponent::InputPanel);
    state->composing = true;
}

void TTimeEngine::applyOutcome(fcitx::InputContext *ic, TTimeState *state,
                               const ttime_outcome *out) {
    if (!out) return;
    if (out->insert && out->insert[0]) {
        if (state->composing) clearPreedit(ic, state);
        const char *replacing = (out->replacing && out->replacing[0]) ? out->replacing : "";
        const char *insert = out->insert;
        if (replacing[0]) {
            trimCommonUtf8Prefix(replacing, insert);
        }
        if (replacing[0]) {
            const auto n = static_cast<unsigned int>(fcitx::utf8::length(std::string(replacing)));
            if (n > 0) {
                if (surroundingEndsWith(ic, replacing, n)) {
                    ic->deleteSurroundingText(-static_cast<int>(n), n);
                } else {
                    const fcitx::Key bs(FcitxKey_BackSpace);
                    for (unsigned int i = 0; i < n; ++i) {
                        ic->forwardKey(bs, false);
                        ic->forwardKey(bs, true);
                    }
                }
            }
        }
        if (insert[0]) ic->commitString(insert);
    }
    if (out->marked && out->marked[0]) {
        setPreedit(ic, state, out->marked);
    } else if (out->handled || (out->insert && out->insert[0])) {
        if (state->composing) clearPreedit(ic, state);
    }
}

void TTimeEngine::commitPending(fcitx::InputContext *ic, TTimeState *state) {
    char *pending = composer_host_commit_all(&state->host);
    hideLookup(ic, state);
    if (state->composing) clearPreedit(ic, state);
    if (pending && pending[0]) ic->commitString(pending);
    ttime_string_free(pending);
}

void TTimeEngine::cacheSurroundingText(fcitx::InputContext *ic, TTimeState *state) {
    if (!ic || !state) return;
    /* While the IC is focused, "no surrounding text" is the app telling us the
     * text is gone (new field, capability dropped): forget the old copy. When
     * unfocused it is only Wayland invalidating on deactivate: keep the copy. */
    const bool supported = ic->capabilityFlags().test(fcitx::CapabilityFlag::SurroundingText);
    if (!supported || !ic->surroundingText().isValid()) {
        if (ic->hasFocus()) {
            state->hasCachedSurrounding = false;
            state->cachedSurroundingText.clear();
        }
        return;
    }
    const auto &st = ic->surroundingText();
    state->hasCachedSurrounding = true;
    state->cachedSurroundingText = st.text();
    state->cachedSurroundingCursor = st.cursor();
    state->cachedSurroundingAnchor = st.anchor();
}

void TTimeEngine::syncCanReplace(fcitx::InputContext *ic, TTimeState *state) {
    composer_host_set_can_replace(
        &state->host, ic->capabilityFlags().test(fcitx::CapabilityFlag::SurroundingText));
}

void TTimeEngine::syncCaret(TTimeState *state) {
    if (!state->ic) return;
    const fcitx::Rect &r = state->ic->cursorRect();
    state->caretX = r.left();
    state->caretY = r.top();
    state->caretH = r.height() > 0 ? r.height() : 20;
}

void TTimeEngine::hideLookup(fcitx::InputContext *ic, TTimeState *state) {
    if (state->lookupKind == LookupKind::None) return;
    state->lookupKind = LookupKind::None;
    ic->inputPanel().setCandidateList(nullptr);
    ic->updateUserInterface(fcitx::UserInterfaceComponent::InputPanel);
}

void TTimeEngine::showLookup(fcitx::InputContext *ic, TTimeState *state, LookupKind kind,
                             const std::vector<std::string> &items, int selected) {
    auto list = std::make_unique<fcitx::CommonCandidateList>();
    const bool accent = kind == LookupKind::Accent;
    list->setSelectionKey(accent ? accentKeys() : fcitx::KeyList{});
    list->setPageSize(kPageSize);
    list->setLayoutHint(accent ? fcitx::CandidateLayoutHint::Horizontal
                               : fcitx::CandidateLayoutHint::Vertical);
    list->setCursorPositionAfterPaging(fcitx::CursorPositionAfterPaging::ResetToFirst);
    for (int i = 0; i < static_cast<int>(items.size()); i++) {
        list->append<TTimeCandidateWord>(this, kind, i, items[i]);
    }
    /* Accents: no highlight until the user moves (IBus parity). Suggestions
     * always have a selected row. */
    if (selected >= 0) list->setGlobalCursorIndex(selected);
    state->lookupKind = kind;
    ic->inputPanel().setCandidateList(std::move(list));
    ic->updateUserInterface(fcitx::UserInterfaceComponent::InputPanel);
}

void TTimeEngine::refreshLookup(fcitx::InputContext *ic, TTimeState *state) {
    /* Panels own the keyboard; hide candidates the way IBus does. */
    if (panelOpen_) {
        hideLookup(ic, state);
        return;
    }
    std::vector<std::string> items;
    if (char *accent = composer_host_accent_json(&state->host)) {
        int selected = -1;
        JsonParser *parser = json_parser_new();
        if (json_parser_load_from_data(parser, accent, -1, nullptr)) {
            JsonObject *obj = json_node_get_object(json_parser_get_root(parser));
            if (parseStringArray(obj, "options", &items) &&
                json_object_has_member(obj, "selected") &&
                !json_object_get_null_member(obj, "selected")) {
                selected = static_cast<int>(json_object_get_int_member(obj, "selected"));
            }
        }
        g_object_unref(parser);
        ttime_string_free(accent);
        if (selected >= static_cast<int>(items.size())) selected = -1;
        if (items.empty())
            hideLookup(ic, state);
        else
            showLookup(ic, state, LookupKind::Accent, items, selected);
        return;
    }
    char *sug = composer_host_suggestion_json(&state->host);
    if (!sug) {
        hideLookup(ic, state);
        return;
    }
    int selected = 0;
    JsonParser *parser = json_parser_new();
    if (json_parser_load_from_data(parser, sug, -1, nullptr)) {
        JsonObject *obj = json_node_get_object(json_parser_get_root(parser));
        if (parseStringArray(obj, "words", &items)) {
            selected =
                static_cast<int>(json_object_get_int_member_with_default(obj, "selected", 0));
            if (selected < 0 || selected >= static_cast<int>(items.size())) selected = 0;
        }
    }
    g_object_unref(parser);
    ttime_string_free(sug);
    if (items.empty())
        hideLookup(ic, state);
    else
        showLookup(ic, state, LookupKind::Suggestion, items, selected);
}

void TTimeEngine::chooseCandidate(fcitx::InputContext *ic, LookupKind kind, int index) {
    auto *state = ic->propertyFor(&factory_);
    ttime_outcome out = {};
    if (kind == LookupKind::Accent)
        out = composer_host_choose_accent(&state->host, index);
    else if (kind == LookupKind::Suggestion)
        out = composer_host_choose_suggestion(&state->host, index);
    else
        return;
    applyOutcome(ic, state, &out);
    ttime_outcome_free(&out);
    refreshLookup(ic, state);
}

void TTimeEngine::uiShowToolbar(TTimeState *state) {
    showToolbar_ = ttime_prefs_show_toolbar();
    if (!showToolbar_) return;
    TTimeUiMsg *msg = ttime_ui_msg_new("show_toolbar");
    ttime_ui_msg_set_str(msg, "ctx", state->ctxId.c_str());
    const bool latin = composer_host_is_latin(&state->host);
    const bool locked = composer_host_is_locked();
    ttime_ui_msg_set_bool(msg, "latin", latin);
    ttime_ui_msg_set_bool(msg, "locked", locked);
    state->lastLatin = latin;
    state->lastLocked = locked;
    state->modeSynced = true;
    ui_->send(msg);
}

void TTimeEngine::uiSyncMode(TTimeState *state) {
    if (!showToolbar_) return;
    const bool latin = composer_host_is_latin(&state->host);
    const bool locked = composer_host_is_locked();
    if (state->modeSynced && state->lastLatin == latin && state->lastLocked == locked) return;
    TTimeUiMsg *msg = ttime_ui_msg_new("sync_mode");
    ttime_ui_msg_set_str(msg, "ctx", state->ctxId.c_str());
    ttime_ui_msg_set_bool(msg, "latin", latin);
    ttime_ui_msg_set_bool(msg, "locked", locked);
    state->lastLatin = latin;
    state->lastLocked = locked;
    state->modeSynced = true;
    ui_->send(msg);
}

void TTimeEngine::uiToggleSymbols(TTimeState *state) {
    syncCaret(state);
    TTimeUiMsg *msg = ttime_ui_msg_new("toggle_symbols");
    ttime_ui_msg_set_str(msg, "ctx", state->ctxId.c_str());
    ttime_ui_msg_set_int(msg, "caret_x", state->caretX);
    ttime_ui_msg_set_int(msg, "caret_y", state->caretY);
    ui_->send(msg);
}

void TTimeEngine::uiToggleStacker(TTimeState *state) {
    syncCaret(state);
    TTimeUiMsg *msg = ttime_ui_msg_new("toggle_stacker");
    ttime_ui_msg_set_str(msg, "ctx", state->ctxId.c_str());
    ttime_ui_msg_set_int(msg, "caret_x", state->caretX);
    ttime_ui_msg_set_int(msg, "caret_y", state->caretY);
    ui_->send(msg);
}

void TTimeEngine::uiToggleDictionary(TTimeState *state) {
    TTimeUiMsg *msg = ttime_ui_msg_new("toggle_dictionary");
    addDictionaryContext(msg, state);
    ui_->send(msg);
}

/* Right-Shift double tap: the helper opens whichever tab was used last, so this carries
 * what any of them needs (caret for Symbols and Stacker, the text around it for the
 * Dictionary). */
void TTimeEngine::uiToggleLastTab(TTimeState *state) {
    syncCaret(state);
    TTimeUiMsg *msg = ttime_ui_msg_new("toggle_last_tab");
    ttime_ui_msg_set_int(msg, "caret_x", state->caretX);
    ttime_ui_msg_set_int(msg, "caret_y", state->caretY);
    addDictionaryContext(msg, state);
    ui_->send(msg);
}

void TTimeEngine::addDictionaryContext(TTimeUiMsg *msg, TTimeState *state) {
    ttime_ui_msg_set_str(msg, "ctx", state->ctxId.c_str());
    const std::string *text = nullptr;
    unsigned int cursor = 0;
    unsigned int anchor = 0;
    /* Edit in place only from text the focused app reports right now. The cached
     * copy (kept across Wayland's deactivate) may be stale, and an unfocused context
     * may drop or misapply a delete: from the cache we only seed the window. */
    bool live = false;
    if (state->ic->hasFocus() &&
        state->ic->capabilityFlags().test(fcitx::CapabilityFlag::SurroundingText) &&
        state->ic->surroundingText().isValid()) {
        live = true;
        cacheSurroundingText(state->ic, state);
        const auto &st = state->ic->surroundingText();
        text = &st.text();
        cursor = st.cursor();
        anchor = st.anchor();
    } else if (state->hasCachedSurrounding) {
        text = &state->cachedSurroundingText;
        cursor = state->cachedSurroundingCursor;
        anchor = state->cachedSurroundingAnchor;
    }
    if (text && !text->empty()) {
        const long lo = static_cast<long>(std::min(cursor, anchor));
        const long hi = static_cast<long>(std::max(cursor, anchor));
        if (hi > lo) {
            char *selection = utf8Slice(*text, lo, hi);
            ttime_ui_msg_set_str(msg, "selection", selection);
            g_free(selection);
        }
        char *before = utf8Slice(*text, lo - 40, lo);
        char *after = utf8Slice(*text, hi, hi + 40);
        ttime_ui_msg_set_str(msg, "before", before);
        ttime_ui_msg_set_str(msg, "after", after);
        g_free(before);
        g_free(after);
    }
}

void TTimeEngine::uiOpenConvert(TTimeState *state, const char *seed) {
    TTimeUiMsg *msg = ttime_ui_msg_new("open_convert");
    ttime_ui_msg_set_str(msg, "ctx", state->ctxId.c_str());
    if (seed && seed[0]) ttime_ui_msg_set_str(msg, "seed", seed);
    ui_->send(msg);
}

void TTimeEngine::convertSelectionInPlace(TTimeState *state) {
    if (!state || !state->ic || !ui_) return;
    hideLookup(state->ic, state);

    /* Read the selection first: committing pending text changes the document, and
     * the surrounding text the app reported would then be stale. */
    const std::string *text = nullptr;
    unsigned int cursor = 0;
    unsigned int anchor = 0;
    /* Edit in place only from text the focused app reports right now. The cached
     * copy (kept across Wayland's deactivate) may be stale, and an unfocused context
     * may drop or misapply a delete: from the cache we only seed the window. */
    bool live = false;
    if (state->ic->hasFocus() &&
        state->ic->capabilityFlags().test(fcitx::CapabilityFlag::SurroundingText) &&
        state->ic->surroundingText().isValid()) {
        live = true;
        cacheSurroundingText(state->ic, state);
        const auto &st = state->ic->surroundingText();
        text = &st.text();
        cursor = st.cursor();
        anchor = st.anchor();
    } else if (state->hasCachedSurrounding) {
        text = &state->cachedSurroundingText;
        cursor = state->cachedSurroundingCursor;
        anchor = state->cachedSurroundingAnchor;
    }

    char *selection = nullptr;
    long lo = 0;
    long hi = 0;
    if (text && !text->empty()) {
        lo = static_cast<long>(std::min(cursor, anchor));
        hi = static_cast<long>(std::max(cursor, anchor));
        if (hi > lo) selection = utf8Slice(*text, lo, hi);
    }

    char *pending = composer_host_commit_all(&state->host);
    const bool hadPending = pending && pending[0];
    if (state->composing) clearPreedit(state->ic, state);
    if (hadPending) state->ic->commitString(pending);
    ttime_string_free(pending);

    if (!selection || !selection[0]) {
        uiOpenConvert(state, nullptr);
        g_free(selection);
        return;
    }

    /* With pending text the offsets no longer match the document either. */
    if (!live || hadPending) {
        uiOpenConvert(state, selection);
        g_free(selection);
        return;
    }

    int used = 0;
    char *converted =
        ttime_convert_directed(selection, ttime_prefs_precomposed(), /*auto*/ 0, &used);
    if (converted && converted[0]) {
        /* Flatpak on Plasma X11 has been seen to apply deleteSurroundingText
         * while dropping the following commitString (selection disappears,
         * nothing inserted). Prefer the non-destructive Converter window for
         * sandboxed clients; in-place remains for normal desktop apps. */
        const std::string &prog = state->ic->program();
        const auto frontend = state->ic->frontendName();
        const bool sandboxed = prog.find("/app/") != std::string::npos ||
                               prog.find("flatpak") != std::string::npos ||
                               frontend == "dbus";
        if (sandboxed) {
            uiOpenConvert(state, selection);
        } else {
            const long n = hi - lo;
            const int offset = static_cast<int>(lo - static_cast<long>(cursor));
            if (n > 0) {
                state->ic->deleteSurroundingText(offset, static_cast<unsigned int>(n));
            }
            state->ic->commitString(converted);
        }
    } else {
        uiOpenConvert(state, selection);
    }
    if (converted) ttime_string_free(converted);
    g_free(selection);
}

void TTimeEngine::uiForwardKey(uint32_t keyval, uint32_t keycode, uint32_t modifiers) {
    TTimeUiMsg *msg = ttime_ui_msg_new("key");
    ttime_ui_msg_set_int(msg, "keyval", static_cast<int>(keyval));
    ttime_ui_msg_set_int(msg, "keycode", static_cast<int>(keycode));
    ttime_ui_msg_set_int(msg, "modifiers", static_cast<int>(modifiers));
    ui_->send(msg);
}

void TTimeEngine::uiHideAll() {
    panelOpen_ = false;
    ui_->send(ttime_ui_msg_new("hide_all"));
}

void TTimeEngine::uiFocusOut() { ui_->send(ttime_ui_msg_new("toolbar_focus_out")); }

void TTimeEngine::uiFocusIn(TTimeState *state) {
    TTimeUiMsg *msg = ttime_ui_msg_new("focus_in");
    ttime_ui_msg_set_str(msg, "ctx", state->ctxId.c_str());
    ui_->send(msg);
}

void TTimeEngine::uiDropCtx(TTimeState *state) {
    if (!ui_ || !state || state->ctxId.empty()) return;
    TTimeUiMsg *msg = ttime_ui_msg_new("drop_ctx");
    ttime_ui_msg_set_str(msg, "ctx", state->ctxId.c_str());
    ui_->send(msg);
}

void TTimeEngine::onUiMessage(TTimeUiMsg *msg) {
    const char *op = ttime_ui_msg_op(msg);
    if (!op) return;
    if (g_strcmp0(op, "ready") == 0) return;

    if (g_strcmp0(op, "panel_visible") == 0) {
        panelOpen_ = ttime_ui_msg_get_bool(msg, "visible");
        /* Hide any open candidate strip when a panel takes over. */
        if (panelOpen_) {
            for (auto &entry : statesByCtx_) {
                TTimeState *state = entry.second;
                if (state && state->ic) hideLookup(state->ic, state);
            }
        } else if (pendingInsertCtx_.empty()) {
            for (auto &entry : statesByCtx_) {
                TTimeState *state = entry.second;
                if (state && state->ic && state->ic->hasFocus() && !state->pendingInsert.empty()) {
                    schedulePendingInsertFlush(state);
                    break;
                }
            }
        }
        return;
    }

    auto *state = stateForCtx(ttime_ui_msg_get_str(msg, "ctx"));
    if (!state || !state->ic) return;

    if (g_strcmp0(op, "set_latin") == 0) {
        ttime_outcome out =
            composer_host_set_latin(&state->host, ttime_ui_msg_get_bool(msg, "latin"));
        applyOutcome(state->ic, state, &out);
        ttime_outcome_free(&out);
        state->modeSynced = false; /* force toolbar refresh */
        uiSyncMode(state);
        refreshLookup(state->ic, state);
        return;
    }
    if (g_strcmp0(op, "toggle_lock") == 0) {
        composer_host_toggle_lock(&state->host);
        state->modeSynced = false;
        uiSyncMode(state);
        return;
    }
    if (g_strcmp0(op, "request_open_symbols") == 0) {
        hideLookup(state->ic, state);
        commitPending(state->ic, state);
        uiToggleSymbols(state);
        return;
    }
    if (g_strcmp0(op, "request_open_stacker") == 0) {
        hideLookup(state->ic, state);
        commitPending(state->ic, state);
        uiToggleStacker(state);
        return;
    }
    if (g_strcmp0(op, "request_open_dictionary") == 0) {
        hideLookup(state->ic, state);
        commitPending(state->ic, state);
        uiToggleDictionary(state);
        return;
    }
    if (g_strcmp0(op, "request_open_convert") == 0) {
        convertSelectionInPlace(state);
        return;
    }
    if (g_strcmp0(op, "insert") == 0) {
        const char *text = ttime_ui_msg_get_str(msg, "text");
        if (!text || !text[0]) return;
        /* Defer even when hasFocus() is already true: ttime-ui sends "insert"
         * right as it hides, before XWayland unmap and Wayland text-input
         * enter/reset sync round-trips finish. */
        state->pendingInsert = text;
        state->pendingInsertAtUs = g_get_monotonic_time();
        state->pendingInsertResetDeferrals = 0;
        schedulePendingInsertFlush(state);
        return;
    }
}

void TTimeEngine::clearPendingInsert(TTimeState *state) {
    if (!state) return;
    state->pendingInsert.clear();
    state->pendingInsertAtUs = 0;
    state->pendingInsertResetDeferrals = 0;
    cancelPendingInsertTimer(state);
}

void TTimeEngine::cancelPendingInsertTimer(const TTimeState *state) {
    if (state && pendingInsertCtx_ != state->ctxId) return;
    pendingInsertCtx_.clear();
    if (pendingInsertTimer_) pendingInsertTimer_->setEnabled(false);
}

void TTimeEngine::schedulePendingInsertFlush(TTimeState *state) {
    if (!state || !state->ic || state->pendingInsert.empty()) return;
    if (!state->ic->hasFocus()) return;
    if (state->pendingInsertAtUs > 0 &&
        g_get_monotonic_time() - state->pendingInsertAtUs > kPendingInsertMaxAgeUs) {
        clearPendingInsert(state);
        return;
    }
    const uint64_t targetUs = fcitx::now(CLOCK_MONOTONIC) + kPendingInsertDelayUs;
    pendingInsertCtx_ = state->ctxId;
    if (!pendingInsertTimer_) {
        pendingInsertTimer_ = instance_->eventLoop().addTimeEvent(
            CLOCK_MONOTONIC, targetUs, 1000, [this](fcitx::EventSourceTime *, uint64_t) {
                onPendingInsertTimer();
                return true;
            });
        pendingInsertTimer_->setOneShot();
    } else {
        pendingInsertTimer_->setTime(targetUs);
        pendingInsertTimer_->setOneShot();
    }
}

void TTimeEngine::onPendingInsertTimer() {
    const std::string ctx = std::move(pendingInsertCtx_);
    pendingInsertCtx_.clear();
    if (ctx.empty()) return;
    TTimeState *state = stateForCtx(ctx.c_str());
    if (!state) return;
    flushPendingInsertNow(state);
}

void TTimeEngine::flushPendingInsertNow(TTimeState *state) {
    if (!state || !state->ic || state->pendingInsert.empty()) return;
    if (!state->ic->hasFocus() || panelOpen_) return;
    if (state->pendingInsertAtUs > 0 &&
        g_get_monotonic_time() - state->pendingInsertAtUs > kPendingInsertMaxAgeUs) {
        clearPendingInsert(state);
        return;
    }
    const std::string text = std::move(state->pendingInsert);
    clearPendingInsert(state);
    state->ic->commitString(text);
}

void TTimeEngine::activate(const fcitx::InputMethodEntry &, fcitx::InputContextEvent &event) {
    auto *ic = event.inputContext();
    auto *state = ic->propertyFor(&factory_);
    syncCanReplace(ic, state);
    cacheSurroundingText(ic, state);
    composer_host_on_activate(&state->host);
    const bool wasComposing = state->composing;
    state->composing = false;
    hideLookup(ic, state);
    if (wasComposing) clearPreedit(ic, state);
    /* Panel text belongs to the field it was opened from (as in IBus): drop it
     * if a different named application got focus first. Ignore unnamed Wayland
     * fallback ICs that can briefly activate before plasma window tracking
     * identifies the returning window. */
    const bool namedApp = !ic->program().empty() && ic->program() != "ttime-ui";
    const int64_t nowUs = g_get_monotonic_time();
    constexpr int64_t kFallbackGraceUs = 2LL * 1000 * 1000;
    for (auto &entry : statesByCtx_) {
        if (entry.second == state || entry.second->pendingInsert.empty()) continue;
        if (namedApp || nowUs - entry.second->pendingInsertAtUs > kFallbackGraceUs) {
            clearPendingInsert(entry.second);
        }
    }
    if (!state->pendingInsert.empty()) {
        schedulePendingInsertFlush(state);
    }
    if (ic->hasFocus()) {
        state->toolbarPending = false;
        uiFocusIn(state);
        uiShowToolbar(state);
    } else {
        state->toolbarPending = true;
    }
}

void TTimeEngine::deactivate(const fcitx::InputMethodEntry &, fcitx::InputContextEvent &event) {
    auto *ic = event.inputContext();
    auto *state = ic->propertyFor(&factory_);
    cancelPendingRelease();
    /* Only tear down chrome when leaving T-Time, not on every field focus-out
     * (clicking a panel moves focus off the document). */
    state->toolbarPending = false;
    if (event.type() == fcitx::EventType::InputContextSwitchInputMethod) {
        clearPendingInsert(state);
        uiHideAll();
        commitPending(ic, state);
    } else {
        cancelPendingInsertTimer(state);
        hideLookup(ic, state);
        commitPending(ic, state);
        uiFocusOut();
    }
}

void TTimeEngine::reset(const fcitx::InputMethodEntry &, fcitx::InputContextEvent &event) {
    auto *ic = event.inputContext();
    auto *state = ic->propertyFor(&factory_);
    cancelPendingRelease();
    hideLookup(ic, state);
    commitPending(ic, state);
    composer_host_reset(&state->host);
    /* Do not uiFocusOut here: fcitx5 calls reset on in-field clicks / caret
     * moves, and that would hide the toolbar after the debounce. If a panel
     * insert is waiting on focus settling, push it past this reset too. */
    if (!state->pendingInsert.empty() && ic->hasFocus() &&
        state->pendingInsertResetDeferrals < kMaxPendingInsertResetDeferrals) {
        state->pendingInsertResetDeferrals++;
        schedulePendingInsertFlush(state);
    }
}

void TTimeEngine::cancelPendingRelease() {
    pendingReleaseIc_ = nullptr;
    pendingReleaseKeyval_ = 0;
    pendingReleaseKeycode_ = 0;
    pendingReleaseModifiers_ = 0;
    if (pendingReleaseTimer_) pendingReleaseTimer_->setEnabled(false);
}

void TTimeEngine::flushPendingRelease() {
    if (!pendingReleaseIc_ || !pendingReleaseKeyval_) {
        cancelPendingRelease();
        return;
    }
    auto *ic = pendingReleaseIc_;
    const uint32_t keyval = pendingReleaseKeyval_;
    const uint32_t keycode = pendingReleaseKeycode_;
    const uint32_t modifiers = pendingReleaseModifiers_;
    cancelPendingRelease();
    processKeyNow(ic, keyval, keycode, modifiers, nullptr);
}

void TTimeEngine::schedulePendingRelease(fcitx::InputContext *ic, uint32_t keyval,
                                         uint32_t keycode, uint32_t modifiers) {
    pendingReleaseIc_ = ic;
    pendingReleaseKeyval_ = keyval;
    pendingReleaseKeycode_ = keycode;
    pendingReleaseModifiers_ = modifiers;
    const uint64_t targetUs = fcitx::now(CLOCK_MONOTONIC) + kRepeatGapUs;
    if (!pendingReleaseTimer_) {
        pendingReleaseTimer_ = instance_->eventLoop().addTimeEvent(
            CLOCK_MONOTONIC, targetUs, 1000, [this](fcitx::EventSourceTime *, uint64_t) {
                flushPendingRelease();
                return true;
            });
        pendingReleaseTimer_->setOneShot();
    } else {
        pendingReleaseTimer_->setTime(targetUs);
        pendingReleaseTimer_->setOneShot();
        pendingReleaseTimer_->setEnabled(true);
    }
}

void TTimeEngine::processKeyNow(fcitx::InputContext *ic, uint32_t keyval, uint32_t keycode,
                                uint32_t modifiers, fcitx::KeyEvent *keyEvent) {
    if (!ic) return;
    auto *state = ic->propertyFor(&factory_);
    if (!state) return;
    syncCanReplace(ic, state);
    syncCaret(state);

    /* Symbols / Stacker / Dictionary own the keyboard while open. */
    if (panelOpen_) {
        if (!(modifiers & TTIME_MOD_RELEASE)) uiForwardKey(keyval, keycode, modifiers);
        if (keyEvent) keyEvent->filterAndAccept();
        return;
    }

    /* If the user starts typing in the document before the short focus-settle
     * timer expires, flush the queued panel text first so keystroke order is
     * preserved. Ignore releases and bare modifiers (e.g. Return release after
     * confirming a symbol with Enter). */
    if (!state->pendingInsert.empty() && !(modifiers & TTIME_MOD_RELEASE) &&
        !(keyEvent && keyEvent->rawKey().isModifier())) {
        flushPendingInsertNow(state);
    }

    ttime_outcome out = {};
    const bool handled = composer_host_handle_key(&state->host, keyval, keycode, modifiers, &out);
    const bool has_insert = out.insert && out.insert[0];
    const bool has_marked = out.marked && out.marked[0];
    if (handled || has_insert || has_marked || (out.handled && state->composing)) {
        applyOutcome(ic, state, &out);
    }
    ttime_outcome_free(&out);

    if (composer_host_take_symbols_toggle(&state->host)) {
        hideLookup(ic, state);
        commitPending(ic, state);
        uiToggleLastTab(state);
    }

    uiSyncMode(state);
    refreshLookup(ic, state);
    if (handled && keyEvent) keyEvent->filterAndAccept();
}

void TTimeEngine::keyEvent(const fcitx::InputMethodEntry &, fcitx::KeyEvent &keyEvent) {
    auto *ic = keyEvent.inputContext();
    auto *state = ic->propertyFor(&factory_);

    if (state->host.debug_keys) {
        FCITX_INFO() << "T-Time key: " << keyEvent.rawKey() << " release=" << keyEvent.isRelease();
    }

    const uint32_t keyval = mapKeyval(keyEvent);
    const uint32_t keycode = static_cast<uint32_t>(keyEvent.rawKey().code());
    const uint32_t modifiers = mapModifiers(keyEvent);

    /* Qt on X11: release then press for a held key. Defer plain releases. */
    if (pendingReleaseIc_) {
        if (!(modifiers & TTIME_MOD_RELEASE) && keyval == pendingReleaseKeyval_) {
            cancelPendingRelease();
        } else {
            flushPendingRelease();
        }
    }
    const bool plainRelease =
        (modifiers & TTIME_MOD_RELEASE) && keyval >= 0x20 && keyval < 0xff00 && !panelOpen_;
    if (plainRelease) {
        schedulePendingRelease(ic, keyval, keycode, modifiers);
        /* Swallow the release while an accent strip is open for this key so the
         * deferred path still owns the hold-to-pick release. */
        if (state->host.accent_hold_keyval == keyval) keyEvent.filterAndAccept();
        return;
    }

    processKeyNow(ic, keyval, keycode, modifiers, &keyEvent);
}

fcitx::AddonInstance *TTimeEngineFactory::create(fcitx::AddonManager *manager) {
    return new TTimeEngine(manager->instance());
}

}  // namespace ttime

FCITX_ADDON_FACTORY(ttime::TTimeEngineFactory);
