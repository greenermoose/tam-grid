# tam-grid - terminal spreadsheet multitool
#
# Phase 0: strict C17 build linking libtam and libtam-tui statically, plus an
# ASan/UBSan unit-test harness. libtam 0.64.1 or later is discovered with
# `pkg-config libtam-tui`; set LIBTAM_PREFIX for a prefix outside pkg-config's
# default search path.

LUA      ?= lua5.5
TIMING   ?= 1
export TIMING

# The timer needs Lua 5.5 with the bit and ffi modules that tam-moon installs.
# Without them, or with "make MAKE_TIMER=", the same stages run without
# progress lines, times, stall checks or the block on sudo and pkexec in tests.
ifneq ($(origin MAKE_TIMER),command line)
MAKE_TIMER  := $(LUA) $(CURDIR)/tools/make-timer.lua
ifneq ($(shell TAM_MAKE_STAGE_WAIT_FILE= $(MAKE_TIMER) wait true >/dev/null 2>&1 && echo yes),yes)
MAKE_TIMER  :=
ifeq ($(MAKELEVEL),0)
$(warning no timing, stall checks or root block: $(LUA) cannot load bit and ffi; install tam-moon)
endif
endif
endif
RUN_SESSION  = $(if $(MAKE_TIMER),$(MAKE_TIMER) session,sh -c 'shift; exec "$$@"' _)
RUN_STAGE    = $(if $(MAKE_TIMER),$(MAKE_TIMER) run,sh -c 'shift; exec "$$@"' _)
RUN_EACH     = $(if $(MAKE_TIMER),$(MAKE_TIMER) each,sh -c 'shift; for c; do sh -c "$$c" || exit 1; done' _)
# Build stages use every CPU, or share the jobs of an outer "make -j".
JOBS        ?= $(shell nproc)
PAR          = $(if $(findstring jobserver,$(MAKEFLAGS)),,-j$(JOBS))

CC       ?= cc
CFLAGS   ?= -O2 -Wall -Wextra -Wpedantic -Werror -std=c17
CPPFLAGS += -D_POSIX_C_SOURCE=200809L -D_GNU_SOURCE -Isrc

# Development installs go to ~/.local (bin/tam-grid); override with PREFIX=...
ifndef PREFIX
  PREFIX := $(HOME)/.local
endif
BINDIR   ?= $(PREFIX)/bin

PKG_CONFIG ?= pkg-config
LIBTAM_MIN := 0.64.1
ifneq ($(LIBTAM_PREFIX),)
ifeq ($(wildcard $(LIBTAM_PREFIX)/lib/pkgconfig/libtam.pc),)
$(error LIBTAM_PREFIX=$(LIBTAM_PREFIX) has no lib/pkgconfig/libtam.pc)
endif
endif
PKG_CONFIG_PATH := $(if $(LIBTAM_PREFIX),$(LIBTAM_PREFIX)/lib/pkgconfig:)$(if $(PKG_CONFIG_PATH),$(PKG_CONFIG_PATH):)$(HOME)/.local/lib/pkgconfig
export PKG_CONFIG_PATH

ifeq ($(filter clean _clean uninstall _uninstall,$(MAKECMDGOALS)),)
LIBTAM_FOUND    := $(shell PKG_CONFIG_PATH="$(PKG_CONFIG_PATH)" $(PKG_CONFIG) --atleast-version=$(LIBTAM_MIN) libtam-tui 2>/dev/null && echo yes)
LIBTAM_CFLAGS   := $(if $(LIBTAM_FOUND),$(shell PKG_CONFIG_PATH="$(PKG_CONFIG_PATH)" $(PKG_CONFIG) --cflags libtam-tui))
LIBTAM_LIBS     := $(if $(LIBTAM_FOUND),$(shell PKG_CONFIG_PATH="$(PKG_CONFIG_PATH)" $(PKG_CONFIG) --libs libtam-tui))
LIBTAM_ARCHIVES := $(if $(LIBTAM_FOUND),$(shell PKG_CONFIG_PATH="$(PKG_CONFIG_PATH)" $(PKG_CONFIG) --variable=archives libtam-tui))
LIBTAM_ERROR    := $(if $(LIBTAM_FOUND),,$(PKG_CONFIG) cannot find libtam-tui $(LIBTAM_MIN) or later)
endif

