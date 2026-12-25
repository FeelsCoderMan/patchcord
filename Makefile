# Windows sets OS=Windows_NT by itself. TARGET=windows on Linux cross-compiles.
ifeq ($(OS),Windows_NT)
    HOST := windows
else
    HOST := linux
endif
TARGET ?= $(HOST)

BUILD_DIR      := build/$(TARGET)
RAYLIB_DIR     := $(BUILD_DIR)/raylib
RAYLIB_LIB     := $(RAYLIB_DIR)/src/libraylib.a
RAYLIB_ARCHIVE := build/raylib.tar.gz
RAYLIB_URL     := https://github.com/raysan5/raylib/archive/refs/tags/6.2.tar.gz
RAYLIB_SHA256  := df7a13129b1bec9e73a6962efff170beba310ee6eab8f94cd000b7316b4db5ee

CC     := clang
# -isystem hides warnings from raylib's header, not from our code.
CFLAGS := -std=c17 -O2 -g -Wall -Wextra -Wpedantic -Wshadow -Wconversion -Werror \
          -Isrc -isystem $(RAYLIB_DIR)/src

# Everything but the UI, so the tests can use it without raylib.
CORE_DIRS := src/app src/session src/transport src/platform
# Files ending in _linux.c or _windows.c are built only for that system.
CORE_SRC  := $(filter-out %_linux.c %_windows.c,$(wildcard $(CORE_DIRS:=/*.c))) \
             $(wildcard $(CORE_DIRS:=/*_$(TARGET).c))
SRC       := $(wildcard src/*.c) $(CORE_SRC)
HEADERS   := $(wildcard src/*.h $(CORE_DIRS:=/*.h) tests/*.h)

# Every tests/test_*.c is a program of its own.
TEST_DIR := $(BUILD_DIR)/tests

ifeq ($(TARGET),linux)
    # The app supports both and picks the right one when it starts.
    WAYLAND ?= TRUE
    X11     ?= TRUE

    APP          := $(BUILD_DIR)/patchcord
    # Shows the POSIX functions, which -std=c17 hides.
    CFLAGS       += -D_DEFAULT_SOURCE
    APP_LDFLAGS  := -lX11 -lm
    RAYLIB_FLAGS := PLATFORM_OS=LINUX GLFW_LINUX_ENABLE_WAYLAND=$(WAYLAND) GLFW_LINUX_ENABLE_X11=$(X11)
else ifeq ($(TARGET),windows)
    APP          := $(BUILD_DIR)/patchcord.exe
    EXE          := .exe
    # winpthread goes into the app itself, so it needs no DLL next to it.
    LDFLAGS      := -fuse-ld=lld -l:libwinpthread.a -lws2_32 -lshell32 -lole32 -luuid
    APP_LDFLAGS  := -mwindows -lopengl32 -lgdi32 -lwinmm
    RAYLIB_FLAGS := PLATFORM_OS=WINDOWS AR=llvm-ar

    ifeq ($(HOST),linux)
        # Tell clang where Fedora keeps the Windows headers and libraries.
        MINGW   := x86_64-w64-mingw32
        CC      += --target=$(MINGW) --sysroot=/usr/$(MINGW)/sys-root/mingw
        LDFLAGS += -L$(dir $(shell $(MINGW)-gcc -print-libgcc-file-name))
        RUNNER  := wine
    endif
else
    $(error TARGET must be linux or windows, not "$(TARGET)")
endif

TESTS := $(patsubst tests/%.c,$(TEST_DIR)/%$(EXE),$(wildcard tests/test_*.c))

.PHONY: build run test clean

build: $(APP)

run: build
	$(RUNNER) ./$(APP)

# Tests run inside their build folder, so the files they make stay out of the project.
test: $(TESTS)
	@cd $(TEST_DIR) && for test in $(notdir $(TESTS)); do \
		$(RUNNER) ./$$test || exit 1; echo "passed: $$test"; \
	done

clean:
	rm -rf build

$(APP): $(SRC) $(RAYLIB_LIB) $(HEADERS)
	$(CC) $(CFLAGS) $(SRC) $(RAYLIB_LIB) -o $@ $(LDFLAGS) $(APP_LDFLAGS)

$(TEST_DIR)/%$(EXE): tests/%.c $(CORE_SRC) $(HEADERS)
	mkdir -p $(@D)
	$(CC) $(CFLAGS) $< $(CORE_SRC) -o $@ $(LDFLAGS)

$(RAYLIB_LIB): $(RAYLIB_ARCHIVE)
	mkdir -p $(RAYLIB_DIR)
	tar xzf $< -C $(RAYLIB_DIR) --strip-components=1
	$(MAKE) -C $(RAYLIB_DIR)/src CC="$(CC)" $(RAYLIB_FLAGS)

# The hash makes sure we always get exactly the same source.
$(RAYLIB_ARCHIVE):
	mkdir -p $(@D)
	curl -sSfL $(RAYLIB_URL) -o $@.tmp
	echo "$(RAYLIB_SHA256)  $@.tmp" | sha256sum -c -
	mv $@.tmp $@
