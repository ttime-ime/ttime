/* Client side of the ttime-ui helper socket, driven by the fcitx5 event loop. */
#ifndef TTIME_FCITX5_UI_BRIDGE_H
#define TTIME_FCITX5_UI_BRIDGE_H

#include <fcitx-utils/event.h>
#include <fcitx/instance.h>

#include "ui_ipc.h"

#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace ttime {

class UiBridge {
public:
    using Handler = std::function<void(TTimeUiMsg *)>;

    explicit UiBridge(fcitx::Instance *instance);
    ~UiBridge();

    /* Ensure the helper is running and connected. Safe to call often; uses
     * exponential backoff when spawn/connect fails so typing is not stalled. */
    bool ensure();

    void send(TTimeUiMsg *msg); /* takes ownership */
    void setHandler(Handler handler);
    /* Called when an established connection drops (helper exit, crash, write failure). */
    void setDisconnectHandler(std::function<void()> handler) { onDisconnect_ = std::move(handler); }

    bool connected() const { return fd_ >= 0; }

private:
    bool spawnHelper();
    bool connectSocket();
    void armReader();
    void onReadable();
    void markDead();      /* disable IO source, close fd; free the source later */
    void retireIoEvent(); /* move the source aside; freed outside any callback */

    fcitx::Instance *instance_;
    Handler handler_;
    int fd_ = -1;
    std::string readBuf_;
    std::unique_ptr<fcitx::EventSourceIO> ioEvent_;
    /* Sources that may still be running their callback; freed by a deferred event. */
    std::vector<std::unique_ptr<fcitx::EventSourceIO>> retired_;
    std::unique_ptr<fcitx::EventSource> deferReset_;
    bool pendingIoReset_ = false;
    std::function<void()> onDisconnect_;
    int64_t nextSpawnAttemptMs_ = 0;
    int64_t spawnBackoffMs_ = 250;
};

}  // namespace ttime

#endif
