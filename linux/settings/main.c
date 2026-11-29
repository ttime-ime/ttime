/* T-Time Preferences (GTK4). Edits ~/.config/t-time/ibus.ini shared with the
 * IBus engine. Also supports --get / --set / --list like the Windows companion. */
#include "prefs.h"

#ifndef TTIME_VERSION
#define TTIME_VERSION "unknown"
#endif

#include <stdio.h>
#include <string.h>

#include <gtk/gtk.h>

static void on_start_changed(GtkDropDown *drop, GParamSpec *pspec, gpointer user_data) {
    (void)pspec;
    (void)user_data;
    ttime_prefs_set_start_latin(gtk_drop_down_get_selected(drop) == 1);
}

static void on_style_changed(GtkDropDown *drop, GParamSpec *pspec, gpointer user_data) {
    (void)pspec;
    (void)user_data;
    /* 0 = Bubblegum, 1 = Brutalist, 2 = GreenTea, 3 = Vessel */
    ttime_prefs_set_style((int)gtk_drop_down_get_selected(drop));
}

static void on_precomposed_toggled(GtkCheckButton *btn, gpointer user_data) {
    (void)user_data;
    ttime_prefs_set_precomposed(gtk_check_button_get_active(btn));
}

static void on_toolbar_toggled(GtkCheckButton *btn, gpointer user_data) {
    (void)user_data;
    ttime_prefs_set_show_toolbar(gtk_check_button_get_active(btn));
}

static void on_accents_toggled(GtkCheckButton *btn, gpointer user_data) {
    (void)user_data;
    ttime_prefs_set_accents(gtk_check_button_get_active(btn));
}

static void on_sanskrit_toggled(GtkCheckButton *btn, gpointer user_data) {
    (void)user_data;
    ttime_prefs_set_sanskrit(gtk_check_button_get_active(btn));
}

static void on_debug_toggled(GtkCheckButton *btn, gpointer user_data) {
    (void)user_data;
    ttime_prefs_set_debug_keys(gtk_check_button_get_active(btn));
}

static void on_close(GtkButton *btn, gpointer user_data) {
    (void)btn;
    gtk_window_destroy(GTK_WINDOW(user_data));
}

static GtkWidget *section(const char *title) {
    GtkWidget *l = gtk_label_new(NULL);
    char *markup = g_markup_printf_escaped("<b>%s</b>", title);
    gtk_label_set_markup(GTK_LABEL(l), markup);
    g_free(markup);
    gtk_widget_set_halign(l, GTK_ALIGN_START);
    gtk_widget_set_margin_top(l, 8);
    return l;
}

static GtkWidget *hint(const char *text) {
    GtkWidget *l = gtk_label_new(text);
    gtk_widget_add_css_class(l, "dim-label");
    gtk_label_set_wrap(GTK_LABEL(l), TRUE);
    gtk_label_set_xalign(GTK_LABEL(l), 0);
    gtk_widget_set_halign(l, GTK_ALIGN_START);
    return l;
}