LDFLAGS  ?=
LDLIBS   ?= -lm

TD_BUILD_ID := $(shell git -C $(CURDIR) describe --always --dirty 2>/dev/null)

BUILD     := build
BIN       := $(BUILD)/tam-grid
TEST_BIN  := $(BUILD)/test_tam-grid
PTY_BIN   := $(BUILD)/test_pty
BENCH_BIN := $(BUILD)/bench_tam-grid

SRC := src/arena.c src/val.c src/expr.c src/sheet.c src/csv.c src/json.c \
       src/formats.c src/options.c src/metasheets.c src/plot.c src/binds.c \
       src/ui.c src/clipboard.c src/cmdlog.c src/agg.c src/tam-grid.c
VERSION_FILE := VERSION
TD_VERSION := $(shell tr -d '[:space:]' < $(VERSION_FILE))
TD_VERSION_MAJOR := $(shell echo $(TD_VERSION) | cut -d. -f1)
TD_VERSION_MINOR := $(shell echo $(TD_VERSION) | cut -d. -f2)
TD_VERSION_PATCH := $(shell echo $(TD_VERSION) | cut -d. -f3)

src/version.h: $(VERSION_FILE)
	@{ \
	  echo '#ifndef TD_VERSION_H'; \
	  echo '#define TD_VERSION_H'; \
	  echo ''; \
	  echo '#define TD_VERSION_MAJOR $(TD_VERSION_MAJOR)'; \
	  echo '#define TD_VERSION_MINOR $(TD_VERSION_MINOR)'; \
	  echo '#define TD_VERSION_PATCH $(TD_VERSION_PATCH)'; \
	  echo '#define TD_VERSION_STRING "$(TD_VERSION)"'; \
	  echo ''; \
	  echo '#ifndef TD_BUILD_ID'; \
	  echo '#define TD_BUILD_ID ""'; \
	  echo '#endif'; \
	  echo ''; \
	  echo 'static inline const char *td_version(void)'; \
	  echo '{'; \
	  echo '    return TD_VERSION_STRING;'; \
	  echo '}'; \
	  echo ''; \
	  echo 'static inline const char *td_build_id(void)'; \
	  echo '{'; \
	  echo '    return TD_BUILD_ID;'; \
	  echo '}'; \
	  echo ''; \
	  echo '#endif /* TD_VERSION_H */'; \
	} > $@

OBJS      := $(SRC:src/%.c=$(BUILD)/obj/%.o)
TEST_SRCS := tests/test_main.c tests/test_arena.c tests/test_val.c \
             tests/test_expr.c tests/test_sheet.c tests/test_csv.c \
             tests/test_binds.c tests/test_ui.c tests/test_clipboard.c \
             tests/test_cmdlog.c tests/test_agg.c tests/test_metasheets.c \
             tests/test_plot.c tests/test_formats.c
TEST_OBJS := $(TEST_SRCS:tests/%.c=$(BUILD)/test/%.o) \
             $(SRC:src/%.c=$(BUILD)/test/src/%.o)
BENCH_OBJS := $(filter-out $(BUILD)/obj/tam-grid.o $(BUILD)/obj/ui.o $(BUILD)/obj/binds.o,$(OBJS)) \
              $(BUILD)/bench_obj/bench_tam_grid.o

TEST_CFLAGS  ?= -O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer
TEST_LDFLAGS ?= -fsanitize=address,undefined

CONFIG := $(CC)|$(CPPFLAGS)|$(CFLAGS)|$(TEST_CFLAGS)|$(TEST_LDFLAGS)|$(LDFLAGS)|$(LDLIBS)|$(LIBTAM_CFLAGS)|$(LIBTAM_LIBS)|$(PREFIX)

