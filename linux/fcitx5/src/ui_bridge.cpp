#include "ui_bridge.h"

#include <fcitx-utils/event.h>
#include <fcitx-utils/log.h>
#include <fcitx/instance.h>

#include <glib.h>

#include <algorithm>
#include <cerrno>
#include <cstring>
#include <fcntl.h>
#include <string>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>

namespace ttime {

namespace {

constexpr int kWriteEagainLimit = 50; /* ~50 ms of 1 ms sleeps */
constexpr int64_t kMaxSpawnBackoffMs = 8000;
constexpr int kPostSpawnPolls = 5;
constexpr int kPostSpawnSleepUs = 20 * 1000;

std::string findHelperPath() {
    const char *env = getenv("TTIME_UI_PATH");
    if (env && env[0] && g_file_test(env, G_FILE_TEST_IS_EXECUTABLE)) {
        return env;
    }
    char *local = g_build_filename(g_get_home_dir(), ".local", "libexec", "ttime-ui", NULL);
    const char *cands[] = {
        local,
        "/usr/libexec/ttime-ui",
        "/usr/local/libexec/ttime-ui",
        nullptr,
    };
    std::string found = "ttime-ui"; /* PATH fallback for g_spawn SEARCH_PATH */
    for (int i = 0; cands[i]; i++) {
        if (g_file_test(cands[i], G_FILE_TEST_IS_EXECUTABLE)) {
            found = cands[i];
            break;
        }
    }
    g_free(local);
    return found;
}

int64_t nowMs() { return g_get_monotonic_time() / 1000; }

}  // namespace

UiBridge::UiBridge(fcitx::Instance *instance) : instance_(instance) {}

UiBridge::~UiBridge() {
    deferReset_.reset();
    retired_.clear();
    ioEvent_.reset();
    if (fd_ >= 0) {
        close(fd_);
        fd_ = -1;
    }
}

void UiBridge::setHandler(Handler handler) { handler_ = std::move(handler); }

bool UiBridge::spawnHelper() {
    const std::string path = findHelperPath();
    gchar *argv[] = {const_cast<char *>(path.c_str()), nullptr};
    GError *err = NULL;
    /* Let GLib double-fork and reap. fcitx5 has no GLib main loop, so a
     * G_SPAWN_DO_NOT_REAP_CHILD + g_child_watch_add watch would never fire. */
    if (!g_spawn_async(nullptr, argv, nullptr,
                       static_cast<GSpawnFlags>(G_SPAWN_SEARCH_PATH | G_SPAWN_CLOEXEC_PIPES),
                       nullptr, nullptr, nullptr, &err)) {
        FCITX_ERROR() << "T-Time: could not start ttime-ui (" << path
                      << "): " << (err ? err->message : "?");
        g_clear_error(&err);
        return false;
    }
    return true;
}

bool UiBridge::connectSocket() {
    char *path = ttime_ui_socket_path();
    if (!path) return false;
    int fd = socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0);
    if (fd < 0) {
        g_free(path);
        return false;
    }
    sockaddr_un addr{};
    addr.sun_family = AF_UNIX;
    if (strlen(path) >= sizeof(addr.sun_path)) {
        close(fd);
        g_free(path);
        return false;
    }
    strncpy(addr.sun_path, path, sizeof(addr.sun_path) - 1);
    g_free(path);
    if (connect(fd, reinterpret_cast<sockaddr *>(&addr), sizeof(addr)) != 0) {
        close(fd);
        return false;
    }
    int flags = fcntl(fd, F_GETFL, 0);
    if (flags >= 0) fcntl(fd, F_SETFL, flags | O_NONBLOCK);
    readBuf_.clear();
    fd_ = fd;
    return true;
}

void UiBridge::retireIoEvent() {
    if (!ioEvent_) return;
    ioEvent_->setEnabled(false);
    retired_.push_back(std::move(ioEvent_));
    if (pendingIoReset_ || !instance_) {
        if (!instance_) retired_.clear();
        return;
    }
    pendingIoReset_ = true;
    deferReset_ = instance_->eventLoop().addDeferEvent([this](fcitx::EventSource *) {
        pendingIoReset_ = false;
        retired_.clear();
        return false;
    });
}

