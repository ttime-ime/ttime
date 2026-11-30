/* XKB / IBus-compatible keysyms and modifier bits for Linux frontends.
 *
 * IBus and fcitx5 both use XKB keysym numbers for the keys T-Time cares about
 * (ASCII, Shift, arrows, Enter, …). Modifier masks match IBus so an IBus engine
 * can pass its modifiers through unchanged; fcitx5 maps into these bits.
 *
 * Pass keyval + modifiers in this convention to composer_host_handle_key. */
#ifndef TTIME_LINUX_KEYNORM_H
#define TTIME_LINUX_KEYNORM_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Modifier masks (same numeric values as IBUS_*_MASK). */
enum {
    TTIME_MOD_SHIFT = 1u << 0,
    TTIME_MOD_LOCK = 1u << 1,
    TTIME_MOD_CONTROL = 1u << 2,
    TTIME_MOD_MOD1 = 1u << 3, /* Alt / Meta on many layouts */
    TTIME_MOD_MOD2 = 1u << 4,
    TTIME_MOD_MOD3 = 1u << 5,
    TTIME_MOD_MOD4 = 1u << 6,
    TTIME_MOD_MOD5 = 1u << 7,
    TTIME_MOD_SUPER = 1u << 26,
    TTIME_MOD_HYPER = 1u << 27,
    TTIME_MOD_META = 1u << 28,
    TTIME_MOD_RELEASE = 1u << 30
};

/* Keysyms (XKB / IBus). */
enum {
    TTIME_KEYVAL_BackSpace = 0xff08,
    TTIME_KEYVAL_Tab = 0xff09,
    TTIME_KEYVAL_Return = 0xff0d,
    TTIME_KEYVAL_Escape = 0xff1b,
    TTIME_KEYVAL_Left = 0xff51,
    TTIME_KEYVAL_Up = 0xff52,
    TTIME_KEYVAL_Right = 0xff53,
    TTIME_KEYVAL_Down = 0xff54,
    TTIME_KEYVAL_KP_Enter = 0xff8d,
    TTIME_KEYVAL_Shift_L = 0xffe1,
    TTIME_KEYVAL_Shift_R = 0xffe2,
    TTIME_KEYVAL_Control_L = 0xffe3,
    TTIME_KEYVAL_Control_R = 0xffe4,
    TTIME_KEYVAL_Caps_Lock = 0xffe5,
    TTIME_KEYVAL_Shift_Lock = 0xffe6,
    TTIME_KEYVAL_Meta_L = 0xffe7,
    TTIME_KEYVAL_Meta_R = 0xffe8,
    TTIME_KEYVAL_Alt_L = 0xffe9,
    TTIME_KEYVAL_Alt_R = 0xffea,
    TTIME_KEYVAL_Super_L = 0xffeb,
    TTIME_KEYVAL_Super_R = 0xffec,
    TTIME_KEYVAL_Hyper_L = 0xffed,
    TTIME_KEYVAL_Hyper_R = 0xffee,
    TTIME_KEYVAL_ISO_Left_Tab = 0xfe20,
    TTIME_KEYVAL_ISO_Enter = 0xfe34,
    TTIME_KEYVAL_ISO_Level3_Shift = 0xfe03,
    TTIME_KEYVAL_Num_Lock = 0xff7f,
    TTIME_KEYVAL_Scroll_Lock = 0xff14,
    TTIME_KEYVAL_grave = 0x0060,
    TTIME_KEYVAL_f = 0x0066,
    TTIME_KEYVAL_F = 0x0046
};

#ifdef __cplusplus
}
#endif

#endif