.PHONY: all _all command _command test _test smoke _smoke bench _bench bench-quick _bench-quick install _install uninstall _uninstall clean _clean libtam-check FORCE
.DEFAULT_GOAL := all

all:
	+@$(RUN_SESSION) "tam-grid: all" $(MAKE) --no-print-directory _all

_all:
	+@$(RUN_STAGE) "Build tam-grid" $(MAKE) $(PAR) --no-print-directory $(BIN)

command:
	+@$(RUN_SESSION) "tam-grid: command" $(MAKE) --no-print-directory _command

_command:
	+@$(RUN_STAGE) "Build tam-grid" $(MAKE) $(PAR) --no-print-directory $(BIN)

$(BUILD):
	mkdir -p $(BUILD)/obj $(BUILD)/test/src $(BUILD)/bench_obj

# Rebuild everything when the compiler, flags or install prefix change, but
# leave timestamps alone when the configuration is identical.
$(BUILD)/.flags: FORCE | $(BUILD)
	@printf '%s\n' '$(CONFIG)' | cmp -s - $@ || printf '%s\n' '$(CONFIG)' > $@

libtam-check:
ifneq ($(LIBTAM_ERROR),)
	@printf '%s\n' 'tam-grid: cannot build: $(LIBTAM_ERROR).' \
		'  Install libtam $(LIBTAM_MIN) or later first:   make -C <libtam checkout> install install-keymap PREFIX=<prefix>' \
		'  then let pkg-config see it:   export PKG_CONFIG_PATH=<prefix>/lib/pkgconfig' \
		'  or name the prefix:   make LIBTAM_PREFIX=<prefix>' >&2
	@exit 1
endif

# Only the program and benchmark report the Git identity.
IDENTITY_OBJS := $(BUILD)/obj/tam-grid.o $(BUILD)/obj/ui.o $(BUILD)/test/src/tam-grid.o $(BUILD)/test/src/ui.o $(BUILD)/bench_obj/bench_tam_grid.o
$(IDENTITY_OBJS): src/version.h $(BUILD)/.identity
$(IDENTITY_OBJS): private CPPFLAGS += -DTD_BUILD_ID=\"$(TD_BUILD_ID)\"

$(BUILD)/.identity: FORCE | $(BUILD)
	@printf '%s\n' '$(TD_BUILD_ID)' | cmp -s - $@ || printf '%s\n' '$(TD_BUILD_ID)' > $@

$(BIN) $(TEST_BIN) $(PTY_BIN) $(BENCH_BIN): $(LIBTAM_ARCHIVES)

-include $(OBJS:.o=.d) $(TEST_OBJS:.o=.d) $(BENCH_OBJS:.o=.d)

$(BUILD)/obj/%.o: src/%.c $(BUILD)/.flags | $(BUILD) libtam-check
	$(CC) $(CPPFLAGS) $(CFLAGS) $(LIBTAM_CFLAGS) -MMD -MP -c $< -o $@

$(BIN): $(OBJS) | $(BUILD)
	$(CC) $(OBJS) $(LDFLAGS) $(LIBTAM_LIBS) $(LDLIBS) -o $@

$(BUILD)/test/src/%.o: src/%.c $(BUILD)/.flags | $(BUILD) libtam-check
	$(CC) $(CPPFLAGS) $(CFLAGS) $(TEST_CFLAGS) $(LIBTAM_CFLAGS) \
		-DTD_TAM_GRID_NO_MAIN -MMD -MP -c $< -o $@

$(BUILD)/test/%.o: tests/%.c $(BUILD)/.flags | $(BUILD) libtam-check
	$(CC) $(CPPFLAGS) $(CFLAGS) $(TEST_CFLAGS) $(LIBTAM_CFLAGS) -MMD -MP -c $< -o $@

