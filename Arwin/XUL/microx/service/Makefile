CC ?= cc
CFLAGS ?= -O2 -Wall -Wextra -Werror
all: libmicrox_service.a
example_echo_service: example_echo_service.c microx_service.c microx_service.h
	$(CC) $(CFLAGS) example_echo_service.c microx_service.c -o $@
microx_service.o: microx_service.c microx_service.h
	$(CC) $(CFLAGS) -c microx_service.c -o $@
libmicrox_service.a: microx_service.o
	ar rcs $@ $^
test_microx_service: tests/test_microx_service.c microx_service.c microx_service.h
	$(CC) $(CFLAGS) -I. tests/test_microx_service.c microx_service.c -o $@
test: test_microx_service
	./test_microx_service
clean:
	rm -f microx_service.o libmicrox_service.a test_microx_service example_echo_service
.PHONY: all test clean
