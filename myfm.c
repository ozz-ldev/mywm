#define _GNU_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <dirent.h>
#include <sys/stat.h>
#include <unistd.h>
#include <sys/mman.h>
#include <fcntl.h>
#include <wayland-client.h>
#include <xkbcommon/xkbcommon.h>
#include <cairo.h>
#include <pango/pangocairo.h>
#include "xdg-shell-client-protocol.h"

#define W 520
#define H 380
#define MAX_E 2048

struct entry { char name[256]; int is_dir; };
struct fm {
    struct wl_display *disp; struct wl_compositor *comp; struct wl_shm *shm;
    struct xdg_wm_base *wm; struct wl_seat *seat; struct wl_keyboard *kbd;
    struct wl_surface *surf; struct xdg_surface *xsurf; struct xdg_toplevel *xtop;
    struct xkb_context *xkb_ctx; struct xkb_keymap *xkb_map; struct xkb_state *xkb_state;
    char cwd[1024]; struct entry items[MAX_E]; int count, sel, running, configured;
};

static int cmp_e(const void *a, const void *b) {
    const struct entry *ea = a, *eb = b;
    if (ea->is_dir != eb->is_dir) return eb->is_dir - ea->is_dir;
    return strcmp(ea->name, eb->name);
}

static void load_dir(struct fm *f) {
    f->count = 0; f->sel = 0;
    DIR *d = opendir(f->cwd); if (!d) return;
    struct dirent *e;
    while ((e = readdir(d)) && f->count < MAX_E) {
        if (strcmp(e->d_name, ".") == 0) continue;
        char full[1280]; snprintf(full, sizeof(full), "%s/%s", f->cwd, e->d_name);
        struct stat st;
        if (stat(full, &st) == 0) {
            snprintf(f->items[f->count].name, 256, "%s", e->d_name);
            f->items[f->count].is_dir = S_ISDIR(st.st_mode);
            f->count++;
        }
    }
    closedir(d); qsort(f->items, f->count, sizeof(struct entry), cmp_e);
}
static void draw(struct fm *f) {
    if (!f->configured) return;
    int stride = W * 4, size = stride * H;
    int fd = memfd_create("myfm", MFD_CLOEXEC); ftruncate(fd, size);
    void *data = mmap(NULL, size, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
    cairo_surface_t *cs = cairo_image_surface_create_for_data(data, CAIRO_FORMAT_ARGB32, W, H, stride);
    cairo_t *cr = cairo_create(cs);

    cairo_set_source_rgb(cr, 0.91, 0.902, 0.882); cairo_paint(cr);
    cairo_set_source_rgb(cr, 0, 0, 0); cairo_set_line_width(cr, 1.0);
    cairo_move_to(cr, 0, 26); cairo_line_to(cr, W, 26); cairo_stroke(cr);

    PangoLayout *l = pango_cairo_create_layout(cr);
    PangoFontDescription *desc = pango_font_description_from_string("Terminus 11");
    pango_layout_set_font_description(l, desc); pango_font_description_free(desc);
    cairo_set_source_rgb(cr, 0.07, 0.07, 0.07);
    pango_layout_set_text(l, f->cwd, -1); cairo_move_to(cr, 8, 5); pango_cairo_show_layout(cr, l);

    int rows = 15, start = (f->sel / rows) * rows;
    for (int i = 0; i < rows && (start + i) < f->count; i++) {
        int idx = start + i, y = 32 + i * 22;
        if (idx == f->sel) {
            cairo_set_source_rgb(cr, 0.07, 0.07, 0.07);
            cairo_rectangle(cr, 2, y - 2, W - 4, 21); cairo_fill(cr);
            cairo_set_source_rgb(cr, 0.91, 0.902, 0.882);
        } else cairo_set_source_rgb(cr, 0.07, 0.07, 0.07);
        char line[320];
        if (f->items[idx].is_dir) snprintf(line, sizeof(line), "[%s]", f->items[idx].name);
        else snprintf(line, sizeof(line), " %s", f->items[idx].name);
        pango_layout_set_text(l, line, -1); cairo_move_to(cr, 8, y); pango_cairo_show_layout(cr, l);
    }

    g_object_unref(l); cairo_destroy(cr); cairo_surface_destroy(cs); munmap(data, size);
    struct wl_shm_pool *pool = wl_shm_create_pool(f->shm, fd, size);
    struct wl_buffer *buf = wl_shm_pool_create_buffer(pool, 0, W, H, stride, WL_SHM_FORMAT_ARGB8888);
    wl_shm_pool_destroy(pool); close(fd);
    wl_surface_attach(f->surf, buf, 0, 0); wl_surface_damage_buffer(f->surf, 0, 0, W, H); wl_surface_commit(f->surf);
}

static void open_sel(struct fm *f) {
    if (f->count == 0) return;
    struct entry *e = &f->items[f->sel];
    char next[1280]; snprintf(next, sizeof(next), "%s/%s", f->cwd, e->name);
    if (e->is_dir) {
        if (realpath(next, f->cwd)) { load_dir(f); draw(f); }
    } else if (fork() == 0) {
        setsid();
        const char *ext = strrchr(e->name, '.');
        int is_img = 0;
        if (ext) {
            if (!strcasecmp(ext, ".png")) is_img = 1;
            if (!strcasecmp(ext, ".jpg")) is_img = 1;
            if (!strcasecmp(ext, ".jpeg")) is_img = 1;
            if (!strcasecmp(ext, ".webp")) is_img = 1;
        }
        if (is_img) execlp("myview", "myview", next, (char *)NULL);
        else execlp("myedit", "myedit", next, (char *)NULL);
        exit(1);
    }
}
static void kbd_keymap(void *d, struct wl_keyboard *k, uint32_t fmt, int fd, uint32_t sz) {
    struct fm *f = d; char *s = mmap(NULL, sz, PROT_READ, MAP_PRIVATE, fd, 0);
    f->xkb_map = xkb_keymap_new_from_string(f->xkb_ctx, s, XKB_KEYMAP_FORMAT_TEXT_V1, 0);
    munmap(s, sz); close(fd); f->xkb_state = xkb_state_new(f->xkb_map);
}
static void kbd_enter(void *d, struct wl_keyboard *k, uint32_t s, struct wl_surface *sf, struct wl_array *ks) {}
static void kbd_leave(void *d, struct wl_keyboard *k, uint32_t s, struct wl_surface *sf) {}
static void kbd_mods(void *d, struct wl_keyboard *k, uint32_t s, uint32_t dp, uint32_t lt, uint32_t lk, uint32_t gr) {}
static void kbd_repeat(void *d, struct wl_keyboard *k, int32_t r, int32_t dl) {}
static void kbd_key(void *d, struct wl_keyboard *k, uint32_t s, uint32_t t, uint32_t key, uint32_t st) {
    struct fm *f = d; if (st != WL_KEYBOARD_KEY_STATE_PRESSED) return;
    if (key == 1) f->running = 0;
    else if (key == 108) { if (f->sel + 1 < f->count) f->sel++; draw(f); }
    else if (key == 103) { if (f->sel > 0) f->sel--; draw(f); }
    else if (key == 28) open_sel(f);
    else if (key == 14) {
        char up[1280]; snprintf(up, sizeof(up), "%s/..", f->cwd);
        if (realpath(up, f->cwd)) { load_dir(f); draw(f); }
    }
}
static const struct wl_keyboard_listener kbd_l = { kbd_keymap, kbd_enter, kbd_leave, kbd_key, kbd_mods, kbd_repeat };
static void seat_caps(void *d, struct wl_seat *s, uint32_t c) {
    struct fm *f = d; if ((c & WL_SEAT_CAPABILITY_KEYBOARD) && !f->kbd) { f->kbd = wl_seat_get_keyboard(s); wl_keyboard_add_listener(f->kbd, &kbd_l, f); }
}
static void seat_name(void *d, struct wl_seat *s, const char *n) {}
static const struct wl_seat_listener seat_l = { seat_caps, seat_name };
static void xsurf_cfg(void *d, struct xdg_surface *xs, uint32_t ser) { struct fm *f = d; xdg_surface_ack_configure(xs, ser); f->configured = 1; draw(f); }
static const struct xdg_surface_listener xsurf_l = { xsurf_cfg };
static void xtop_cfg(void *d, struct xdg_toplevel *xt, int32_t w, int32_t h, struct wl_array *st) {}
static void xtop_cls(void *d, struct xdg_toplevel *xt) { ((struct fm *)d)->running = 0; }
static void xtop_bnd(void *d, struct xdg_toplevel *xt, int32_t w, int32_t h) {}
static void xtop_cap(void *d, struct xdg_toplevel *xt, struct wl_array *c) {}
static const struct xdg_toplevel_listener xtop_l = { xtop_cfg, xtop_cls, xtop_bnd, xtop_cap };
static void wm_ping(void *d, struct xdg_wm_base *wm, uint32_t ser) { xdg_wm_base_pong(wm, ser); }
static const struct xdg_wm_base_listener wm_l = { wm_ping };
static void reg_glob(void *d, struct wl_registry *r, uint32_t id, const char *iface, uint32_t v) {
    struct fm *f = d;
    if (!strcmp(iface, wl_compositor_interface.name)) f->comp = wl_registry_bind(r, id, &wl_compositor_interface, 4);
    else if (!strcmp(iface, wl_shm_interface.name)) f->shm = wl_registry_bind(r, id, &wl_shm_interface, 1);
    else if (!strcmp(iface, xdg_wm_base_interface.name)) { f->wm = wl_registry_bind(r, id, &xdg_wm_base_interface, 1); xdg_wm_base_add_listener(f->wm, &wm_l, f); }
    else if (!strcmp(iface, wl_seat_interface.name)) { f->seat = wl_registry_bind(r, id, &wl_seat_interface, 1); wl_seat_add_listener(f->seat, &seat_l, f); }
}
static void reg_rem(void *d, struct wl_registry *r, uint32_t id) {}
static const struct wl_registry_listener reg_l = { reg_glob, reg_rem };

int main(int argc, char **argv) {
    struct fm f = { .running = 1 }; f.xkb_ctx = xkb_context_new(XKB_CONTEXT_NO_FLAGS);
    if (argc > 1 && realpath(argv[1], f.cwd)) {} else getcwd(f.cwd, sizeof(f.cwd));
    load_dir(&f);
    f.disp = wl_display_connect(NULL); if (!f.disp) return 1;
    struct wl_registry *reg = wl_display_get_registry(f.disp); wl_registry_add_listener(reg, &reg_l, &f); wl_display_roundtrip(f.disp);
    f.surf = wl_compositor_create_surface(f.comp); f.xsurf = xdg_wm_base_get_xdg_surface(f.wm, f.surf);
    xdg_surface_add_listener(f.xsurf, &xsurf_l, &f); f.xtop = xdg_surface_get_toplevel(f.xsurf);
    xdg_toplevel_add_listener(f.xtop, &xtop_l, &f); xdg_toplevel_set_app_id(f.xtop, "myfm");
    wl_surface_commit(f.surf);
    while (f.running && wl_display_dispatch(f.disp) != -1);
    return 0;
}
