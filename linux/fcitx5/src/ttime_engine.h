/* Fcitx5 shell for T-Time: EWTS composition, Shift mode, and candidate UI for
 * Latin accents / Sanskrit suggestions. Floating GTK UI is not wired yet. */
#ifndef TTIME_FCITX5_ENGINE_H
#define TTIME_FCITX5_ENGINE_H

#include <fcitx/addonfactory.h>
#include <fcitx/addoninstance.h>
#include <fcitx/addonmanager.h>
#include <fcitx/candidatelist.h>
#include <fcitx/inputcontextproperty.h>
#include <fcitx/inputmethodengine.h>
#include <fcitx/instance.h>

#include "composer_host.h"

#include <string>
#include <vector>

namespace ttime {

enum class LookupKind { None = 0, Accent, Suggestion };

class TTimeState : public fcitx::InputContextProperty {
public:
    TTimeState();
    ~TTimeState() override;

    ComposerHost host{};
    bool composing = false;
    LookupKind lookupKind = LookupKind::None;
};

class TTimeEngine : public fcitx::InputMethodEngineV2 {
public:
    explicit TTimeEngine(fcitx::Instance *instance);

    void keyEvent(const fcitx::InputMethodEntry &entry, fcitx::KeyEvent &keyEvent) override;
    void activate(const fcitx::InputMethodEntry &entry, fcitx::InputContextEvent &event) override;
    void deactivate(const fcitx::InputMethodEntry &entry, fcitx::InputContextEvent &event) override;
    void reset(const fcitx::InputMethodEntry &entry, fcitx::InputContextEvent &event) override;

    /* Called from CandidateWord::select (a click on a candidate). */
    void chooseCandidate(fcitx::InputContext *ic, LookupKind kind, int index);

private:
    void applyOutcome(fcitx::InputContext *ic, TTimeState *state, const ttime_outcome *out);
    void clearPreedit(fcitx::InputContext *ic, TTimeState *state);
    void setPreedit(fcitx::InputContext *ic, TTimeState *state, const char *utf8);
    void commitPending(fcitx::InputContext *ic, TTimeState *state);
    void syncCanReplace(fcitx::InputContext *ic, TTimeState *state);
    void hideLookup(fcitx::InputContext *ic, TTimeState *state);
    void refreshLookup(fcitx::InputContext *ic, TTimeState *state);
    void showLookup(fcitx::InputContext *ic, TTimeState *state, LookupKind kind,
                    const std::vector<std::string> &items, int selected);

    fcitx::Instance *instance_;
    fcitx::FactoryFor<TTimeState> factory_{[](fcitx::InputContext &) { return new TTimeState; }};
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
