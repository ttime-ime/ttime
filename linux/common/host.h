/* Input-context host for Linux floating UI (toolbar, Symbols, Stacker, Dictionary,
 * Convert).
 *
 * Frontends (IBus, fcitx5, …) implement the vtable. UI code holds TTimeHost* and
 * never includes ibus.h / fcitx headers. */
#ifndef TTIME_LINUX_HOST_H
#define TTIME_LINUX_HOST_H

#include <stdbool.h>
#include <stddef.h>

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
    /* Convert selection (Wylie ↔ Tibetan), or open the converter window. */
    void (*open_convert)(TTimeHost *host);
    /* Compose one key into a UI field (Dictionary search / Converter Input)
     * without touching the document. Fills *insert / *marked (heap UTF-8 for
     * g_free; either may be NULL). Returns true when the key was taken.
     * Optional — NULL means no compose. */
    bool (*compose_dictionary_key)(TTimeHost *host, unsigned keyval, unsigned keycode,
                                   unsigned modifiers, char **insert, char **marked);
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

static inline void ttime_host_open_convert(TTimeHost *host) {
    if (host && host->klass && host->klass->open_convert) host->klass->open_convert(host);
}

static inline bool ttime_host_compose_dictionary_key(TTimeHost *host, unsigned keyval,
                                                     unsigned keycode, unsigned modifiers,
                                                     char **insert, char **marked) {
    if (insert) *insert = NULL;
    if (marked) *marked = NULL;
    if (!host || !host->klass || !host->klass->compose_dictionary_key) return false;
    return host->klass->compose_dictionary_key(host, keyval, keycode, modifiers, insert, marked);
}

#ifdef __cplusplus
}
#endif

#endif
