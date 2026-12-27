#define _GNU_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <dirent.h>
#include <unistd.h>
#include <sys/mman.h>
#include <fcntl.h>
#include <wayland-client.h>
#include <xkbcommon/xkbcommon.h>
#include <cairo.h>
#include <pango/pangocairo.h>
#include "xdg-shell-client-protocol.h"

#define W 420
#define H 260
#define MAX_ITEMS 4096

struct app {
    struct wl_display *disp; struct wl_compositor *comp; struct wl_shm *shm;
    struct xdg_wm_base *wm; struct wl_seat *seat; struct wl_keyboard *kbd;
    struct wl_surface *surf; struct xdg_surface *xsurf; struct xdg_toplevel *xtop;
    struct xkb_context *xkb_ctx; struct xkb_keymap *xkb_map; struct xkb_state *xkb_state;
    char *items[MAX_ITEMS]; int count, filtered[MAX_ITEMS], fcount, sel, running, configured;
    char query[128];
};

static int cmp_str(const void *a, const void *b) { return strcmp(*(char * const *)a, *(char * const *)b); }

static void load_apps(struct app *a) {
    char *path = getenv("PATH"); if (!path) return;
    char *dup = strdup(path);
    for (char *dir = strtok(dup, ":"); dir && a->count < MAX_ITEMS; dir = strtok(NULL, ":")) {
        DIR *d = opendir(dir); if (!d) continue;
        struct dirent *e;
        while ((e = readdir(d)) && a->count < MAX_ITEMS) {
            if (e->d_name[0] == '.') continue;
            char full[512]; snprintf(full, sizeof(full), "%s/%s", dir, e->d_name);
            if (access(full, X_OK) == 0) a->items[a->count++] = strdup(e->d_name);
        }
        closedir(d);
    }
    free(dup); qsort(a->items, a->count, sizeof(char *), cmp_str);
    int u = 0;
    for (int i = 0; i < a->count; i++) {
        if (i == 0 || strcmp(a->items[i], a->items[u - 1]) != 0) a->items[u++] = a->items[i];
        else free(a->items[i]);
    }
    a->count = u;
}

