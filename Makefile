WAYLAND_PROTOCOLS=$(shell pkg-config --variable=pkgdatadir wayland-protocols)
WAYLAND_SCANNER=$(shell pkg-config --variable=wayland_scanner wayland-scanner)
LIBS=$(shell pkg-config --cflags --libs wlroots-0.20 wayland-server xkbcommon cairo pango pangocairo)

all: tinywl

xdg-shell-protocol.h:
	$(WAYLAND_SCANNER) server-header $(WAYLAND_PROTOCOLS)/stable/xdg-shell/xdg-shell.xml $@

tinywl: tinywl.c xdg-shell-protocol.h
	$(CC) $(CFLAGS) -g -I. -DWLR_USE_UNSTABLE -o $@ $< $(LIBS)

clean:
	rm -f tinywl xdg-shell-protocol.h
