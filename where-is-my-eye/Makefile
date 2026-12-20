# Build:    make
# Install:  sudo make install     (mask to /usr/local/bin, mask.conf to /etc if there isn't one)
# Test:     make test             (runs every command in -n mode; changes nothing)

# HOW THIS FILE FITS IN: the build recipe for the one "mask" program.
# "?=" means "use this unless you set it yourself"; "+=" always adds.
# -std=c99 and the -D lines pick which C rules and system functions are available;
# -Wall -Wextra turn on warnings about likely mistakes.
CC      ?= cc
CFLAGS  ?= -O2
CFLAGS  += -std=c99 -D_DEFAULT_SOURCE -D_XOPEN_SOURCE=700 -Wall -Wextra -Wno-format-truncation
PREFIX  ?= /usr/local
# SRC is every .c file in src/, src/saves/, src/map/ AND ../mantle-of-lies/src/: they all become ONE program.
# A new .c file in those folders is picked up automatically.
SRC      = $(wildcard src/*.c src/saves/*.c src/map/*.c ../mantle-of-lies/src/*.c)

# mask is rebuilt whenever any source file or mask.h is newer than it.
mask: $(SRC) src/mask.h
	$(CC) $(CFLAGS) -o $@ $(SRC)

# install: copies mask and the two Simple Trick scripts into PREFIX/bin, and mask.conf to /etc
# only if there isn't one already (so your own settings are never overwritten).
# DESTDIR lets a packager install into a pretend top folder instead of the real "/".
install: mask
	install -Dm755 mask $(DESTDIR)$(PREFIX)/bin/mask
	install -Dm755 ../simple-trick/mask-get $(DESTDIR)$(PREFIX)/bin/mask-get
	install -Dm755 ../simple-trick/mask-hardware $(DESTDIR)$(PREFIX)/bin/mask-hardware
	[ -e $(DESTDIR)/etc/mask.conf ] || install -Dm644 mask.conf $(DESTDIR)/etc/mask.conf

# test: build first, then run the safe test (tests/dry.sh). tests/real.sh needs root and is run by hand.
test: mask
	sh tests/dry.sh

clean:
	rm -f mask

.PHONY: install test clean
