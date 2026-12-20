# Build:    make
# Install:  sudo make install     (mask to /usr/local/bin, mask.conf to /etc if there isn't one)
# Test:     make test             (runs every command in -n mode; changes nothing)

CC      ?= cc
CFLAGS  ?= -O2
CFLAGS  += -std=c99 -D_DEFAULT_SOURCE -D_XOPEN_SOURCE=700 -Wall -Wextra -Wno-format-truncation
PREFIX  ?= /usr/local
SRC      = $(wildcard src/*.c src/saves/*.c src/map/*.c ../mantle-of-lies/src/*.c)

mask: $(SRC) src/mask.h
	$(CC) $(CFLAGS) -o $@ $(SRC)

install: mask
	install -Dm755 mask $(DESTDIR)$(PREFIX)/bin/mask
	install -Dm755 ../simple-trick/mask-get $(DESTDIR)$(PREFIX)/bin/mask-get
	install -Dm755 ../simple-trick/mask-hardware $(DESTDIR)$(PREFIX)/bin/mask-hardware
	[ -e $(DESTDIR)/etc/mask.conf ] || install -Dm644 mask.conf $(DESTDIR)/etc/mask.conf

test: mask
	sh tests/dry.sh

clean:
	rm -f mask

.PHONY: install test clean
