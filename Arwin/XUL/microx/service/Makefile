CC ?= cc
AR ?= ar
CFLAGS ?= -O2 -Wall -Wextra -Werror
PREFIX ?= /usr/local
LIBDIR ?= $(PREFIX)/lib
INCLUDEDIR ?= $(PREFIX)/include

all: libmicrox_service.a microx_supervisord iobus_pci_client
ifeq ($(shell uname -s),FreeBSD)
all: iobus_pci_broker libiobus_pci_resource.a iobus_pci_driver_exec
test: test_pci_driver_exec_args test_iobus_pci_resource_client

test_pci_driver_exec_args: iobus_pci_driver_exec
	sh tests/test_pci_driver_exec_args.sh ./iobus_pci_driver_exec

test_iobus_pci_resource_client: iobus_pci_resource_client_test
	./iobus_pci_resource_client_test

iobus_pci_resource_client_test: ../../iobus/Kernel/Support/pci/tests/test_iobus_pci_resource_client.c ../../iobus/Kernel/IOBusPCIResourceClient.h iobus_pci_resource_client.o
	$(CC) $(CFLAGS) -I../../iobus/Kernel -I../../sys ../../iobus/Kernel/Support/pci/tests/test_iobus_pci_resource_client.c iobus_pci_resource_client.o -o $@
endif

example_echo_service: example_echo_service.c microx_service.c microx_service.h
	$(CC) $(CFLAGS) example_echo_service.c microx_service.c -o $@

microx_service.o: microx_service.c microx_service.h
	$(CC) $(CFLAGS) -c microx_service.c -o $@

libmicrox_service.a: microx_service.o
	$(AR) rcs $@ $^

microx_supervisord: microx_supervisord.c microx_service.o microx_service.h
	$(CC) $(CFLAGS) microx_supervisord.c microx_service.o -o $@

iobus_pci_protocol.o: ../../iobus/Kernel/IOBusPCIBrokerProtocol.c ../../iobus/Kernel/IOBusPCIBrokerProtocol.h
	$(CC) $(CFLAGS) -I../../iobus/Kernel -c ../../iobus/Kernel/IOBusPCIBrokerProtocol.c -o $@

iobus_pci_client: ../../iobus/Kernel/Support/pci/iobus_pci_client.c ../../iobus/Kernel/IOBusPCIBrokerClient.c iobus_pci_protocol.o microx_service.o
	$(CC) $(CFLAGS) -I../../iobus/Kernel ../../iobus/Kernel/Support/pci/iobus_pci_client.c ../../iobus/Kernel/IOBusPCIBrokerClient.c iobus_pci_protocol.o microx_service.o -o $@

iobus_pci_broker: ../../iobus/Kernel/Support/pci/iobus_pci_broker.c iobus_pci_protocol.o microx_service.o
	$(CC) $(CFLAGS) -I../../iobus/Kernel ../../iobus/Kernel/Support/pci/iobus_pci_broker.c iobus_pci_protocol.o microx_service.o -o $@

iobus_pci_resource_client.o: ../../iobus/Kernel/IOBusPCIResourceClient.c ../../iobus/Kernel/IOBusPCIResourceClient.h ../../sys/sys/pciio.h
	$(CC) $(CFLAGS) -I../../iobus/Kernel -I../../sys -c ../../iobus/Kernel/IOBusPCIResourceClient.c -o $@

libiobus_pci_resource.a: iobus_pci_resource_client.o
	$(AR) rcs $@ $^

iobus_pci_driver_exec: ../../iobus/Kernel/Support/pci/iobus_pci_driver_exec.c
	$(CC) $(CFLAGS) -I../../sys ../../iobus/Kernel/Support/pci/iobus_pci_driver_exec.c -o $@

test_iobus_pci_protocol: ../../iobus/Kernel/Support/pci/tests/test_iobus_pci_protocol.c iobus_pci_protocol.o
	$(CC) $(CFLAGS) -I../../iobus/Kernel ../../iobus/Kernel/Support/pci/tests/test_iobus_pci_protocol.c iobus_pci_protocol.o -o $@

test_microx_service: tests/test_microx_service.c microx_service.c microx_service.h
	$(CC) $(CFLAGS) -I. tests/test_microx_service.c microx_service.c -o $@

test: test_microx_service test_iobus_pci_protocol microx_supervisord example_echo_service
	./test_iobus_pci_protocol
	./test_microx_service
	sh tests/test_supervisord_config.sh

install: all
	install -d $(DESTDIR)$(LIBDIR) $(DESTDIR)$(INCLUDEDIR) $(DESTDIR)$(PREFIX)/sbin $(DESTDIR)/etc/microx
	install -m 0644 libmicrox_service.a $(DESTDIR)$(LIBDIR)/
	if [ -f libiobus_pci_resource.a ]; then install -m 0644 libiobus_pci_resource.a $(DESTDIR)$(LIBDIR)/; fi
	if [ -f ../../iobus/Kernel/IOBusPCIResourceClient.h ]; then install -m 0644 ../../iobus/Kernel/IOBusPCIResourceClient.h $(DESTDIR)$(INCLUDEDIR)/; fi
	install -m 0644 microx_service.h $(DESTDIR)$(INCLUDEDIR)/
	install -m 0755 microx_supervisord $(DESTDIR)$(PREFIX)/sbin/
	install -m 0755 iobus_pci_client $(DESTDIR)$(PREFIX)/sbin/
	if [ -f iobus_pci_broker ]; then install -m 0755 iobus_pci_broker $(DESTDIR)$(PREFIX)/sbin/; fi
	if [ -f iobus_pci_driver_exec ]; then install -m 0755 iobus_pci_driver_exec $(DESTDIR)$(PREFIX)/sbin/; fi
	install -m 0644 services.conf.example $(DESTDIR)/etc/microx/

clean:
	rm -f microx_service.o libmicrox_service.a microx_supervisord test_microx_service test_iobus_pci_protocol iobus_pci_protocol.o iobus_pci_client iobus_pci_broker iobus_pci_driver_exec iobus_pci_resource_client.o libiobus_pci_resource.a iobus_pci_resource_client_test example_echo_service

.PHONY: all test install clean test_iobus_pci_resource_client
