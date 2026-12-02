# Spike #38 throwaway prototype. Not part of packaging.
CC ?= gcc
CFLAGS ?= -Wall -Wextra -O2
PKG = gtk4

# Optional: apt install libgtk4-layer-shell-dev (wlroots compositors only).
LAYER_CFLAGS := $(shell pkg-config --exists gtk4-layer-shell-0 && pkg-config --cflags gtk4-layer-shell-0)
LAYER_LIBS := $(shell pkg-config --exists gtk4-layer-shell-0 && pkg-config --libs gtk4-layer-shell-0)
ifneq ($(LAYER_LIBS),)
CFLAGS += -DHAVE_GTK4_LAYER_SHELL $(LAYER_CFLAGS)
endif

all: wayland-panels

wayland-panels: main.c
	$(CC) $(CFLAGS) -o $@ $< $(shell pkg-config --cflags --libs $(PKG)) $(LAYER_LIBS)

clean:
	rm -f wayland-panels results-gnome.log

.PHONY: all clean
