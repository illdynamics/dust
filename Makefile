# Dust canonical seed build. C11 + Make only; no Rust/Cargo/.NET path.
CC ?= cc
BUILD_DIR ?= build
VERSION := $(strip $(shell cat VERSION 2>/dev/null))
ifeq ($(VERSION),)
VERSION := 0.1.0-alpha
endif
CPPFLAGS ?= -I bootstrap/c11/include
CPPFLAGS += -DDUST_VERSION='"$(VERSION)"'
CFLAGS ?= -std=c11 -O2 -g -Wall -Wextra -Wpedantic -Werror
LDFLAGS ?=
LDLIBS ?=
DEPFLAGS ?= -MMD -MP
TEST_FILTER ?=
PREFIX ?= /usr/local
DESTDIR ?=

SRC_DIR := bootstrap/c11/src
SEED_SRC := $(wildcard $(SRC_DIR)/*.c)
LIB_SRC := $(filter-out $(SRC_DIR)/main.c,$(SEED_SRC))
LIB_OBJ := $(patsubst $(SRC_DIR)/%.c,$(BUILD_DIR)/obj/%.o,$(LIB_SRC))
MAIN_OBJ := $(BUILD_DIR)/obj/main.o
BIN := $(BUILD_DIR)/dustc-bootstrap
UNAME_S := $(shell uname -s 2>/dev/null | tr '[:upper:]' '[:lower:]')
UNAME_M := $(shell uname -m 2>/dev/null)
ifeq ($(UNAME_S),)
UNAME_S := unknown
endif
ifeq ($(UNAME_M),)
UNAME_M := unknown
endif
DIST_NAME := dust-$(VERSION)-$(UNAME_S)-$(UNAME_M)
DIST_TARBALL := $(BUILD_DIR)/$(DIST_NAME).tar.gz
STAGE_DIR := $(abspath $(BUILD_DIR)/dist/stage)

TEST_SRC := $(wildcard tests/unit/test_*.c)
TEST_BIN := $(patsubst tests/unit/%.c,$(BUILD_DIR)/tests/%,$(TEST_SRC))

.PHONY: all bootstrap test test-sanitize fuzz-smoke check-independence check-offline check-runtime-profile check-alloc-profile check-freestanding check-std-profile check-cross-freestanding install dist lint help
all: bootstrap

bootstrap: $(BIN)

install: bootstrap
	@PREFIX="$(PREFIX)" DESTDIR="$(DESTDIR)" BIN="$(abspath $(BIN))" \
		sh scripts/install.sh

dist: bootstrap
	@rm -rf "$(BUILD_DIR)/dist"
	@$(MAKE) --no-print-directory install DESTDIR="$(STAGE_DIR)" \
		PREFIX="$(PREFIX)" BIN="$(abspath $(BIN))"
	@tar -czf "$(DIST_TARBALL)" -C "$(STAGE_DIR)" .
	@printf 'dist: %s\n' "$(DIST_TARBALL)"

$(BIN): $(LIB_OBJ) $(MAIN_OBJ)
	@mkdir -p $(dir $@)
	$(CC) $(LDFLAGS) $(LIB_OBJ) $(MAIN_OBJ) $(LDLIBS) -o $@

$(BUILD_DIR)/obj/%.o: $(SRC_DIR)/%.c VERSION
	@mkdir -p $(dir $@)
	$(CC) $(CPPFLAGS) $(CFLAGS) $(DEPFLAGS) -c $< -o $@

$(BUILD_DIR)/tests/%: tests/unit/%.c $(LIB_OBJ)
	@mkdir -p $(dir $@)
	$(CC) $(CPPFLAGS) $(CFLAGS) $(DEPFLAGS) $< $(LIB_OBJ) $(LDFLAGS) $(LDLIBS) -o $@

-include $(LIB_OBJ:.o=.d) $(MAIN_OBJ:.o=.d) $(TEST_BIN:=.d)

test: bootstrap $(TEST_BIN)
	@set -eu; \
	total=0; failed=0; ran=0; \
	for t in $(TEST_BIN); do \
		name=$$(basename $$t); \
		case "$(TEST_FILTER)" in \
			""|*"$$name"*) ;; \
			*) continue ;; \
		esac; \
		ran=$$((ran + 1)); \
		total=$$((total + 1)); \
		if $$t; then :; else failed=$$((failed + 1)); fi; \
	done; \
	if [ "$(TEST_FILTER)" = "" ] || printf '%s' "$(TEST_FILTER)" | grep -q cli; then \
		total=$$((total + 1)); ran=$$((ran + 1)); \
		if tests/cli/run.sh "$(BIN)"; then :; else failed=$$((failed + 1)); fi; \
	fi; \
	if [ "$(TEST_FILTER)" = "" ] || printf '%s' "$(TEST_FILTER)" | grep -q e2e; then \
		total=$$((total + 1)); ran=$$((ran + 1)); \
		if tests/e2e/run.sh "$(BIN)"; then :; else failed=$$((failed + 1)); fi; \
	fi; \
	if [ "$(TEST_FILTER)" = "" ] || printf '%s' "$(TEST_FILTER)" | grep -q fuzz; then \
		total=$$((total + 1)); ran=$$((ran + 1)); \
		if tests/fuzz/run.sh "$(BIN)" 40; then :; else failed=$$((failed + 1)); fi; \
	fi; \
	if [ "$(TEST_FILTER)" = "" ] || printf '%s' "$(TEST_FILTER)" | grep -q bootstrap; then \
		total=$$((total + 1)); ran=$$((ran + 1)); \
		if tests/bootstrap/run.sh "$(BIN)"; then :; else failed=$$((failed + 1)); fi; \
	fi; \
	if [ "$(TEST_FILTER)" = "" ] || printf '%s' "$(TEST_FILTER)" | grep -q runtime; then \
		total=$$((total + 1)); ran=$$((ran + 1)); \
		if scripts/check-core-profile.sh "$(BIN)"; then :; else failed=$$((failed + 1)); fi; \
		total=$$((total + 1)); ran=$$((ran + 1)); \
		if scripts/check-alloc-profile.sh "$(BIN)"; then :; else failed=$$((failed + 1)); fi; \
		total=$$((total + 1)); ran=$$((ran + 1)); \
		if scripts/check-freestanding.sh "$(BIN)"; then :; else failed=$$((failed + 1)); fi; \
		total=$$((total + 1)); ran=$$((ran + 1)); \
		if scripts/check-std-profile.sh "$(BIN)"; then :; else failed=$$((failed + 1)); fi; \
		total=$$((total + 1)); ran=$$((ran + 1)); \
		if scripts/check-cross-freestanding.sh "$(BIN)"; then :; else failed=$$((failed + 1)); fi; \
	fi; \
	if [ $$ran -eq 0 ]; then echo "test: no tests matched TEST_FILTER=$(TEST_FILTER)" >&2; exit 1; fi; \
	echo "test summary: $$((total - failed))/$$total suites passed"; \
	test $$failed -eq 0

test-sanitize:
	@mkdir -p $(BUILD_DIR)
	@printf '%s\n' 'int main(void) { return 0; }' > $(BUILD_DIR)/sanitize-probe.c
	@if $(CC) -std=c11 -fsanitize=address,undefined $(BUILD_DIR)/sanitize-probe.c -o $(BUILD_DIR)/sanitize-probe >/dev/null 2>&1; then \
		$(MAKE) BUILD_DIR=$(BUILD_DIR)/sanitize \
			CFLAGS="$(CFLAGS) -fsanitize=address,undefined -fno-omit-frame-pointer" \
			LDFLAGS="$(LDFLAGS) -fsanitize=address,undefined" test; \
	else \
		echo "test-sanitize: SKIP (host C compiler cannot link ASan/UBSan runtime)"; \
		if [ "$(SANITIZER_REQUIRE)" = "1" ]; then exit 1; fi; \
	fi

fuzz-smoke: bootstrap
	@tests/fuzz/run.sh "$(BIN)" 40

check-independence: check-offline
	scripts/check-independence.sh

check-offline:
	scripts/check-offline.sh

check-runtime-profile: bootstrap
	scripts/check-core-profile.sh "$(BIN)"
	scripts/check-freestanding.sh "$(BIN)"
	scripts/check-alloc-profile.sh "$(BIN)"
	scripts/check-std-profile.sh "$(BIN)"
	scripts/check-cross-freestanding.sh "$(BIN)"

check-freestanding: bootstrap
	scripts/check-freestanding.sh "$(BIN)"

check-std-profile: bootstrap
	scripts/check-std-profile.sh "$(BIN)"

check-cross-freestanding: bootstrap
	scripts/check-cross-freestanding.sh "$(BIN)"

check-alloc-profile: bootstrap
	scripts/check-alloc-profile.sh "$(BIN)"

lint: bootstrap
	@echo "lint: strict C11 warning build passed"

help:
	@printf '%s\n' \
		'make CC=cc bootstrap        Build build/dustc-bootstrap' \
		'make CC=cc test             Build and run all tests' \
		'make CC=cc install          Install to PREFIX (default /usr/local)' \
		'make CC=cc dist             Build an installable release tarball' \
		'make test TEST_FILTER=lexer Run matching unit tests (+ CLI if filter mentions cli)' \
		'make test-sanitize          GCC ASan/UBSan build and test' \
		'make check-independence     Scan active graph for prohibited/online dependencies' \
		'make check-offline           Enforce offline/vendor (no network fetcher) policy' \
		'make check-freestanding    Audit CORE undefined symbols + link/run hooks' \
		'make check-runtime-profile Audit core/alloc/freestanding/std/cross profiles' \
		'make check-alloc-profile    Audit alloc profile + allocator interface' \
		'make check-std-profile      Audit std profile (libc) links/runs' \
		'make check-cross-freestanding Audit aarch64 freestanding cross-build'
