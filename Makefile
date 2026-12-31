# logtint - see README.md for build instructions.

VERSION = 0.1.0

PREFIX ?= /usr/local
BINDIR ?= $(PREFIX)/bin
MANDIR ?= $(PREFIX)/share/man
BASHCOMPDIR ?= $(PREFIX)/share/bash-completion/completions
ZSHCOMPDIR ?= $(PREFIX)/share/zsh/site-functions

CC ?= cc
CFLAGS ?= -O2 -g
WARNINGS = -std=c99 -Wall -Wextra -Wpedantic -Wshadow -Wstrict-prototypes \
	   -Wmissing-prototypes -Wformat=2 -Wconversion -Wno-sign-conversion
ALL_CPPFLAGS = -D_POSIX_C_SOURCE=200809L -DLT_VERSION=\"$(VERSION)\" $(CPPFLAGS)
ifeq ($(shell uname -s),Darwin)
ALL_CPPFLAGS += -D_DARWIN_C_SOURCE
endif
ALL_CFLAGS = $(WARNINGS) $(CFLAGS)

LIB_SRCS = src/level.c src/filter.c src/output.c src/source.c
LIB_OBJS = $(LIB_SRCS:.c=.o)
HEADERS = $(wildcard src/*.h)

.PHONY: all test check install uninstall clean sanitize

all: logtint

logtint: $(LIB_OBJS) src/main.o
	$(CC) $(ALL_CFLAGS) $(LDFLAGS) -o $@ $^

tests/unit: $(LIB_OBJS) tests/unit.o
	$(CC) $(ALL_CFLAGS) $(LDFLAGS) -o $@ $^

%.o: %.c $(HEADERS)
	$(CC) $(ALL_CPPFLAGS) -Isrc $(ALL_CFLAGS) -c -o $@ $<

test: logtint tests/unit
	./tests/unit
	sh tests/cli.sh ./logtint

check: test

# Build and test with AddressSanitizer and UndefinedBehaviorSanitizer.
sanitize: clean
	$(MAKE) test CFLAGS="-O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer -fno-sanitize-recover=all"

install: logtint
	mkdir -p "$(DESTDIR)$(BINDIR)" "$(DESTDIR)$(MANDIR)/man1" \
		"$(DESTDIR)$(BASHCOMPDIR)" "$(DESTDIR)$(ZSHCOMPDIR)"
	cp logtint "$(DESTDIR)$(BINDIR)/logtint"
	chmod 755 "$(DESTDIR)$(BINDIR)/logtint"
	cp man/logtint.1 "$(DESTDIR)$(MANDIR)/man1/logtint.1"
	chmod 644 "$(DESTDIR)$(MANDIR)/man1/logtint.1"
	cp completions/logtint.bash "$(DESTDIR)$(BASHCOMPDIR)/logtint"
	cp completions/_logtint "$(DESTDIR)$(ZSHCOMPDIR)/_logtint"
	chmod 644 "$(DESTDIR)$(BASHCOMPDIR)/logtint" "$(DESTDIR)$(ZSHCOMPDIR)/_logtint"

uninstall:
	rm -f "$(DESTDIR)$(BINDIR)/logtint" "$(DESTDIR)$(MANDIR)/man1/logtint.1" \
		"$(DESTDIR)$(BASHCOMPDIR)/logtint" "$(DESTDIR)$(ZSHCOMPDIR)/_logtint"

clean:
	rm -f logtint tests/unit src/*.o tests/*.o