static void activate(GtkApplication *app, gpointer user_data) {
    (void)user_data;

    GtkWidget *win = gtk_application_window_new(app);
    gtk_window_set_title(GTK_WINDOW(win), "T-Time Preferences");
    gtk_window_set_default_size(GTK_WINDOW(win), 460, 560);
    gtk_window_set_resizable(GTK_WINDOW(win), FALSE);

    GtkWidget *scroll = gtk_scrolled_window_new();
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(scroll), GTK_POLICY_NEVER,
                                   GTK_POLICY_AUTOMATIC);
    gtk_window_set_child(GTK_WINDOW(win), scroll);

    GtkWidget *outer = gtk_box_new(GTK_ORIENTATION_VERTICAL, 10);
    gtk_widget_set_margin_top(outer, 16);
    gtk_widget_set_margin_bottom(outer, 16);
    gtk_widget_set_margin_start(outer, 18);
    gtk_widget_set_margin_end(outer, 18);
    gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(scroll), outer);

    /* --- Typing --- */
    gtk_box_append(GTK_BOX(outer), section("Typing"));

    GtkWidget *start_row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 12);
    gtk_box_append(GTK_BOX(start_row), gtk_label_new("T-Time starts in:"));
    const char *start_items[] = {"Tibetan", "Latin", NULL};
    GtkWidget *start = gtk_drop_down_new_from_strings(start_items);
    gtk_drop_down_set_selected(GTK_DROP_DOWN(start), ttime_prefs_start_latin() ? 1 : 0);
    g_signal_connect(start, "notify::selected", G_CALLBACK(on_start_changed), NULL);
    gtk_box_append(GTK_BOX(start_row), start);
    gtk_box_append(GTK_BOX(outer), start_row);

    GtkWidget *style_row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 12);
    gtk_box_append(GTK_BOX(style_row), gtk_label_new("Look of toolbar and panels:"));
    const char *style_items[] = {"Bubblegum (pink)", "Brutalist (black and white)",
                                 "GreenTea (white and green)", "Vessel (cream and red)", NULL};
    GtkWidget *style = gtk_drop_down_new_from_strings(style_items);
    gtk_drop_down_set_selected(GTK_DROP_DOWN(style), (guint)ttime_prefs_style());
    g_signal_connect(style, "notify::selected", G_CALLBACK(on_style_changed), NULL);
    gtk_box_append(GTK_BOX(style_row), style);
    gtk_box_append(GTK_BOX(outer), style_row);

    GtkWidget *pre = gtk_check_button_new_with_label("Precomposed Tibetan letters");
    gtk_check_button_set_active(GTK_CHECK_BUTTON(pre), ttime_prefs_precomposed());
    g_signal_connect(pre, "toggled", G_CALLBACK(on_precomposed_toggled), NULL);
    gtk_box_append(GTK_BOX(outer), pre);

    GtkWidget *skt = gtk_check_button_new_with_label("Sanskrit suggestions");
    gtk_check_button_set_active(GTK_CHECK_BUTTON(skt), ttime_prefs_sanskrit());
    g_signal_connect(skt, "toggled", G_CALLBACK(on_sanskrit_toggled), NULL);
    gtk_box_append(GTK_BOX(outer), skt);

    GtkWidget *acc = gtk_check_button_new_with_label("Accents on long press");
    gtk_check_button_set_active(GTK_CHECK_BUTTON(acc), ttime_prefs_accents());
    g_signal_connect(acc, "toggled", G_CALLBACK(on_accents_toggled), NULL);
    gtk_box_append(GTK_BOX(outer), acc);

    /* --- Other --- */
    gtk_box_append(GTK_BOX(outer), section("Other"));

    GtkWidget *tb = gtk_check_button_new_with_label("Show floating toolbar");
    gtk_check_button_set_active(GTK_CHECK_BUTTON(tb), ttime_prefs_show_toolbar());
    g_signal_connect(tb, "toggled", G_CALLBACK(on_toolbar_toggled), NULL);
    gtk_box_append(GTK_BOX(outer), tb);

    GtkWidget *dbg = gtk_check_button_new_with_label("Log keys (debug)");
    gtk_check_button_set_active(GTK_CHECK_BUTTON(dbg), ttime_prefs_debug_keys());
    g_signal_connect(dbg, "toggled", G_CALLBACK(on_debug_toggled), NULL);
    gtk_box_append(GTK_BOX(outer), dbg);

    char *path = ttime_prefs_path();
    char *path_note =
        g_strdup_printf("Settings file: %s", path ? path : "~/.config/t-time/ibus.ini");
    g_free(path);
    gtk_box_append(GTK_BOX(outer), hint(path_note));
    g_free(path_note);

    /* --- About --- */
    gtk_box_append(GTK_BOX(outer), section("About T-Time"));
    char *version = g_strdup_printf("Version %s", TTIME_VERSION);
    gtk_box_append(GTK_BOX(outer), hint(version));
    g_free(version);
    GtkWidget *site = gtk_link_button_new_with_label("https://ttime-ime.github.io/site/",
                                                     "Website: ttime-ime.github.io/site");
    gtk_widget_set_halign(site, GTK_ALIGN_START);
    gtk_box_append(GTK_BOX(outer), site);
    GtkWidget *src = gtk_link_button_new_with_label("https://github.com/ttime-ime/ttime",
                                                    "Source code: github.com/ttime-ime/ttime");
    gtk_widget_set_halign(src, GTK_ALIGN_START);
    gtk_box_append(GTK_BOX(outer), src);
    gtk_box_append(GTK_BOX(outer),
                   hint("To uninstall, remove T-Time from Settings > Keyboard > Input Sources, "
                        "then run: sudo apt remove ibus-ttime (Debian, Ubuntu) or "
                        "sudo pacman -R ibus-ttime (Arch). Log out and back in."));

    GtkWidget *close = gtk_button_new_with_label("Close");
    gtk_widget_set_halign(close, GTK_ALIGN_END);
    gtk_widget_set_margin_top(close, 8);
    g_signal_connect(close, "clicked", G_CALLBACK(on_close), win);
    gtk_box_append(GTK_BOX(outer), close);

    gtk_window_present(GTK_WINDOW(win));
}

