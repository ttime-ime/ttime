/* Input-context host for Linux floating UI (toolbar, Symbols, Stacker, Dictionary).
 *
 * Frontends (IBus, fcitx5, …) implement the vtable. UI code holds TTimeHost* and
 * never includes ibus.h / fcitx headers. */
#ifndef TTIME_LINUX_HOST_H
#define TTIME_LINUX_HOST_H

#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct TTimeHost TTimeHost;

typedef struct TTimeHostClass {
    void (*ref)(TTimeHost *host);
    void (*unref)(TTimeHost *host);
    void (*set_latin)(TTimeHost *host, bool latin);
    void (*toggle_lock)(TTimeHost *host);
    void (*open_symbols)(TTimeHost *host);
    void (*open_stacker)(TTimeHost *host);
    void (*open_dictionary)(TTimeHost *host);
} TTimeHostClass;

struct TTimeHost {
    const TTimeHostClass *klass;
};

static inline void ttime_host_ref(TTimeHost *host) {
    if (host && host->klass && host->klass->ref) host->klass->ref(host);
}

static inline void ttime_host_unref(TTimeHost *host) {
    if (host && host->klass && host->klass->unref) host->klass->unref(host);
}

static inline void ttime_host_set_latin(TTimeHost *host, bool latin) {
    if (host && host->klass && host->klass->set_latin) host->klass->set_latin(host, latin);
}

static inline void ttime_host_toggle_lock(TTimeHost *host) {
    if (host && host->klass && host->klass->toggle_lock) host->klass->toggle_lock(host);
}

static inline void ttime_host_open_symbols(TTimeHost *host) {
    if (host && host->klass && host->klass->open_symbols) host->klass->open_symbols(host);
}

static inline void ttime_host_open_stacker(TTimeHost *host) {
    if (host && host->klass && host->klass->open_stacker) host->klass->open_stacker(host);
}

static inline void ttime_host_open_dictionary(TTimeHost *host) {
    if (host && host->klass && host->klass->open_dictionary) host->klass->open_dictionary(host);
}

#ifdef __cplusplus
}
#endif

#endif
