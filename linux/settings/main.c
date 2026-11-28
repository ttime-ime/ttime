/* T-Time preferences (GTK4). Edits ~/.config/t-time/ibus.ini shared with the
 * IBus engine. Also supports --get / --set / --list like the Windows companion. */
#include "prefs.h"

#include <stdio.h>
#include <string.h>

#include <gtk/gtk.h>

static void on_start_changed(GtkDropDown *drop, GParamSpec *pspec, gpointer user_data) {
    (void)pspec;
    (void)user_data;
    /* 0 = Tibetan, 1 = Latin */
    ttime_prefs_set_start_latin(gtk_drop_down_get_selected(drop) == 1);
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

static void activate(GtkApplication *app, gpointer user_data) {
    (void)user_data;

    GtkWidget *win = gtk_application_window_new(app);
    gtk_window_set_title(GTK_WINDOW(win), "T-Time Preferences");
    gtk_window_set_default_size(GTK_WINDOW(win), 420, 480);
    gtk_window_set_resizable(GTK_WINDOW(win), FALSE);

    GtkWidget *outer = gtk_box_new(GTK_ORIENTATION_VERTICAL, 12);
    gtk_widget_set_margin_top(outer, 16);
    gtk_widget_set_margin_bottom(outer, 16);
    gtk_widget_set_margin_start(outer, 16);
    gtk_widget_set_margin_end(outer, 16);
    gtk_window_set_child(GTK_WINDOW(win), outer);

    GtkWidget *grid = gtk_grid_new();
    gtk_grid_set_row_spacing(GTK_GRID(grid), 12);
    gtk_grid_set_column_spacing(GTK_GRID(grid), 16);
    gtk_box_append(GTK_BOX(outer), grid);

    /* Start mode */
    GtkWidget *start_label = gtk_label_new("Start mode");
    gtk_widget_set_halign(start_label, GTK_ALIGN_START);
    gtk_grid_attach(GTK_GRID(grid), start_label, 0, 0, 1, 1);

    const char *start_items[] = {"Tibetan", "Latin", NULL};
    GtkWidget *start = gtk_drop_down_new_from_strings(start_items);
    gtk_drop_down_set_selected(GTK_DROP_DOWN(start), ttime_prefs_start_latin() ? 1 : 0);
    g_signal_connect(start, "notify::selected", G_CALLBACK(on_start_changed), NULL);
    gtk_grid_attach(GTK_GRID(grid), start, 1, 0, 1, 1);

    GtkWidget *start_hint =
        gtk_label_new("Used when a field gains focus and no mode is locked.");
    gtk_widget_add_css_class(start_hint, "dim-label");
    gtk_label_set_wrap(GTK_LABEL(start_hint), TRUE);
    gtk_widget_set_halign(start_hint, GTK_ALIGN_START);
    gtk_grid_attach(GTK_GRID(grid), start_hint, 1, 1, 1, 1);

    /* Precomposed */
    GtkWidget *pre_label = gtk_label_new("Output");
    gtk_widget_set_halign(pre_label, GTK_ALIGN_START);
    gtk_widget_set_valign(pre_label, GTK_ALIGN_START);
    gtk_grid_attach(GTK_GRID(grid), pre_label, 0, 2, 1, 1);

    GtkWidget *pre = gtk_check_button_new_with_label("Precomposed Tibetan letters");
    gtk_check_button_set_active(GTK_CHECK_BUTTON(pre), ttime_prefs_precomposed());
    g_signal_connect(pre, "toggled", G_CALLBACK(on_precomposed_toggled), NULL);
    gtk_grid_attach(GTK_GRID(grid), pre, 1, 2, 1, 1);

    GtkWidget *pre_hint = gtk_label_new(
        "Off (default) writes normalised decomposed forms. On uses compatibility "
        "precomposed characters (e.g. U+0F43 for gha).");
    gtk_widget_add_css_class(pre_hint, "dim-label");
    gtk_label_set_wrap(GTK_LABEL(pre_hint), TRUE);
    gtk_widget_set_halign(pre_hint, GTK_ALIGN_START);
    gtk_grid_attach(GTK_GRID(grid), pre_hint, 1, 3, 1, 1);

    /* Toolbar */
    GtkWidget *tb_label = gtk_label_new("Toolbar");
    gtk_widget_set_halign(tb_label, GTK_ALIGN_START);
    gtk_grid_attach(GTK_GRID(grid), tb_label, 0, 4, 1, 1);

    GtkWidget *tb = gtk_check_button_new_with_label("Show floating mode strip");
    gtk_check_button_set_active(GTK_CHECK_BUTTON(tb), ttime_prefs_show_toolbar());
    g_signal_connect(tb, "toggled", G_CALLBACK(on_toolbar_toggled), NULL);
    gtk_grid_attach(GTK_GRID(grid), tb, 1, 4, 1, 1);

    GtkWidget *tb_hint = gtk_label_new(
        "While T-Time is active: Tibetan / Latin, Symbols, Stacker, and Settings. "
        "Takes effect the next time a field gains focus.");
    gtk_widget_add_css_class(tb_hint, "dim-label");
    gtk_label_set_wrap(GTK_LABEL(tb_hint), TRUE);
    gtk_widget_set_halign(tb_hint, GTK_ALIGN_START);
    gtk_grid_attach(GTK_GRID(grid), tb_hint, 1, 5, 1, 1);

    /* Accents */
    GtkWidget *acc_label = gtk_label_new("Latin");
    gtk_widget_set_halign(acc_label, GTK_ALIGN_START);
    gtk_grid_attach(GTK_GRID(grid), acc_label, 0, 6, 1, 1);

    GtkWidget *acc = gtk_check_button_new_with_label("Long-press accent candidates");
    gtk_check_button_set_active(GTK_CHECK_BUTTON(acc), ttime_prefs_accents());
    g_signal_connect(acc, "toggled", G_CALLBACK(on_accents_toggled), NULL);
    gtk_grid_attach(GTK_GRID(grid), acc, 1, 6, 1, 1);

    GtkWidget *acc_hint = gtk_label_new(
        "In Latin mode, hold a letter (a, i, u, r, …) for IAST variants in the "
        "IBus candidate panel. Arrows / Tab / 1–9 pick; release commits the highlight.");
    gtk_widget_add_css_class(acc_hint, "dim-label");
    gtk_label_set_wrap(GTK_LABEL(acc_hint), TRUE);
    gtk_widget_set_halign(acc_hint, GTK_ALIGN_START);
    gtk_grid_attach(GTK_GRID(grid), acc_hint, 1, 7, 1, 1);

    GtkWidget *skt = gtk_check_button_new_with_label("Sanskrit suggestions");
    gtk_check_button_set_active(GTK_CHECK_BUTTON(skt), ttime_prefs_sanskrit());
    g_signal_connect(skt, "toggled", G_CALLBACK(on_sanskrit_toggled), NULL);
    gtk_grid_attach(GTK_GRID(grid), skt, 1, 8, 1, 1);

    GtkWidget *skt_hint = gtk_label_new(
        "In Latin mode, offer IAST word completions from the bundled lexicon in "
        "the IBus candidate panel. Arrows move; Tab or click accepts (replaces "
        "the typed word). Needs ~/.local/share/ttime/iast-lexicon.tsv (copied by "
        "install). Takes effect the next time a field gains focus.");
    gtk_widget_add_css_class(skt_hint, "dim-label");
    gtk_label_set_wrap(GTK_LABEL(skt_hint), TRUE);
    gtk_widget_set_halign(skt_hint, GTK_ALIGN_START);
    gtk_grid_attach(GTK_GRID(grid), skt_hint, 1, 9, 1, 1);

    /* Debug */
    GtkWidget *dbg_label = gtk_label_new("Debug");
    gtk_widget_set_halign(dbg_label, GTK_ALIGN_START);
    gtk_grid_attach(GTK_GRID(grid), dbg_label, 0, 10, 1, 1);

    GtkWidget *dbg = gtk_check_button_new_with_label("Log keys (reserved)");
    gtk_check_button_set_active(GTK_CHECK_BUTTON(dbg), ttime_prefs_debug_keys());
    g_signal_connect(dbg, "toggled", G_CALLBACK(on_debug_toggled), NULL);
    gtk_grid_attach(GTK_GRID(grid), dbg, 1, 10, 1, 1);

    GtkWidget *close = gtk_button_new_with_label("Close");
    gtk_widget_set_halign(close, GTK_ALIGN_END);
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
            "Names: start, precomposed, show_toolbar, accents, sanskrit, debug_keys\n"
            "start: tibetan|latin|0|1\n"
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
