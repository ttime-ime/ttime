#include "ui_ipc.h"

#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#include <glib.h>
#include <json-glib/json-glib.h>

struct TTimeUiMsg {
    JsonObject *obj; /* owned */
};

TTimeUiMsg *ttime_ui_msg_new(const char *op) {
    TTimeUiMsg *msg = g_new0(TTimeUiMsg, 1);
    msg->obj = json_object_new();
    if (op) json_object_set_string_member(msg->obj, "op", op);
    return msg;
}

void ttime_ui_msg_free(TTimeUiMsg *msg) {
    if (!msg) return;
    if (msg->obj) json_object_unref(msg->obj);
    g_free(msg);
}

void ttime_ui_msg_set_str(TTimeUiMsg *msg, const char *key, const char *value) {
    if (!msg || !key) return;
    json_object_set_string_member(msg->obj, key, value ? value : "");
}

void ttime_ui_msg_set_bool(TTimeUiMsg *msg, const char *key, bool value) {
    if (!msg || !key) return;
    json_object_set_boolean_member(msg->obj, key, value);
}

void ttime_ui_msg_set_int(TTimeUiMsg *msg, const char *key, int value) {
    if (!msg || !key) return;
    json_object_set_int_member(msg->obj, key, value);
}

const char *ttime_ui_msg_op(const TTimeUiMsg *msg) { return ttime_ui_msg_get_str(msg, "op"); }

const char *ttime_ui_msg_get_str(const TTimeUiMsg *msg, const char *key) {
    if (!msg || !key || !json_object_has_member(msg->obj, key)) return NULL;
    return json_object_get_string_member(msg->obj, key);
}

bool ttime_ui_msg_get_bool(const TTimeUiMsg *msg, const char *key) {
    if (!msg || !key || !json_object_has_member(msg->obj, key)) return false;
    return json_object_get_boolean_member(msg->obj, key);
}

int ttime_ui_msg_get_int(const TTimeUiMsg *msg, const char *key) {
    if (!msg || !key || !json_object_has_member(msg->obj, key)) return 0;
    return (int)json_object_get_int_member(msg->obj, key);
}

char *ttime_ui_msg_to_line(const TTimeUiMsg *msg) {
    if (!msg) return NULL;
    /* init_object refs the object; set_object would steal it from msg. */
    JsonNode *node = json_node_alloc();
    json_node_init_object(node, msg->obj);
    JsonGenerator *gen = json_generator_new();
    json_generator_set_root(gen, node);
    gsize len = 0;
    gchar *json = json_generator_to_data(gen, &len);
    g_object_unref(gen);
    json_node_unref(node);
    if (!json) return NULL;
    char *line = g_strdup_printf("%s\n", json);
    g_free(json);
    return line;
}

TTimeUiMsg *ttime_ui_msg_parse_line(const char *line, size_t len) {
    if (!line) return NULL;
    while (len > 0 && (line[len - 1] == '\n' || line[len - 1] == '\r')) len--;
    if (len == 0) return NULL;
    JsonParser *parser = json_parser_new();
    if (!json_parser_load_from_data(parser, line, (gssize)len, NULL)) {
        g_object_unref(parser);
        return NULL;
    }
    JsonNode *root = json_parser_get_root(parser);
    if (!root || !JSON_NODE_HOLDS_OBJECT(root)) {
        g_object_unref(parser);
        return NULL;
    }
    TTimeUiMsg *msg = g_new0(TTimeUiMsg, 1);
    msg->obj = json_node_dup_object(root);
    g_object_unref(parser);
    return msg;
}

char *ttime_ui_socket_path(void) {
    const char *runtime = g_getenv("XDG_RUNTIME_DIR");
    if (!runtime || !runtime[0]) return NULL;
    /* Refuse a world-writable or foreign-owned runtime dir. */
    struct stat st;
    if (stat(runtime, &st) != 0) return NULL;
    if (st.st_uid != getuid()) return NULL;
    if ((st.st_mode & 077) != 0) return NULL;

    char *dir = g_build_filename(runtime, "ttime", NULL);
    if (g_mkdir_with_parents(dir, 0700) != 0) {
        g_free(dir);
        return NULL;
    }
    char *path = g_build_filename(dir, "ui.sock", NULL);
    g_free(dir);
    return path;
}
