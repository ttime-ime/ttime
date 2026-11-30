#include "ttime_engine.h"

#include "keynorm.h"
#include "lexicon_host.h"

#include <fcitx-utils/key.h>
#include <fcitx-utils/keysym.h>
#include <fcitx-utils/log.h>
#include <fcitx-utils/utf8.h>
#include <fcitx/inputcontext.h>
#include <fcitx/inputpanel.h>
#include <fcitx/text.h>

#include <json-glib/json-glib.h>

#include <cstring>
#include <memory>
#include <string>
#include <vector>

namespace ttime {

namespace {

constexpr int kPageSize = 9;

/* Number labels for the accent strip: the core picks a variant on its number key.
 * Suggestions get none, because a digit ends the word there. */
const fcitx::KeyList &accentKeys() {
    static const fcitx::KeyList keys{
        fcitx::Key(FcitxKey_1), fcitx::Key(FcitxKey_2), fcitx::Key(FcitxKey_3),
        fcitx::Key(FcitxKey_4), fcitx::Key(FcitxKey_5), fcitx::Key(FcitxKey_6),
        fcitx::Key(FcitxKey_7), fcitx::Key(FcitxKey_8), fcitx::Key(FcitxKey_9)};
    return keys;
}

uint32_t mapModifiers(const fcitx::KeyEvent &keyEvent) {
    uint32_t mods = 0;
    if (keyEvent.isRelease()) {
        mods |= TTIME_MOD_RELEASE;
    }
    const auto states = keyEvent.rawKey().states();
    if (states.test(fcitx::KeyState::Shift)) {
        mods |= TTIME_MOD_SHIFT;
    }
    if (states.test(fcitx::KeyState::Ctrl)) {
        mods |= TTIME_MOD_CONTROL;
    }
    if (states.test(fcitx::KeyState::Alt)) {
        mods |= TTIME_MOD_MOD1;
    }
    if (states.test(fcitx::KeyState::Super)) {
        mods |= TTIME_MOD_SUPER;
    }
    if (states.test(fcitx::KeyState::Meta)) {
        mods |= TTIME_MOD_META;
    }
    return mods;
}

/* Prefer the raw keysym so Shift_L / Shift_R and ASCII letters stay distinct
 * from fcitx's normalized Key (which strips Shift from letter presses). */
uint32_t mapKeyval(const fcitx::KeyEvent &keyEvent) {
    return static_cast<uint32_t>(keyEvent.rawKey().sym());
}

bool parseStringArray(JsonObject *obj, const char *key, std::vector<std::string> *out) {
    out->clear();
    if (!json_object_has_member(obj, key)) {
        return false;
    }
    JsonArray *arr = json_object_get_array_member(obj, key);
    if (!arr) {
        return false;
    }
    const guint n = json_array_get_length(arr);
    if (n == 0) {
        return false;
    }
    out->reserve(n);
    for (guint i = 0; i < n; i++) {
        const char *s = json_array_get_string_element(arr, i);
        out->emplace_back(s ? s : "");
    }
    return true;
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

TTimeState::TTimeState() { composer_host_init(&host); }

TTimeState::~TTimeState() { composer_host_destroy(&host); }

TTimeEngine::TTimeEngine(fcitx::Instance *instance) : instance_(instance) {
    lexicon_host_ensure_loading();
    instance_->inputContextManager().registerProperty("ttimeState", &factory_);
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
    /* fcitx::Text cursors are byte offsets (IBus counts characters). */
    preedit.setCursor(static_cast<int>(std::strlen(utf8)));
    ic->inputPanel().setClientPreedit(preedit);
    ic->updatePreedit();
    ic->updateUserInterface(fcitx::UserInterfaceComponent::InputPanel);
    state->composing = true;
}

void TTimeEngine::applyOutcome(fcitx::InputContext *ic, TTimeState *state,
                               const ttime_outcome *out) {
    if (!out) {
        return;
    }

    if (out->insert && out->insert[0]) {
        clearPreedit(ic, state);
        if (out->replacing && out->replacing[0]) {
            const auto n = static_cast<unsigned int>(fcitx::utf8::length(out->replacing));
            if (n > 0) {
                ic->deleteSurroundingText(-static_cast<int>(n), static_cast<unsigned int>(n));
            }
        }
        ic->commitString(out->insert);
    }

    if (out->marked && out->marked[0]) {
        setPreedit(ic, state, out->marked);
    } else if (out->handled || (out->insert && out->insert[0])) {
        if (state->composing) {
            clearPreedit(ic, state);
        }
    }
}

void TTimeEngine::commitPending(fcitx::InputContext *ic, TTimeState *state) {
    char *pending = composer_host_commit_all(&state->host);
    hideLookup(ic, state);
    clearPreedit(ic, state);
    if (pending && pending[0]) {
        ic->commitString(pending);
    }
    ttime_string_free(pending);
}

void TTimeEngine::syncCanReplace(fcitx::InputContext *ic, TTimeState *state) {
    const bool can = ic->capabilityFlags().test(fcitx::CapabilityFlag::SurroundingText);
    composer_host_set_can_replace(&state->host, can);
}

void TTimeEngine::hideLookup(fcitx::InputContext *ic, TTimeState *state) {
    if (state->lookupKind == LookupKind::None) {
        return;
    }
    state->lookupKind = LookupKind::None;
    ic->inputPanel().setCandidateList(nullptr);
    ic->updateUserInterface(fcitx::UserInterfaceComponent::InputPanel);
}

void TTimeEngine::showLookup(fcitx::InputContext *ic, TTimeState *state, LookupKind kind,
                             const std::vector<std::string> &items, int selected) {
    auto list = std::make_unique<fcitx::CommonCandidateList>();
    const bool accent = kind == LookupKind::Accent;
    if (accent) {
        list->setSelectionKey(accentKeys());
    } else {
        list->setSelectionKey(fcitx::KeyList{});
    }
    list->setPageSize(kPageSize);
    list->setLayoutHint(accent ? fcitx::CandidateLayoutHint::Horizontal
                               : fcitx::CandidateLayoutHint::Vertical);
    list->setCursorPositionAfterPaging(fcitx::CursorPositionAfterPaging::ResetToFirst);
    for (int i = 0; i < static_cast<int>(items.size()); i++) {
        list->append<TTimeCandidateWord>(this, kind, i, items[i]);
    }
    /* -1: accents open with no highlight until arrows / Tab move onto one. */
    list->setGlobalCursorIndex(selected);
    state->lookupKind = kind;
    ic->inputPanel().setCandidateList(std::move(list));
    ic->updateUserInterface(fcitx::UserInterfaceComponent::InputPanel);
}

void TTimeEngine::refreshLookup(fcitx::InputContext *ic, TTimeState *state) {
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
        if (selected >= static_cast<int>(items.size())) {
            selected = -1;
        }
        if (items.empty()) {
            hideLookup(ic, state);
        } else {
            showLookup(ic, state, LookupKind::Accent, items, selected);
        }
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
            if (selected < 0 || selected >= static_cast<int>(items.size())) {
                selected = 0;
            }
        }
    }
    g_object_unref(parser);
    ttime_string_free(sug);
    if (items.empty()) {
        hideLookup(ic, state);
    } else {
        showLookup(ic, state, LookupKind::Suggestion, items, selected);
    }
}

void TTimeEngine::chooseCandidate(fcitx::InputContext *ic, LookupKind kind, int index) {
    auto *state = ic->propertyFor(&factory_);
    ttime_outcome out = {};
    if (kind == LookupKind::Accent) {
        out = composer_host_choose_accent(&state->host, index);
    } else if (kind == LookupKind::Suggestion) {
        out = composer_host_choose_suggestion(&state->host, index);
    } else {
        return;
    }
    applyOutcome(ic, state, &out);
    ttime_outcome_free(&out);
    refreshLookup(ic, state);
}

void TTimeEngine::activate(const fcitx::InputMethodEntry & /*entry*/,
                           fcitx::InputContextEvent &event) {
    auto *ic = event.inputContext();
    auto *state = ic->propertyFor(&factory_);
    syncCanReplace(ic, state);
    composer_host_on_activate(&state->host);
    state->composing = false;
    hideLookup(ic, state);
    clearPreedit(ic, state);
}

void TTimeEngine::deactivate(const fcitx::InputMethodEntry & /*entry*/,
                             fcitx::InputContextEvent &event) {
    auto *ic = event.inputContext();
    auto *state = ic->propertyFor(&factory_);
    commitPending(ic, state);
}

void TTimeEngine::reset(const fcitx::InputMethodEntry & /*entry*/,
                        fcitx::InputContextEvent &event) {
    auto *ic = event.inputContext();
    auto *state = ic->propertyFor(&factory_);
    commitPending(ic, state);
    composer_host_reset(&state->host);
}

void TTimeEngine::keyEvent(const fcitx::InputMethodEntry & /*entry*/, fcitx::KeyEvent &keyEvent) {
    auto *ic = keyEvent.inputContext();
    auto *state = ic->propertyFor(&factory_);

    syncCanReplace(ic, state);

    if (state->host.debug_keys) {
        FCITX_INFO() << "T-Time key: " << keyEvent.rawKey() << " release=" << keyEvent.isRelease();
    }

    const uint32_t keyval = mapKeyval(keyEvent);
    const uint32_t modifiers = mapModifiers(keyEvent);

    ttime_outcome out = {};
    const bool handled = composer_host_handle_key(&state->host, keyval, modifiers, &out);

    const bool has_insert = out.insert && out.insert[0];
    const bool has_marked = out.marked && out.marked[0];
    if (handled || has_insert || has_marked || (out.handled && state->composing)) {
        applyOutcome(ic, state, &out);
    }
    ttime_outcome_free(&out);

    /* Symbols toggle is ignored until floating UI is wired. */
    (void)composer_host_take_symbols_toggle(&state->host);

    refreshLookup(ic, state);

    if (handled) {
        keyEvent.filterAndAccept();
    }
}

fcitx::AddonInstance *TTimeEngineFactory::create(fcitx::AddonManager *manager) {
    return new TTimeEngine(manager->instance());
}

}  // namespace ttime

FCITX_ADDON_FACTORY_V2(ttime, ttime::TTimeEngineFactory);
