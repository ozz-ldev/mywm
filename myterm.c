#include <gtk/gtk.h>
#include <vte/vte.h>
#include <stdlib.h>

static void on_child_exit(VteTerminal *term, gint status, gpointer user_data) {
    gtk_main_quit();
}

static gboolean on_key_press(GtkWidget *widget, GdkEventKey *event, gpointer user_data) {
    VteTerminal *term = VTE_TERMINAL(user_data);
    guint mods = event->state & gtk_accelerator_get_default_mod_mask();
    if (mods == (GDK_CONTROL_MASK | GDK_SHIFT_MASK)) {
        if (event->keyval == GDK_KEY_C || event->keyval == GDK_KEY_c) {
            vte_terminal_copy_clipboard_format(term, VTE_FORMAT_TEXT);
            return TRUE;
        }
        if (event->keyval == GDK_KEY_V || event->keyval == GDK_KEY_v) {
            vte_terminal_paste_clipboard(term);
            return TRUE;
        }
    }
    return FALSE;
}

static void spawn_cb(VteTerminal *term, GPid pid, GError *error, gpointer user_data) {
    if (error) {
        g_printerr("Spawn error: %s\n", error->message);
        gtk_main_quit();
    }
}
int main(int argc, char *argv[]) {
    gtk_init(&argc, &argv);

    GtkWidget *win = gtk_window_new(GTK_WINDOW_TOPLEVEL);
    gtk_window_set_title(GTK_WINDOW(win), "myterm");
    gtk_window_set_decorated(GTK_WINDOW(win), FALSE);
    gtk_window_set_default_size(GTK_WINDOW(win), 640, 420);

    GtkWidget *term = vte_terminal_new();
    VteTerminal *vte = VTE_TERMINAL(term);

    PangoFontDescription *font = pango_font_description_from_string("Terminus 12");
    vte_terminal_set_font(vte, font);
    pango_font_description_free(font);

    vte_terminal_set_scrollback_lines(vte, 10000);
    vte_terminal_set_cursor_blink_mode(vte, VTE_CURSOR_BLINK_OFF);

    GdkRGBA bg = {0.910, 0.902, 0.882, 1.0};
    GdkRGBA fg = {0.067, 0.067, 0.067, 1.0};
    GdkRGBA pal[16];
    for (int i = 0; i < 16; i++) {
        pal[i] = fg;
    }
    pal[0] = fg;
    pal[7] = (GdkRGBA){0.863, 0.855, 0.835, 1.0};
    pal[8] = (GdkRGBA){0.250, 0.250, 0.250, 1.0};
    pal[15] = (GdkRGBA){1.0, 1.0, 1.0, 1.0};
    vte_terminal_set_colors(vte, &fg, &bg, pal, 16);

    GtkCssProvider *css = gtk_css_provider_new();
    gtk_css_provider_load_from_data(css, "vte-terminal { padding: 6px 8px; }", -1, NULL);
    gtk_style_context_add_provider(gtk_widget_get_style_context(term),
        GTK_STYLE_PROVIDER(css), GTK_STYLE_PROVIDER_PRIORITY_APPLICATION);

    gtk_container_add(GTK_CONTAINER(win), term);

    g_signal_connect(win, "destroy", G_CALLBACK(gtk_main_quit), NULL);
    g_signal_connect(term, "child-exited", G_CALLBACK(on_child_exit), NULL);
    g_signal_connect(win, "key-press-event", G_CALLBACK(on_key_press), term);

    const char *shell = getenv("SHELL");
    if (!shell) shell = "/bin/sh";
    char *default_cmd[] = {(char *)shell, NULL};
    char **cmd = (argc > 1) ? &argv[1] : default_cmd;

    vte_terminal_spawn_async(vte, VTE_PTY_DEFAULT, NULL, cmd, NULL,
        G_SPAWN_SEARCH_PATH, NULL, NULL, NULL, -1, NULL, spawn_cb, NULL);

    gtk_widget_show_all(win);
    gtk_main();
    return 0;
}
