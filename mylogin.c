#define _GNU_SOURCE
#include <gtk/gtk.h>
#include <security/pam_appl.h>
#include <pwd.h>
#include <grp.h>
#include <unistd.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

static GtkWidget *user_entry = NULL;
static GtkWidget *pass_entry = NULL;
static GtkWidget *status_lbl = NULL;
static const char *pam_pass_buf = NULL;

static int pam_conv_cb(int num_msg, const struct pam_message **msg,
                       struct pam_response **resp, void *appdata_ptr) {
    struct pam_response *reply = calloc(num_msg, sizeof(struct pam_response));
    for (int i = 0; i < num_msg; i++) {
        if (msg[i]->msg_style == PAM_PROMPT_ECHO_OFF) {
            reply[i].resp = strdup(pam_pass_buf ? pam_pass_buf : "");
        }
    }
    *resp = reply;
    return PAM_SUCCESS;
}

static void try_login(GtkWidget *w, gpointer d) {
    const char *user = gtk_entry_get_text(GTK_ENTRY(user_entry));
    const char *pass = gtk_entry_get_text(GTK_ENTRY(pass_entry));
    if (!user[0]) return;

    struct passwd *pw = getpwnam(user);
    if (!pw) {
        gtk_label_set_text(GTK_LABEL(status_lbl), "unknown user");
        gtk_entry_set_text(GTK_ENTRY(pass_entry), "");
        return;
    }

    pam_pass_buf = pass;
    struct pam_conv conv = { pam_conv_cb, NULL };
    pam_handle_t *pamh = NULL;
    int ret = pam_start("login", user, &conv, &pamh);
    if (ret == PAM_SUCCESS) ret = pam_authenticate(pamh, 0);
    if (ret == PAM_SUCCESS) ret = pam_acct_mgmt(pamh, 0);
    if (pamh) pam_end(pamh, ret);

    if (ret != PAM_SUCCESS) {
        gtk_label_set_text(GTK_LABEL(status_lbl), "authentication failed");
        gtk_entry_set_text(GTK_ENTRY(pass_entry), "");
        return;
    }

    char runtime_dir[128];
    snprintf(runtime_dir, sizeof(runtime_dir), "/run/user/%d", pw->pw_uid);
    mkdir(runtime_dir, 0700);
    chown(runtime_dir, pw->pw_uid, pw->pw_gid);

    initgroups(pw->pw_name, pw->pw_gid);
    setgid(pw->pw_gid);
    setuid(pw->pw_uid);

    setenv("HOME", pw->pw_dir, 1);
    setenv("USER", pw->pw_name, 1);
    setenv("LOGNAME", pw->pw_name, 1);
    setenv("SHELL", pw->pw_shell, 1);
    setenv("XDG_RUNTIME_DIR", runtime_dir, 1);
    chdir(pw->pw_dir);

    execl("/usr/local/bin/mywm", "mywm", "-s", "myterm", (char *)NULL);
    exit(1);
}

int main(int argc, char **argv) {
    gtk_init(&argc, &argv);

    GtkWidget *win = gtk_window_new(GTK_WINDOW_TOPLEVEL);
    gtk_window_set_title(GTK_WINDOW(win), "mylogin");
    gtk_window_set_decorated(GTK_WINDOW(win), FALSE);
    gtk_window_set_default_size(GTK_WINDOW(win), 320, 170);

    GtkWidget *vbox = gtk_box_new(GTK_ORIENTATION_VERTICAL, 8);
    gtk_container_set_border_width(GTK_CONTAINER(vbox), 16);

    GtkWidget *title = gtk_label_new("plan9 / artix login");
    user_entry = gtk_entry_new();
    gtk_entry_set_text(GTK_ENTRY(user_entry), "ozz");
    gtk_entry_set_placeholder_text(GTK_ENTRY(user_entry), "user");

    pass_entry = gtk_entry_new();
    gtk_entry_set_visibility(GTK_ENTRY(pass_entry), FALSE);
    gtk_entry_set_invisible_char(GTK_ENTRY(pass_entry), 0x25A0);
    gtk_entry_set_placeholder_text(GTK_ENTRY(pass_entry), "password");

    status_lbl = gtk_label_new("");

    gtk_box_pack_start(GTK_BOX(vbox), title, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(vbox), user_entry, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(vbox), pass_entry, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(vbox), status_lbl, FALSE, FALSE, 0);
    gtk_container_add(GTK_CONTAINER(win), vbox);
    GtkCssProvider *css = gtk_css_provider_new();
    gtk_css_provider_load_from_data(css, "window{background:#e8e6e1;border:1px solid #000}label,entry{color:#111;font:12pt Terminus}entry{background:#dcdad5;border:1px solid #000}", -1, NULL);
    gtk_style_context_add_provider_for_screen(gdk_screen_get_default(), GTK_STYLE_PROVIDER(css), 800);

    g_signal_connect(pass_entry, "activate", G_CALLBACK(try_login), NULL);
    g_signal_connect(user_entry, "activate", G_CALLBACK(try_login), NULL);

    gtk_widget_show_all(win);
    gtk_widget_grab_focus(pass_entry);
    gtk_main();
    return 0;
}
