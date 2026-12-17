CC ?= cc
AR ?= ar
CFLAGS ?= -O2 -Wall -Wextra -Werror
PREFIX ?= /usr/local
LIBDIR ?= $(PREFIX)/lib
INCLUDEDIR ?= $(PREFIX)/include

all: libmicrox_service.a microx_supervisord

example_echo_service: example_echo_service.c microx_service.c microx_service.h
	$(CC) $(CFLAGS) example_echo_service.c microx_service.c -o $@

microx_service.o: microx_service.c microx_service.h
	$(CC) $(CFLAGS) -c microx_service.c -o $@

libmicrox_service.a: microx_service.o
	$(AR) rcs $@ $^

microx_supervisord: microx_supervisord.c microx_service.o microx_service.h
	$(CC) $(CFLAGS) microx_supervisord.c microx_service.o -o $@

test_microx_service: tests/test_microx_service.c microx_service.c microx_service.h
	$(CC) $(CFLAGS) -I. tests/test_microx_service.c microx_service.c -o $@

test: test_microx_service microx_supervisord example_echo_service
	./test_microx_service
	sh tests/test_supervisord_config.sh

install: all
	install -d $(DESTDIR)$(LIBDIR) $(DESTDIR)$(INCLUDEDIR) $(DESTDIR)$(PREFIX)/sbin $(DESTDIR)/etc/microx
	install -m 0644 libmicrox_service.a $(DESTDIR)$(LIBDIR)/
	install -m 0644 microx_service.h $(DESTDIR)$(INCLUDEDIR)/
	install -m 0755 microx_supervisord $(DESTDIR)$(PREFIX)/sbin/
	install -m 0644 services.conf.example $(DESTDIR)/etc/microx/

clean:
	rm -f microx_service.o libmicrox_service.a microx_supervisord test_microx_service example_echo_service

.PHONY: all test install clean
