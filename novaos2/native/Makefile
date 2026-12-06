CC ?= gcc
CFLAGS := -O2 -Wall -Wextra -Wno-unused-parameter -Wno-format-truncation $(shell pkg-config --cflags gtk+-3.0 x11 pangocairo fontconfig libcurl)
GTK_LIBS := $(shell pkg-config --libs gtk+-3.0 x11 pangocairo fontconfig libcurl) -lm
VTE_CFLAGS := $(shell pkg-config --cflags vte-2.91 gtk+-3.0 x11 pangocairo fontconfig libcurl)
VTE_LIBS := $(shell pkg-config --libs vte-2.91 gtk+-3.0 x11 pangocairo fontconfig libcurl) -lm
WEBKIT_CFLAGS := -O2 -Wall -Wextra -Wno-unused-parameter -Wno-format-truncation $(shell pkg-config --cflags gtk+-3.0 x11 webkit2gtk-4.1 pangocairo fontconfig libcurl)
WEBKIT_LIBS := $(shell pkg-config --libs gtk+-3.0 x11 webkit2gtk-4.1 pangocairo fontconfig libcurl) -lm

CORE_OBJS := novaos_json.o novaos_i18n.o novaos_core.o

.PHONY: all core clean

core: $(CORE_OBJS)

novaos_json.o: novaos_json.c novaos_json.h
	$(CC) -O2 -Wall -c $< -o $@

novaos_i18n.o: novaos_i18n.c novaos_i18n.h
	$(CC) -O2 -Wall -c $< -o $@

novaos_core.o: novaos_core.c novaos_core.h novaos_json.h novaos_i18n.h
	$(CC) $(CFLAGS) -c $< -o $@

novaos-fbsplash: novaos_fbsplash.c novaos_boot_assets.h
	($(CC) -O2 -static $< -o $@ 2>/dev/null || $(CC) -O2 $< -o $@)

novaos-bootsplash: novaos_bootsplash.c
	$(CC) -O2 $< -o $@ $(shell pkg-config --cflags --libs gtk+-3.0 pangocairo fontconfig) -lm

novaos-browser: novaos_desktop.c $(CORE_OBJS)
	$(CC) -rdynamic $(WEBKIT_CFLAGS) $< $(CORE_OBJS) -o $@ $(WEBKIT_LIBS)

novaos-setup: novaos_setup.c $(CORE_OBJS)
	$(CC) $(CFLAGS) $< $(CORE_OBJS) -o $@ $(GTK_LIBS)

novaos-shell: novaos_shell.c $(CORE_OBJS)
	$(CC) $(CFLAGS) $< $(CORE_OBJS) -o $@ $(GTK_LIBS)

novaos-settings: novaos_settings.c $(CORE_OBJS)
	$(CC) $(CFLAGS) $< $(CORE_OBJS) -o $@ $(GTK_LIBS)

novaos-files: novaos_files.c $(CORE_OBJS)
	$(CC) $(CFLAGS) $< $(CORE_OBJS) -o $@ $(GTK_LIBS)

novaos-apps: novaos_apps.c $(CORE_OBJS)
	$(CC) $(VTE_CFLAGS) $< $(CORE_OBJS) -o $@ $(VTE_LIBS)

novaos-apps-core: novaos_apps.c $(CORE_OBJS)
	$(CC) $(CFLAGS) -DNOVAOS_CORE_ONLY $< $(CORE_OBJS) -o $@ $(GTK_LIBS)

all: core novaos-fbsplash novaos-bootsplash novaos-setup novaos-shell novaos-settings novaos-files novaos-apps novaos-apps-core novaos-browser

clean:
	rm -f *.o novaos-fbsplash novaos-bootsplash novaos-setup novaos-shell novaos-settings novaos-files novaos-apps novaos-apps-core novaos-browser
