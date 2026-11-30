/* Fcitx5 composer-only shell for T-Time (EWTS + Shift mode). Floating UI is
 * shared via linux/common/host.h but not wired here yet. */
#ifndef TTIME_FCITX5_ENGINE_H
#define TTIME_FCITX5_ENGINE_H

#include <fcitx/addonfactory.h>
#include <fcitx/addoninstance.h>
#include <fcitx/addonmanager.h>
#include <fcitx/inputcontextproperty.h>
#include <fcitx/inputmethodengine.h>
#include <fcitx/instance.h>

#include "composer_host.h"

namespace ttime {

class TTimeState : public fcitx::InputContextProperty {
public:
    TTimeState();
    ~TTimeState() override;

    ComposerHost host{};
    bool composing = false;
};

class TTimeEngine : public fcitx::InputMethodEngineV2 {
public:
    explicit TTimeEngine(fcitx::Instance *instance);

    void keyEvent(const fcitx::InputMethodEntry &entry, fcitx::KeyEvent &keyEvent) override;
    void activate(const fcitx::InputMethodEntry &entry, fcitx::InputContextEvent &event) override;
    void deactivate(const fcitx::InputMethodEntry &entry, fcitx::InputContextEvent &event) override;
    void reset(const fcitx::InputMethodEntry &entry, fcitx::InputContextEvent &event) override;

private:
    void applyOutcome(fcitx::InputContext *ic, TTimeState *state, const ttime_outcome *out);
    void clearPreedit(fcitx::InputContext *ic, TTimeState *state);
    void setPreedit(fcitx::InputContext *ic, TTimeState *state, const char *utf8);
    void commitPending(fcitx::InputContext *ic, TTimeState *state);
    void syncCanReplace(fcitx::InputContext *ic, TTimeState *state);

    fcitx::Instance *instance_;
    fcitx::FactoryFor<TTimeState> factory_{[](fcitx::InputContext &) { return new TTimeState; }};
};

class TTimeEngineFactory : public fcitx::AddonFactory {
public:
    fcitx::AddonInstance *create(fcitx::AddonManager *manager) override;
};

}  // namespace ttime

#endif
