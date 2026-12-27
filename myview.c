#include <gtk/gtk.h>
#include <gdk-pixbuf/gdk-pixbuf.h>

static GdkPixbuf *orig_pb = NULL;
static GtkWidget *img_widget = NULL;
static double scale = 1.0;

static void render_img(void) {
    if (!orig_pb) return;
    int w = (int)(gdk_pixbuf_get_width(orig_pb) * scale);
    int h = (int)(gdk_pixbuf_get_height(orig_pb) * scale);
    if (w < 16) w = 16;
    if (h < 16) h = 16;
    GdkPixbuf *scaled = gdk_pixbuf_scale_simple(orig_pb, w, h, GDK_INTERP_BILINEAR);
    gtk_image_set_from_pixbuf(GTK_IMAGE(img_widget), scaled);
    g_object_unref(scaled);
}

static gboolean on_key(GtkWidget *w, GdkEventKey *ev, gpointer d) {
    if (ev->keyval == GDK_KEY_Escape || ev->keyval == GDK_KEY_q) gtk_main_quit();
    if (ev->keyval == GDK_KEY_plus || ev->keyval == GDK_KEY_equal) { scale *= 1.15; render_img(); }
    if (ev->keyval == GDK_KEY_minus) { scale *= 0.85; render_img(); }
    if (ev->keyval == GDK_KEY_0) { scale = 1.0; render_img(); }
    return FALSE;
}

static gboolean on_scroll(GtkWidget *w, GdkEventScroll *ev, gpointer d) {
    if (ev->direction == GDK_SCROLL_UP) { scale *= 1.1; render_img(); }
    if (ev->direction == GDK_SCROLL_DOWN) { scale *= 0.9; render_img(); }
    return TRUE;
}

int main(int argc, char **argv) {
    gtk_init(&argc, &argv);
    if (argc < 2) return 1;
    orig_pb = gdk_pixbuf_new_from_file(argv[1], NULL);
    if (!orig_pb) return 1;

    GtkWidget *win = gtk_window_new(GTK_WINDOW_TOPLEVEL);
    gtk_window_set_title(GTK_WINDOW(win), "myview");
    gtk_window_set_decorated(GTK_WINDOW(win), FALSE);

    int iw = gdk_pixbuf_get_width(orig_pb);
    int ih = gdk_pixbuf_get_height(orig_pb);
    if (iw > 1280) scale = 1280.0 / iw;
    if (ih * scale > 800) scale = 800.0 / ih;

    GtkWidget *box = gtk_event_box_new();
    img_widget = gtk_image_new();
    render_img();

    gtk_container_add(GTK_CONTAINER(box), img_widget);
    gtk_container_add(GTK_CONTAINER(win), box);
    gtk_widget_add_events(box, GDK_SCROLL_MASK);

    g_signal_connect(win, "destroy", G_CALLBACK(gtk_main_quit), NULL);
    g_signal_connect(win, "key-press-event", G_CALLBACK(on_key), NULL);
    g_signal_connect(box, "scroll-event", G_CALLBACK(on_scroll), NULL);

    gtk_widget_show_all(win);
    gtk_main();
    return 0;
}