void UiBridge::markDead() {
    const bool wasConnected = fd_ >= 0;
    retireIoEvent();
    if (fd_ >= 0) {
        close(fd_);
        fd_ = -1;
    }
    readBuf_.clear();
    if (wasConnected && onDisconnect_) onDisconnect_();
}

bool UiBridge::ensure() {
    if (fd_ >= 0) return true;

    /* No usable runtime dir: the helper would refuse to start too. */
    char *probe = ttime_ui_socket_path();
    if (!probe) return false;
    g_free(probe);

    /* Cheap: try an already-running helper first (including one we spawned
     * earlier that was still finishing gtk_init when the first poll timed out). */
    if (connectSocket()) {
        armReader();
        spawnBackoffMs_ = 250;
        return true;
    }

    const int64_t now = nowMs();
    if (now < nextSpawnAttemptMs_) return false;
    nextSpawnAttemptMs_ = now + spawnBackoffMs_;
    spawnBackoffMs_ = std::min(spawnBackoffMs_ * 2, kMaxSpawnBackoffMs);

    if (!spawnHelper()) return false;

    for (int i = 0; i < kPostSpawnPolls; i++) {
        g_usleep(kPostSpawnSleepUs);
        if (connectSocket()) {
            armReader();
            spawnBackoffMs_ = 250;
            return true;
        }
    }
    /* Leave the helper running: it binds the socket before gtk_init finishes,
     * so the next ensure() can connect without respawning. */
    return false;
}

void UiBridge::armReader() {
    if (fd_ < 0 || !instance_) return;
    retireIoEvent();
    ioEvent_ = instance_->eventLoop().addIOEvent(
        fd_,
        fcitx::IOEventFlags(fcitx::IOEventFlag::In) | fcitx::IOEventFlag::Err |
            fcitx::IOEventFlag::Hup,
        [this](fcitx::EventSourceIO *, int, fcitx::IOEventFlags flags) {
            if (flags.test(fcitx::IOEventFlag::Err) || flags.test(fcitx::IOEventFlag::Hup)) {
                markDead();
                return false;
            }
            if (flags.test(fcitx::IOEventFlag::In)) onReadable();
            return fd_ >= 0;
        });
}

void UiBridge::onReadable() {
    if (fd_ < 0) return;
    char buf[4096];
    for (;;) {
        const ssize_t n = read(fd_, buf, sizeof(buf));
        if (n < 0) {
            if (errno == EAGAIN || errno == EWOULDBLOCK) break;
            markDead();
            return;
        }
        if (n == 0) {
            markDead();
            return;
        }
        readBuf_.append(buf, static_cast<size_t>(n));
    }
    for (;;) {
        const auto pos = readBuf_.find('\n');
        if (pos == std::string::npos) break;
        std::string line = readBuf_.substr(0, pos);
        readBuf_.erase(0, pos + 1);
        TTimeUiMsg *msg = ttime_ui_msg_parse_line(line.c_str(), line.size());
        if (msg && handler_) handler_(msg);
        ttime_ui_msg_free(msg);
    }
}

void UiBridge::send(TTimeUiMsg *msg) {
    if (!msg) return;
    if (!ensure()) {
        ttime_ui_msg_free(msg);
        return;
    }
    char *line = ttime_ui_msg_to_line(msg);
    ttime_ui_msg_free(msg);
    if (!line) return;
    const size_t len = strlen(line);
    size_t off = 0;
    int eagains = 0;
    while (off < len) {
        const ssize_t n = ::send(fd_, line + off, len - off, MSG_NOSIGNAL);
        if (n < 0) {
            if (errno == EAGAIN || errno == EWOULDBLOCK) {
                if (++eagains > kWriteEagainLimit) {
                    FCITX_ERROR() << "T-Time: ttime-ui write stalled; dropping connection";
                    markDead();
                    break;
                }
                g_usleep(1000);
                continue;
            }
            FCITX_ERROR() << "T-Time: write to ttime-ui failed";
            markDead();
            break;
        }
        eagains = 0;
        off += static_cast<size_t>(n);
    }
    g_free(line);
}

}  // namespace ttime
