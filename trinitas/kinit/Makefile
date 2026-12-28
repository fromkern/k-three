# SPDX-License-Identifier: EUPL-1.2
CC ?= cc
CFLAGS ?= -O2
WARN = -std=c11 -Wall -Wextra -Wpedantic -Werror
CPPFLAGS += -Iinclude
export TMPDIR := $(abspath build/tmp)
CORE = src/config.c src/dependency.c src/lifecycle.c src/engine.c
TESTS = config unit_file lifecycle logging_ipc process engine
.PHONY: all test debug native clean prepare
all: build/kinit-check build/kctl
prepare:
	mkdir -p build/logs build/tmp
build/kinit-check: $(CORE) src/main.c $(wildcard include/*.h) | prepare
	$(CC) $(CPPFLAGS) $(CFLAGS) $(WARN) $(CORE) src/main.c -o $@
build/kctl: src/ipc.c kctl/main.c include/ipc.h | prepare
	$(CC) $(CPPFLAGS) $(CFLAGS) $(WARN) src/ipc.c kctl/main.c -o $@
test: all
	python3 tests/run_host.py
debug:
	python3 tests/run_host.py --sanitize
native:
	python3 tests/run_native.py
clean:
	rm -rf build