static void print_usage(void) {
    fprintf(stderr,
            "T-Time — preferences (~/.config/t-time/ibus.ini)\n"
            "\n"
            "  ttime-settings                 open the settings window\n"
            "  ttime-settings --get NAME      print a setting\n"
            "  ttime-settings --set NAME=VALUE\n"
            "  ttime-settings --list          list setting names\n"
            "\n"
            "Names: start, precomposed, show_toolbar, style, accents, sanskrit, debug_keys\n"
            "start: tibetan|latin|0|1\n"
            "style: bubblegum|brutal|greentea|vessel\n"
            "Bools: 0/1, true/false, on/off\n");
}

static int run_cli(int argc, char **argv) {
    if (argc < 2) return -1; /* open GUI */

    if (strcmp(argv[1], "--help") == 0 || strcmp(argv[1], "-h") == 0) {
        print_usage();
        return 0;
    }
    if (strcmp(argv[1], "--list") == 0) {
        ttime_prefs_list_names();
        return 0;
    }
    if (argc == 3 && strcmp(argv[1], "--get") == 0) {
        char *value = NULL;
        if (!ttime_prefs_get_text(argv[2], &value)) {
            fprintf(stderr, "unknown setting: %s\n", argv[2]);
            return 1;
        }
        printf("%s\n", value);
        g_free(value);
        return 0;
    }
    if (argc == 3 && strcmp(argv[1], "--set") == 0) {
        char *eq = strchr(argv[2], '=');
        if (!eq || eq == argv[2]) {
            fprintf(stderr, "expected NAME=VALUE\n");
            return 1;
        }
        *eq = '\0';
        const char *name = argv[2];
        const char *value = eq + 1;
        if (!ttime_prefs_set_text(name, value)) {
            fprintf(stderr, "could not set %s (unknown name or bad value)\n", name);
            return 1;
        }
        return 0;
    }
    print_usage();
    return 1;
}

int main(int argc, char **argv) {
    const int cli = run_cli(argc, argv);
    if (cli >= 0) return cli;

    GtkApplication *app =
        gtk_application_new("org.freedesktop.IBus.TTime.Settings", G_APPLICATION_DEFAULT_FLAGS);
    g_signal_connect(app, "activate", G_CALLBACK(activate), NULL);
    const int status = g_application_run(G_APPLICATION(app), 1, argv);
    g_object_unref(app);
    return status;
}
