/* Fcitx5 shell for T-Time: composition, candidates, and IPC to ttime-ui. */
#ifndef TTIME_FCITX5_ENGINE_H
#define TTIME_FCITX5_ENGINE_H

#include <fcitx-utils/event.h>
#include <fcitx/addonfactory.h>
#include <fcitx/addoninstance.h>
#include <fcitx/addonmanager.h>
#include <fcitx/candidatelist.h>
#include <fcitx/inputcontextproperty.h>
#include <fcitx/inputmethodengine.h>
#include <fcitx/instance.h>

#include "composer_host.h"
#include "ui_bridge.h"
#include "ui_ipc.h"

#include <cstdint>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

namespace ttime {

enum class LookupKind { None = 0, Accent, Suggestion };

class TTimeEngine;

class TTimeState : public fcitx::InputContextProperty {
public:
    explicit TTimeState(TTimeEngine *engine, fcitx::InputContext *ic);
    ~TTimeState() override;

    ComposerHost host{};
    TTimeEngine *engine = nullptr;
    fcitx::InputContext *ic = nullptr;
    std::string ctxId;
    bool composing = false;
    /* activate() ran before the IC had focus, so the toolbar was not shown; show it
     * when the focus arrives (issue #62). */
    bool toolbarPending = false;
    LookupKind lookupKind = LookupKind::None;
    int caretX = 0;
    int caretY = 0;
    int caretH = 20;
    /* Last mode pushed to the helper (avoid sync_mode on every key). */
    bool modeSynced = false;
    bool lastLatin = false;
    bool lastLocked = false;
    /* Symbols/Stacker text from the helper; commit once the IC has settled focus. */
    std::string pendingInsert;
    int64_t pendingInsertAtUs = 0;
    int pendingInsertResetDeferrals = 0;
    /* Last valid surrounding text seen while this IC was focused. Wayland's
     * libwaylandim invalidates ic->surroundingText() immediately on deactivate,
     * which otherwise loses the selection when opening Dictionary from a panel
     * tab or after focus briefly leaves the document. */
    bool hasCachedSurrounding = false;
    std::string cachedSurroundingText;
    unsigned int cachedSurroundingCursor = 0;
    unsigned int cachedSurroundingAnchor = 0;
};

class TTimeEngine : public fcitx::InputMethodEngineV2 {
public:
    explicit TTimeEngine(fcitx::Instance *instance);
    ~TTimeEngine() override;

    void keyEvent(const fcitx::InputMethodEntry &entry, fcitx::KeyEvent &keyEvent) override;
    void activate(const fcitx::InputMethodEntry &entry, fcitx::InputContextEvent &event) override;
    void deactivate(const fcitx::InputMethodEntry &entry, fcitx::InputContextEvent &event) override;
    void reset(const fcitx::InputMethodEntry &entry, fcitx::InputContextEvent &event) override;

    void chooseCandidate(fcitx::InputContext *ic, LookupKind kind, int index);
    void onUiMessage(TTimeUiMsg *msg);
    void uiDropCtx(TTimeState *state);
    void registerState(TTimeState *state);
    void unregisterState(TTimeState *state);

    TTimeState *stateForCtx(const char *ctx);

private:
    void applyOutcome(fcitx::InputContext *ic, TTimeState *state, const ttime_outcome *out);
    void clearPreedit(fcitx::InputContext *ic, TTimeState *state);
    void setPreedit(fcitx::InputContext *ic, TTimeState *state, const char *utf8);
    void commitPending(fcitx::InputContext *ic, TTimeState *state);
    void syncCanReplace(fcitx::InputContext *ic, TTimeState *state);
    void syncCaret(TTimeState *state);
    void hideLookup(fcitx::InputContext *ic, TTimeState *state);
    void refreshLookup(fcitx::InputContext *ic, TTimeState *state);
    void showLookup(fcitx::InputContext *ic, TTimeState *state, LookupKind kind,
                    const std::vector<std::string> &items, int selected);
    void uiShowToolbar(TTimeState *state);
    void uiSyncMode(TTimeState *state);
    void uiToggleSymbols(TTimeState *state);
    void uiToggleStacker(TTimeState *state);
    void uiToggleDictionary(TTimeState *state);
    void uiToggleLastTab(TTimeState *state);
    void addDictionaryContext(TTimeUiMsg *msg, TTimeState *state);
    void convertSelectionInPlace(TTimeState *state);
    void uiOpenConvert(TTimeState *state, const char *seed);
    void uiForwardKey(uint32_t keyval, uint32_t keycode, uint32_t modifiers);
    void uiHideAll();
    void uiFocusOut();
    void uiFocusIn(TTimeState *state);
    void clearPendingInsert(TTimeState *state);
    void cancelPendingInsertTimer(const TTimeState *state = nullptr);
    void schedulePendingInsertFlush(TTimeState *state);
    void flushPendingInsertNow(TTimeState *state);
    void onPendingInsertTimer();
    void cacheSurroundingText(fcitx::InputContext *ic, TTimeState *state);
    void cancelPendingRelease();
    void flushPendingRelease();
    void schedulePendingRelease(fcitx::InputContext *ic, uint32_t keyval, uint32_t keycode,
                                uint32_t modifiers);
    void processKeyNow(fcitx::InputContext *ic, uint32_t keyval, uint32_t keycode,
                       uint32_t modifiers, fcitx::KeyEvent *keyEvent);

    fcitx::Instance *instance_;
    std::unique_ptr<UiBridge> ui_;
    fcitx::FactoryFor<TTimeState> factory_;
    std::unique_ptr<fcitx::HandlerTableEntry<fcitx::EventHandler>> surroundingEvent_;
    std::unique_ptr<fcitx::HandlerTableEntry<fcitx::EventHandler>> focusInEvent_;
    std::unique_ptr<fcitx::EventSourceTime> pendingInsertTimer_;
    std::string pendingInsertCtx_;
    /* Qt/X11 (and some other X11 clients) emit release/press/release for a held
     * key. Defer a plain key's release briefly so a following press of the same
     * key can cancel it (IBus parity; opens accents on long-press). */
    std::unique_ptr<fcitx::EventSourceTime> pendingReleaseTimer_;
    fcitx::InputContext *pendingReleaseIc_ = nullptr;
    uint32_t pendingReleaseKeyval_ = 0;
    uint32_t pendingReleaseKeycode_ = 0;
    uint32_t pendingReleaseModifiers_ = 0;
    std::unordered_map<std::string, TTimeState *> statesByCtx_;
    bool panelOpen_ = false;
    /* Read at focus-in, never per key (it is a file read). */
    bool showToolbar_ = true;
};

class TTimeCandidateWord : public fcitx::CandidateWord {
public:
    TTimeCandidateWord(TTimeEngine *engine, LookupKind kind, int index, std::string text);
    void select(fcitx::InputContext *inputContext) const override;

private:
    TTimeEngine *engine_;
    LookupKind kind_;
    int index_;
};

class TTimeEngineFactory : public fcitx::AddonFactory {
public:
    fcitx::AddonInstance *create(fcitx::AddonManager *manager) override;
};

}  // namespace ttime

#endif
