/* NDJSON messages between a Linux IME frontend and the ttime-ui helper.
 *
 * One JSON object per line, UTF-8, no embedded newlines in string values
 * (json-glib escapes them). The "op" field names the message.
 *
 * Engine → helper: show_toolbar, sync_mode, toolbar_focus_out, hide_all,
 *   toggle_symbols, toggle_stacker, toggle_dictionary, toggle_last_tab,
 *   open_convert (optional seed), focus_in, drop_ctx, key
 * Helper → engine: set_latin, toggle_lock, request_open_*, insert, ready,
 *   panel_visible
 */
#ifndef TTIME_LINUX_UI_IPC_H
#define TTIME_LINUX_UI_IPC_H

#include <stdbool.h>
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Heap JSON object wrapper. Free with ttime_ui_msg_free. */
typedef struct TTimeUiMsg TTimeUiMsg;

TTimeUiMsg *ttime_ui_msg_new(const char *op);
void ttime_ui_msg_free(TTimeUiMsg *msg);

void ttime_ui_msg_set_str(TTimeUiMsg *msg, const char *key, const char *value);
void ttime_ui_msg_set_bool(TTimeUiMsg *msg, const char *key, bool value);
void ttime_ui_msg_set_int(TTimeUiMsg *msg, const char *key, int value);

/* Missing key → NULL / false / 0. Returned strings are owned by msg. */
const char *ttime_ui_msg_op(const TTimeUiMsg *msg);
const char *ttime_ui_msg_get_str(const TTimeUiMsg *msg, const char *key);
bool ttime_ui_msg_get_bool(const TTimeUiMsg *msg, const char *key);
int ttime_ui_msg_get_int(const TTimeUiMsg *msg, const char *key);

/* Serialize to a heap line including trailing '\n'. Free with g_free. */
char *ttime_ui_msg_to_line(const TTimeUiMsg *msg);

/* Parse one line (with or without trailing newline). NULL on failure. */
TTimeUiMsg *ttime_ui_msg_parse_line(const char *line, size_t len);

/* Socket path under $XDG_RUNTIME_DIR/ttime/ui.sock. NULL if XDG_RUNTIME_DIR
 * is unset (no world-writable /tmp fallback). Caller g_free. */
char *ttime_ui_socket_path(void);

#ifdef __cplusplus
}
#endif

#endif