$(TEST_BIN): $(TEST_OBJS) | $(BUILD)
	$(CC) $(TEST_CFLAGS) $(TEST_LDFLAGS) $(TEST_OBJS) $(LDFLAGS) \
		$(LIBTAM_LIBS) $(LDLIBS) -o $@

$(PTY_BIN): tests/test_pty.c $(BUILD)/.flags | $(BUILD) libtam-check
	$(CC) $(CPPFLAGS) $(CFLAGS) $(TEST_CFLAGS) $(TEST_LDFLAGS) $(LIBTAM_CFLAGS) \
		$< $(LDFLAGS) $(LIBTAM_LIBS) $(LDLIBS) -lutil -o $@

test:
	+@$(RUN_SESSION) "tam-grid: test" $(MAKE) --no-print-directory _test

_test:
	+@$(RUN_STAGE) "Build unit tests" $(MAKE) $(PAR) --no-print-directory $(BIN) $(TEST_BIN) $(PTY_BIN)
	@$(RUN_STAGE) "Unit tests" env ASAN_OPTIONS=detect_leaks=1:abort_on_error=1 UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1 ./$(TEST_BIN)
	@$(RUN_STAGE) "PTY tests" env ASAN_OPTIONS=detect_leaks=1:abort_on_error=1 UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1 ./$(PTY_BIN) ./$(BIN)

smoke:
	+@$(RUN_SESSION) "tam-grid: smoke" $(MAKE) --no-print-directory _smoke

_smoke:
	+@$(RUN_STAGE) "Build tam-grid" $(MAKE) $(PAR) --no-print-directory $(BIN)
	@$(RUN_STAGE) "Smoke tests" sh tests/smoke.sh $(BIN)

$(BUILD)/bench_obj/%.o: bench/%.c $(BUILD)/.flags | $(BUILD) libtam-check
	@mkdir -p $(BUILD)/bench_obj
	$(CC) $(CPPFLAGS) $(CFLAGS) $(LIBTAM_CFLAGS) -MMD -MP -c $< -o $@

$(BENCH_BIN): $(BENCH_OBJS) | $(BUILD)
	$(CC) $(BENCH_OBJS) $(LDFLAGS) $(LIBTAM_LIBS) $(LDLIBS) -o $@

bench-quick:
	+@$(RUN_SESSION) "tam-grid: bench-quick" $(MAKE) --no-print-directory _bench-quick

_bench-quick:
	+@$(RUN_STAGE) "Build benchmarks" $(MAKE) $(PAR) --no-print-directory $(BIN) $(BENCH_BIN)
	@$(RUN_STAGE) "Quick benchmarks" ./$(BENCH_BIN) --quick

bench:
	+@$(RUN_SESSION) "tam-grid: bench" $(MAKE) --no-print-directory _bench

_bench:
	+@$(RUN_STAGE) "Build benchmarks" $(MAKE) $(PAR) --no-print-directory $(BIN) $(BENCH_BIN)
	@$(RUN_STAGE) "Full benchmarks" ./$(BENCH_BIN) --full

install:
	+@$(RUN_SESSION) "tam-grid: install" $(MAKE) --no-print-directory _install

_install:
	+@$(RUN_STAGE) "Build tam-grid" $(MAKE) $(PAR) --no-print-directory $(BIN)
	@$(RUN_STAGE) "Install tam-grid" sh -c 'install -d $(DESTDIR)$(BINDIR) && install -m 755 $(BIN) $(DESTDIR)$(BINDIR)/tam-grid'

uninstall:
	+@$(RUN_SESSION) "tam-grid: uninstall" $(MAKE) --no-print-directory _uninstall

_uninstall:
	@$(RUN_STAGE) "Uninstall tam-grid" rm -f $(DESTDIR)$(BINDIR)/tam-grid

clean:
	+@$(RUN_SESSION) "tam-grid: clean" $(MAKE) --no-print-directory _clean

_clean:
	@$(RUN_STAGE) "Remove build output" rm -rf $(BUILD)

FORCE:
