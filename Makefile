# Flashcard engine build.
#
# GUI app (the actual deliverable):
#   make app-windows      -- icx, targeting x86_64-w64-mingw32
#   make app-windows-gcc  -- x86_64-w64-mingw32-gcc fallback
#
# Storage/scheduling benchmark CLI (dev tool, not the app):
#   make test              -- native Linux build + run at N=5,000,000
#   make bench-windows      -- icx, same target triple
#   make bench-windows-gcc  -- mingw-gcc fallback
#
# Both Windows paths need mingw-w64's headers/CRT/linker on the build
# machine (icx is Clang-based and cross-compiles fine against them),
# plus lld for the ThinLTO build (icx/Clang can't hand LLVM bitcode to
# GNU ld), plus windres (resource compiler, for the app's ComCtl32-v6
# manifest -- see app.manifest) and comctl32 (for the deck ListView):
#
#   pacman -S mingw-w64-gcc lld
#
# `mingw-w64-gcc` pulls in headers/crt/binutils/winpthreads as
# dependencies even though app-windows/bench-windows don't invoke gcc
# themselves -- that's just the easiest way to get all of them,
# including windres. If `icx --target=x86_64-w64-mingw32` doesn't find
# the sysroot on its own, point it at one explicitly
# (--sysroot=/usr/x86_64-w64-mingw32 is where pacman puts it).

CC_NATIVE  ?= icx
CC_WIN     ?= clang
CC_WIN_GCC ?= x86_64-w64-mingw32-gcc
WINDRES    ?= x86_64-w64-mingw32-windres

WIN_TARGET = x86_64-w64-mingw32
CFLAGS     = -std=c11 -Wall -Wextra -Iinclude

# Release flags for the icx/Clang-family Windows builds (bench-windows,
# app-windows). Empirically verified, not just accepted by the driver --
# compiled and actually run under Wine (see README): correctness held
# and random-lookup latency dropped from ~40ns to ~17ns avg vs. the
# plain -O2 build. Native and the *-gcc fallback targets deliberately
# stay off this list -- see the notes below each block.
WIN_OPT_FLAGS = \
    -O3 \
    -flto=thin \
    -ffp-contract=fast \
    -funroll-loops -falign-loops=32 -mbranches-within-32B-boundaries \
    -fomit-frame-pointer -momit-leaf-frame-pointer \
    -ffunction-sections -fdata-sections \
    -fno-stack-protector -fcf-protection=none \
    -fno-asynchronous-unwind-tables

# -fno-asynchronous-unwind-tables is the one flag here I'd flag for
# awareness rather than just apply: on x64 Windows, unwind data
# (.pdata/.xdata) isn't only a debugging nicety the way it is on Linux
# C -- it's how SEH and the OS's own stack walking (crash dumps, Watson,
# any hardware exception) unwind the stack, and the ABI expects
# non-leaf functions to carry it. clang/mingw kept emitting correct,
# working binaries with this flag in every test I ran here, for this
# codebase (no SEH, no alloca, no C++ exceptions) -- but that's this
# codebase, not a guarantee for arbitrary future additions to it. If
# you ever add SEH (__try/__except) or start seeing broken stack traces
# in Windows crash dumps, this is the first flag to suspect and drop.
#
# -fno-stack-protector and -fcf-protection=none trade away stack-canary
# and CET/shadow-stack instrumentation for a small speed/size win --
# real hardening features, not free performance; worth knowing what's
# being turned off even though it compiled and ran clean here.

# -flto=thin is Clang/icx spelling; plain gcc (mingw-w64-gcc included)
# only understands -flto. Native and the *-gcc fallback targets don't
# use WIN_OPT_FLAGS above at all: native is a throwaway dev/test binary
# where -O2 and a fast build matter more than shaving nanoseconds, and
# several of those flags (thin LTO, the branch-alignment/CET flags) are
# Clang-specific or behave differently under GCC, so the fallback path
# stays on its own simpler, separately-verified flag set rather than
# inheriting flags it wasn't tested against.
LTO_GCC     = -flto
WIN_LDFLAGS = -fuse-ld=lld -static -static-libgcc -Wl,--gc-sections
APP_LIBS    = -lcomctl32 -mwindows

