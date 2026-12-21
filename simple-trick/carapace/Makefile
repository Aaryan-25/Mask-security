# Build:    make
# Install:  doas make install   (carapace and carapace-update to /usr/local/bin, carapace.conf to /etc if there isn't one)
# Test:     make test           (task and report against a pretend GitHub on this computer)

# How this file fits: it turns the C files in src/ into ONE program called "carapace".
# scripts/carapace-update is a plain shell script, so it is just copied, not built.
#
# The settings below. "?=" means "use this unless you already set it yourself".
#   CC      = which C compiler to use
#   CFLAGS  = compiler options. -std=c99 keeps the code to an old, simple C standard;
#             the -D options switch on standard Linux functions (like fileno, dup2);
#             -Wall -Wextra make the compiler warn about likely mistakes.
#   PREFIX  = where "install" puts things (/usr/local/bin)
#   SRC     = every .c file in src/, found automatically, so a new file is built without editing this.
CC      ?= cc
CFLAGS  ?= -O2
CFLAGS  += -std=c99 -D_DEFAULT_SOURCE -D_XOPEN_SOURCE=700 -Wall -Wextra -Wno-format-truncation
PREFIX  ?= /usr/local
SRC      = $(wildcard src/*.c)

# "make" (or "make carapace"): build the program from all the .c files.
# It rebuilds only if a .c file or carapace.h changed since the last build.
carapace: $(SRC) src/carapace.h
	$(CC) $(CFLAGS) -o $@ $(SRC) $(LDFLAGS)

# "make install": copy the program and the update script into /usr/local/bin (755 = everyone can run them).
# The last line copies carapace.conf to /etc ONLY IF there isn't one already,
# so your own settings are never overwritten by a reinstall.
install: carapace
	install -Dm755 carapace $(DESTDIR)$(PREFIX)/bin/carapace
	install -Dm755 scripts/carapace-update $(DESTDIR)$(PREFIX)/bin/carapace-update
	[ -e $(DESTDIR)/etc/carapace.conf ] || install -Dm644 carapace.conf $(DESTDIR)/etc/carapace.conf

# "make test": build first, then run tests/test.sh (uses a pretend GitHub, touches nothing real).
test: carapace
	sh tests/test.sh

# "make clean": delete the built program.
clean:
	rm -f carapace

# .PHONY: these names are actions, not files, so make always runs them when asked.
.PHONY: install test clean
