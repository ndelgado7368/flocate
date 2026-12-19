VERSION := $(shell cat VERSION)
CC ?= cc
CFLAGS ?= -O2 -Wall -Wextra -Wpedantic
LDLIBS += -lsqlite3

CURSES_LIBS ?= $(shell pkg-config --libs ncursesw 2>/dev/null)
ifneq ($(strip $(CURSES_LIBS)),)
CPPFLAGS += -DHAVE_CURSES
LDLIBS += $(CURSES_LIBS)
endif

sources = $(wildcard src/*.c)
headers = $(wildcard src/*.h)

flocate: $(sources) $(headers) build/document.inc Makefile VERSION
	$(CC) $(CPPFLAGS) -DFLOCATE_VERSION='"$(VERSION)"' -Ibuild $(CFLAGS) -std=c11 $(LDFLAGS) -o $@ $(sources) $(LDLIBS)

# Embed the optional extractor so the executable can move independently.
build/document.inc: src/document.py Makefile
	mkdir -p build
	od -An -v -tu1 $< | awk '{for(i=1;i<=NF;i++) printf "%s,", $$i; print ""}' > $@

.PHONY: test clean manuals
test: flocate
	sh tests/core.sh
	sh tests/formats.sh
	@if command -v python3 >/dev/null; then python3 tests/automation.py; fi
ifneq ($(strip $(CURSES_LIBS)),)
	@if command -v python3 >/dev/null; then python3 tests/browser.py; fi
endif

clean:
	rm -f flocate build/document.inc

manuals: flocate
	sh scripts/manuals.sh

.PHONY: test-dist
test-dist: dist
	sh tests/packages.sh

.PHONY: dist
dist: flocate
	sh scripts/package.sh

.PHONY: test-all-formats
test-all-formats: flocate
	sh tests/all-formats.sh

PREFIX ?= /usr/local
BINDIR ?= $(PREFIX)/bin
MANDIR ?= $(PREFIX)/share/man
BASH_COMPLETIONS ?= $(PREFIX)/share/bash-completion/completions
ZSH_COMPLETIONS ?= $(PREFIX)/share/zsh/site-functions

.PHONY: install uninstall
install: flocate
	install -Dm755 flocate "$(DESTDIR)$(BINDIR)/flocate"
	install -Dm644 docs/flocate.1 "$(DESTDIR)$(MANDIR)/man1/flocate.1"
	install -Dm644 completions/flocate.bash "$(DESTDIR)$(BASH_COMPLETIONS)/flocate"
	install -Dm644 completions/_flocate "$(DESTDIR)$(ZSH_COMPLETIONS)/_flocate"

uninstall:
	rm -f "$(DESTDIR)$(BINDIR)/flocate" "$(DESTDIR)$(MANDIR)/man1/flocate.1"
	rm -f "$(DESTDIR)$(BASH_COMPLETIONS)/flocate" "$(DESTDIR)$(ZSH_COMPLETIONS)/_flocate"
