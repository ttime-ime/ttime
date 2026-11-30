#include "ttime_engine.h"

#include "keynorm.h"
#include "lexicon_host.h"

#include <fcitx-utils/key.h>
#include <fcitx-utils/keysym.h>
#include <fcitx-utils/log.h>
#include <fcitx-utils/text.h>
#include <fcitx-utils/utf8.h>
#include <fcitx/inputcontext.h>
#include <fcitx/inputpanel.h>

#include <cstring>

namespace ttime {

namespace {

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

}  // namespace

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

void TTimeEngine::activate(const fcitx::InputMethodEntry & /*entry*/,
                           fcitx::InputContextEvent &event) {
    auto *ic = event.inputContext();
    auto *state = ic->propertyFor(&factory_);
    syncCanReplace(ic, state);
    composer_host_on_activate(&state->host);
    state->composing = false;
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

    /* Symbols toggle is ignored in this MVP (no floating UI yet). */
    (void)composer_host_take_symbols_toggle(&state->host);

    if (handled) {
        keyEvent.filterAndAccept();
    }
}

fcitx::AddonInstance *TTimeEngineFactory::create(fcitx::AddonManager *manager) {
    return new TTimeEngine(manager->instance());
}

}  // namespace ttime

FCITX_ADDON_FACTORY_V2(ttime, ttime::TTimeEngineFactory);
