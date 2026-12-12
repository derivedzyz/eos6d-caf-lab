# SPDX-License-Identifier: GPL-2.0-or-later
CC ?= cc
CFLAGS ?= -O2 -Wall -Wextra
EXE :=
ifeq ($(OS),Windows_NT)
EXE := .exe
endif
HEADERS := $(wildcard include/*.h)
TESTS := $(addprefix build/test_,core$(EXE) service$(EXE) app$(EXE))

.PHONY: test
test: $(TESTS)
	@set -e; for program in $(TESTS); do "./$$program"; done

build:
	mkdir -p $@

build/test_core$(EXE): tests/test_core.c $(HEADERS) | build
	$(CC) $(CPPFLAGS) $(CFLAGS) -std=c99 -UNDEBUG -Iinclude $< $(LDFLAGS) -o $@

build/test_service$(EXE): tests/test_service.c src/caf6_service.c $(HEADERS) | build
	$(CC) $(CPPFLAGS) $(CFLAGS) -std=c99 -UNDEBUG -Wno-unused-function -Iinclude $(filter %.c,$^) $(LDFLAGS) -o $@

build/test_app$(EXE): tests/test_app.c src/caf6_app.c src/caf6_service.c $(HEADERS) | build
	$(CC) $(CPPFLAGS) $(CFLAGS) -std=c99 -UNDEBUG -Wno-unused-function -Iinclude $(filter %.c,$^) $(LDFLAGS) -o $@

.PHONY: benchmark
benchmark: build/compare_video$(EXE)
	@./$<

build/compare_video$(EXE): tests/compare_video.c src/caf6_service.c $(HEADERS) | build
	@$(CC) $(CPPFLAGS) $(CFLAGS) -std=c99 -UNDEBUG -Wno-unused-function -Iinclude $(filter %.c,$^) $(LDFLAGS) -o $@
