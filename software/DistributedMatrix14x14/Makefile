CROSS_COMPILE ?= aarch64-none-linux-gnu-
CC = $(CROSS_COMPILE)gcc
LD = $(CROSS_COMPILE)gcc
ARCH = arm64
CFLAGS = -O3 -g -Wall -Werror -Wextra -Wpedantic -std=c11 -fno-lto
LDFLAGS = -g -Wall -Werror -fno-lto
STATIC ?= 1
ifeq ($(STATIC),1)
LDFLAGS += -static
endif
HOST_CC ?= cc
COMMON = options matrix accelerator net
CROSS_OBJECTS = $(addprefix build/,$(addsuffix .o,$(COMMON)))
HOST_OBJECTS = $(addprefix build/native/,$(addsuffix .o,$(COMMON)))
.PHONY: build native check clean
build: build/alice build/bob
build/alice: build/alice.o $(CROSS_OBJECTS)
	$(LD) $(LDFLAGS) $^ -o $@
build/bob: build/bob.o $(CROSS_OBJECTS)
	$(LD) $(LDFLAGS) $^ -o $@
build/%.o: %.c project.h Makefile
	mkdir -p build
	$(CC) $(CPPFLAGS) $(CFLAGS) -c $< -o $@
native: build/native/alice build/native/bob
build/native/alice: build/native/alice.o $(HOST_OBJECTS)
	$(HOST_CC) -fno-lto $^ -o $@
build/native/bob: build/native/bob.o $(HOST_OBJECTS)
	$(HOST_CC) -fno-lto $^ -o $@
build/native/%.o: %.c project.h Makefile
	mkdir -p build/native
	$(HOST_CC) $(CPPFLAGS) $(CFLAGS) -c $< -o $@
build/native/test_core: tests/test_core.c $(HOST_OBJECTS) project.h
	$(HOST_CC) $(CFLAGS) -I. $< $(HOST_OBJECTS) -o $@
check: native build/native/test_core
	./build/native/test_core
	python3 tests/test_network.py
clean:
	$(RM) -r build
