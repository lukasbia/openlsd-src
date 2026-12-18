# OpenLSD disk application launcher.
CC ?= cc
CFLAGS ?= -O2 -Wall -Wextra -Werror
PREFIX ?= /usr/local
SBINDIR ?= $(PREFIX)/sbin
BINDIR ?= $(PREFIX)/bin
MICROX_DIR ?= ../microx/service
CPPFLAGS += -I$(MICROX_DIR)

all: launchp launchpctl

launchp: launchp.c launchp_protocol.h bsd/launchp_bsd_exec.c bsd/launchp_bsd_exec.h $(MICROX_DIR)/microx_service.c $(MICROX_DIR)/microx_service.h
	$(CC) $(CPPFLAGS) $(CFLAGS) -Ibsd launchp.c bsd/launchp_bsd_exec.c $(MICROX_DIR)/microx_service.c -o $@

launchpctl: launchpctl.c launchp_protocol.h $(MICROX_DIR)/microx_service.c $(MICROX_DIR)/microx_service.h
	$(CC) $(CPPFLAGS) $(CFLAGS) launchpctl.c $(MICROX_DIR)/microx_service.c -o $@

test: all
	sh tests/test_launchp.sh

install: all
	install -d $(DESTDIR)$(SBINDIR) $(DESTDIR)$(BINDIR)
	install -m 0755 launchp $(DESTDIR)$(SBINDIR)/launchp
	install -m 0755 launchpctl $(DESTDIR)$(BINDIR)/launchpctl

clean:
	rm -f launchp launchpctl

.PHONY: all test install clean
