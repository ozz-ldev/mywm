#include <gtk/gtk.h>
#include <stdlib.h>

static GtkTextBuffer *buf = NULL;
static const char *filepath = NULL;

static void save_file(void) {
    if (!filepath) return;
    GtkTextIter start, end;
    gtk_text_buffer_get_bounds(buf, &start, &end);
    char *text = gtk_text_buffer_get_text(buf, &start, &end, FALSE);
    g_file_set_contents(filepath, text, -1, NULL);
    g_free(text);
}

static void exec_sel(void) {
    GtkTextIter start, end;
    if (gtk_text_buffer_get_selection_bounds(buf, &start, &end)) {
        char *cmd = gtk_text_buffer_get_text(buf, &start, &end, FALSE);
        if (fork() == 0) {
            execl("/bin/sh", "/bin/sh", "-c", cmd, (void *)NULL);
            exit(1);
        }
        g_free(cmd);
    }
}

static gboolean on_key(GtkWidget *w, GdkEventKey *ev, gpointer d) {
    guint mods = ev->state & gtk_accelerator_get_default_mod_mask();
    if (ev->keyval == GDK_KEY_Escape) gtk_main_quit();
    if (mods == GDK_CONTROL_MASK) {
        if (ev->keyval == GDK_KEY_s || ev->keyval == GDK_KEY_S) { save_file(); return TRUE; }
        if (ev->keyval == GDK_KEY_q || ev->keyval == GDK_KEY_Q) { gtk_main_quit(); return TRUE; }
        if (ev->keyval == GDK_KEY_e || ev->keyval == GDK_KEY_E) { exec_sel(); return TRUE; }
    }
    return FALSE;
}

int main(int argc, char **argv) {
    gtk_init(&argc, &argv);
    if (argc > 1) filepath = argv[1];

    GtkWidget *win = gtk_window_new(GTK_WINDOW_TOPLEVEL);
    gtk_window_set_title(GTK_WINDOW(win), "myedit");
    gtk_window_set_decorated(GTK_WINDOW(win), FALSE);
    gtk_window_set_default_size(GTK_WINDOW(win), 680, 480);

    GtkWidget *scroll = gtk_scrolled_window_new(NULL, NULL);
    GtkWidget *view = gtk_text_view_new();
    buf = gtk_text_view_get_buffer(GTK_TEXT_VIEW(view));

    if (filepath) {
        char *content = NULL;
        if (g_file_get_contents(filepath, &content, NULL, NULL)) {
            gtk_text_buffer_set_text(buf, content, -1);
            g_free(content);
        }
    }

    GtkCssProvider *css = gtk_css_provider_new();
    gtk_css_provider_load_from_data(css,
        "textview, textview text { background-color: #e8e6e1; color: #111111; font-family: Terminus; font-size: 12pt; padding: 8px; }",
        -1, NULL);
    gtk_style_context_add_provider(gtk_widget_get_style_context(view),
        GTK_STYLE_PROVIDER(css), GTK_STYLE_PROVIDER_PRIORITY_APPLICATION);

    gtk_container_add(GTK_CONTAINER(scroll), view);
    gtk_container_add(GTK_CONTAINER(win), scroll);

    g_signal_connect(win, "destroy", G_CALLBACK(gtk_main_quit), NULL);
    g_signal_connect(win, "key-press-event", G_CALLBACK(on_key), NULL);

    gtk_widget_show_all(win);
    gtk_main();
    return 0;
}