static void filter_apps(struct app *a) {
    a->fcount = 0;
    for (int i = 0; i < a->count; i++)
        if (a->query[0] == '\0' || strstr(a->items[i], a->query)) a->filtered[a->fcount++] = i;
    if (a->sel >= a->fcount) a->sel = a->fcount > 0 ? a->fcount - 1 : 0;
    if (a->sel < 0) a->sel = 0;
}
static void draw(struct app *a) {
    if (!a->configured) return;
    int stride = W * 4, size = stride * H;
    int fd = memfd_create("mylauncher", MFD_CLOEXEC); ftruncate(fd, size);
    void *data = mmap(NULL, size, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
    cairo_surface_t *cs = cairo_image_surface_create_for_data(data, CAIRO_FORMAT_ARGB32, W, H, stride);
    cairo_t *cr = cairo_create(cs);

    cairo_set_source_rgb(cr, 0.91, 0.902, 0.882); cairo_paint(cr);
    cairo_set_source_rgb(cr, 0, 0, 0); cairo_set_line_width(cr, 2.0);
    cairo_rectangle(cr, 0, 0, W, H); cairo_stroke(cr);
    cairo_set_line_width(cr, 1.0); cairo_move_to(cr, 0, 28); cairo_line_to(cr, W, 28); cairo_stroke(cr);

    PangoLayout *l = pango_cairo_create_layout(cr);
    PangoFontDescription *desc = pango_font_description_from_string("Terminus 12");
    pango_layout_set_font_description(l, desc); pango_font_description_free(desc);

    char prompt[160]; snprintf(prompt, sizeof(prompt), "run: %s_", a->query);
    cairo_set_source_rgb(cr, 0.07, 0.07, 0.07);
    pango_layout_set_text(l, prompt, -1); cairo_move_to(cr, 8, 6); pango_cairo_show_layout(cr, l);

    int max_rows = 10, start = (a->sel / max_rows) * max_rows;
    for (int i = 0; i < max_rows && (start + i) < a->fcount; i++) {
        int idx = start + i, y = 34 + i * 22;
        if (idx == a->sel) {
            cairo_set_source_rgb(cr, 0.863, 0.855, 0.835);
            cairo_rectangle(cr, 2, y - 2, W - 4, 21); cairo_fill(cr);
        }
        cairo_set_source_rgb(cr, 0.07, 0.07, 0.07);
        pango_layout_set_text(l, a->items[a->filtered[idx]], -1);
        cairo_move_to(cr, 10, y); pango_cairo_show_layout(cr, l);
    }

    g_object_unref(l); cairo_destroy(cr); cairo_surface_destroy(cs); munmap(data, size);
    struct wl_shm_pool *pool = wl_shm_create_pool(a->shm, fd, size);
    struct wl_buffer *buf = wl_shm_pool_create_buffer(pool, 0, W, H, stride, WL_SHM_FORMAT_ARGB8888);
    wl_shm_pool_destroy(pool); close(fd);
    wl_surface_attach(a->surf, buf, 0, 0); wl_surface_damage_buffer(a->surf, 0, 0, W, H); wl_surface_commit(a->surf);
}
static void kbd_keymap(void *d, struct wl_keyboard *k, uint32_t fmt, int fd, uint32_t sz) {
    struct app *a = d; char *s = mmap(NULL, sz, PROT_READ, MAP_PRIVATE, fd, 0);
    a->xkb_map = xkb_keymap_new_from_string(a->xkb_ctx, s, XKB_KEYMAP_FORMAT_TEXT_V1, 0);
    munmap(s, sz); close(fd); a->xkb_state = xkb_state_new(a->xkb_map);
}
static void kbd_enter(void *d, struct wl_keyboard *k, uint32_t s, struct wl_surface *sf, struct wl_array *ks) {}
static void kbd_leave(void *d, struct wl_keyboard *k, uint32_t s, struct wl_surface *sf) {}
static void kbd_mods(void *d, struct wl_keyboard *k, uint32_t s, uint32_t dp, uint32_t lt, uint32_t lk, uint32_t gr) {
    struct app *a = d; if (a->xkb_state) xkb_state_update_mask(a->xkb_state, dp, lt, lk, 0, 0, gr);
}
static void kbd_repeat(void *d, struct wl_keyboard *k, int32_t r, int32_t dl) {}
static void kbd_key(void *d, struct wl_keyboard *k, uint32_t s, uint32_t t, uint32_t key, uint32_t st) {
    struct app *a = d; if (st != WL_KEYBOARD_KEY_STATE_PRESSED || !a->xkb_state) return;
    xkb_keysym_t sym = xkb_state_key_get_one_sym(a->xkb_state, key + 8); size_t len = strlen(a->query);
    if (sym == XKB_KEY_Escape) a->running = 0;
    else if (sym == XKB_KEY_Return) {
        if (a->fcount > 0) {
            FILE *fp = fopen("/tmp/mywm_spawn", "w");
            if (fp) { fprintf(fp, "%s", a->items[a->filtered[a->sel]]); fclose(fp); }
            system("pkill -USR1 -x mywm");
        }
        a->running = 0;
    } else if (key == 108) {
        if (a->sel + 1 < a->fcount) a->sel++;
        draw(a);
    } else if (key == 103) {
        if (a->sel > 0) a->sel--;
        draw(a);
    }
    else if (sym == XKB_KEY_BackSpace) { if (len > 0) { a->query[len - 1] = '\0'; filter_apps(a); draw(a); } }
    else {
        char buf[16]; int n = xkb_state_key_get_utf8(a->xkb_state, key + 8, buf, sizeof(buf));
        if (n > 0 && buf[0] >= 32 && len + n < sizeof(a->query) - 1) { strcat(a->query, buf); filter_apps(a); draw(a); }
    }
}
static const struct wl_keyboard_listener kbd_l = { kbd_keymap, kbd_enter, kbd_leave, kbd_key, kbd_mods, kbd_repeat };
static void seat_caps(void *d, struct wl_seat *s, uint32_t c) {
    struct app *a = d; if ((c & WL_SEAT_CAPABILITY_KEYBOARD) && !a->kbd) { a->kbd = wl_seat_get_keyboard(s); wl_keyboard_add_listener(a->kbd, &kbd_l, a); }
}
static void seat_name(void *d, struct wl_seat *s, const char *n) {}
static const struct wl_seat_listener seat_l = { seat_caps, seat_name };
static void xsurf_cfg(void *d, struct xdg_surface *xs, uint32_t ser) { struct app *a = d; xdg_surface_ack_configure(xs, ser); a->configured = 1; draw(a); }
static const struct xdg_surface_listener xsurf_l = { xsurf_cfg };
static void xtop_cfg(void *d, struct xdg_toplevel *xt, int32_t w, int32_t h, struct wl_array *st) {}
static void xtop_cls(void *d, struct xdg_toplevel *xt) { ((struct app *)d)->running = 0; }
static void xtop_bnd(void *d, struct xdg_toplevel *xt, int32_t w, int32_t h) {}
static void xtop_cap(void *d, struct xdg_toplevel *xt, struct wl_array *c) {}
static const struct xdg_toplevel_listener xtop_l = { xtop_cfg, xtop_cls, xtop_bnd, xtop_cap };
static void wm_ping(void *d, struct xdg_wm_base *wm, uint32_t ser) { xdg_wm_base_pong(wm, ser); }
static const struct xdg_wm_base_listener wm_l = { wm_ping };
static void reg_glob(void *d, struct wl_registry *r, uint32_t id, const char *iface, uint32_t v) {
    struct app *a = d;
    if (!strcmp(iface, wl_compositor_interface.name)) a->comp = wl_registry_bind(r, id, &wl_compositor_interface, 4);
    else if (!strcmp(iface, wl_shm_interface.name)) a->shm = wl_registry_bind(r, id, &wl_shm_interface, 1);
    else if (!strcmp(iface, xdg_wm_base_interface.name)) { a->wm = wl_registry_bind(r, id, &xdg_wm_base_interface, 1); xdg_wm_base_add_listener(a->wm, &wm_l, a); }
    else if (!strcmp(iface, wl_seat_interface.name)) { a->seat = wl_registry_bind(r, id, &wl_seat_interface, 1); wl_seat_add_listener(a->seat, &seat_l, a); }
}
static void reg_rem(void *d, struct wl_registry *r, uint32_t id) {}
static const struct wl_registry_listener reg_l = { reg_glob, reg_rem };

int main(void) {
    struct app a = { .running = 1 }; a.xkb_ctx = xkb_context_new(XKB_CONTEXT_NO_FLAGS);
    load_apps(&a); filter_apps(&a);
    a.disp = wl_display_connect(NULL); if (!a.disp) return 1;
    struct wl_registry *reg = wl_display_get_registry(a.disp); wl_registry_add_listener(reg, &reg_l, &a); wl_display_roundtrip(a.disp);
    a.surf = wl_compositor_create_surface(a.comp); a.xsurf = xdg_wm_base_get_xdg_surface(a.wm, a.surf);
    xdg_surface_add_listener(a.xsurf, &xsurf_l, &a); a.xtop = xdg_surface_get_toplevel(a.xsurf);
    xdg_toplevel_add_listener(a.xtop, &xtop_l, &a); xdg_toplevel_set_app_id(a.xtop, "launcher");
    wl_surface_commit(a.surf);
    while (a.running && wl_display_dispatch(a.disp) != -1);
    return 0;
}