SRC_ENGINE   = store.c scheduler.c
SRC_BENCH    = test_bench.c
SRC_APP      = ui_common.c ui_main.c ui_review.c ui_add_card.c ui_new_deck.c app_main.c
SRC_POSIX    = platform_posix.c
SRC_WIN32    = platform_win32.c

BUILD = build

.PHONY: all native test bench-windows bench-windows-gcc app-windows app-windows-gcc clean

all: native

# --- native dev/test loop ---

native: $(BUILD)/flashcards_test
	@echo "built $(BUILD)/flashcards_test (Linux -- dev/test only, not the shipped artifact)"

test: native
	./$(BUILD)/flashcards_test 5000000 ./fc_test_data

$(BUILD)/flashcards_test: $(SRC_ENGINE) $(SRC_BENCH) $(SRC_POSIX)
	@mkdir -p $(BUILD)
	$(CC_NATIVE) $(CFLAGS) -O2 $^ -o $@

# --- benchmark CLI, Windows target ---

bench-windows: $(BUILD)/flashcards_bench.exe
	@echo "built $(BUILD)/flashcards_bench.exe via $(CC_WIN) --target=$(WIN_TARGET)"

$(BUILD)/flashcards_bench.exe: $(SRC_ENGINE) $(SRC_BENCH) $(SRC_WIN32)
	@mkdir -p $(BUILD)
	$(CC_WIN) --target=$(WIN_TARGET) \
	          $(CFLAGS) \
	          $(WIN_OPT_FLAGS) \
	          $^ \
	          -o $@ \
	          $(WIN_LDFLAGS)

bench-windows-gcc: $(BUILD)/flashcards_bench_gcc.exe
	@echo "built $(BUILD)/flashcards_bench_gcc.exe via $(CC_WIN_GCC) (fallback toolchain)"

$(BUILD)/flashcards_bench_gcc.exe: $(SRC_ENGINE) $(SRC_BENCH) $(SRC_WIN32)
	@mkdir -p $(BUILD)
	$(CC_WIN_GCC) $(CFLAGS) -O2 $(LTO_GCC) -static -static-libgcc $^ -o $@

# --- the GUI app, Windows target ---

$(BUILD)/app_rc.o: app.rc app.manifest
	@mkdir -p $(BUILD)
	$(WINDRES) app.rc -O coff -o $@

app-windows: $(BUILD)/flashcards.exe
	@echo "built $(BUILD)/flashcards.exe via $(CC_WIN) --target=$(WIN_TARGET)"

$(BUILD)/flashcards.exe: $(SRC_ENGINE) $(SRC_APP) $(SRC_WIN32) $(BUILD)/app_rc.o
	@mkdir -p $(BUILD)
	$(CC_WIN) --target=$(WIN_TARGET) \
	          $(CFLAGS) \
	          $(WIN_OPT_FLAGS) \
	          $^ \
	          -o $@ \
	          $(WIN_LDFLAGS) $(APP_LIBS)

app-windows-gcc: $(BUILD)/flashcards_gcc.exe
	@echo "built $(BUILD)/flashcards_gcc.exe via $(CC_WIN_GCC) (fallback toolchain)"

$(BUILD)/flashcards_gcc.exe: $(SRC_ENGINE) $(SRC_APP) $(SRC_WIN32) $(BUILD)/app_rc.o
	@mkdir -p $(BUILD)
	$(CC_WIN_GCC) $(CFLAGS) -O2 $(LTO_GCC) -static -static-libgcc $^ $(APP_LIBS) -o $@

clean:
	rm -rf $(BUILD) fc_test_data flashcard_data
