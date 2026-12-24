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
          -isystem $(RAYLIB_DIR)/src
SRC    := $(wildcard src/*.c)

ifeq ($(TARGET),linux)
    # The app supports both and picks the right one when it starts.
    WAYLAND ?= TRUE
    X11     ?= TRUE

    APP          := $(BUILD_DIR)/patchcord
    LDFLAGS      := -lX11 -lm
    RAYLIB_FLAGS := PLATFORM_OS=LINUX GLFW_LINUX_ENABLE_WAYLAND=$(WAYLAND) GLFW_LINUX_ENABLE_X11=$(X11)
else ifeq ($(TARGET),windows)
    APP          := $(BUILD_DIR)/patchcord.exe
    LDFLAGS      := -fuse-ld=lld -mwindows -lopengl32 -lgdi32 -lwinmm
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

.PHONY: build run clean

build: $(APP)

run: build
	$(RUNNER) ./$(APP)

clean:
	rm -rf build

$(APP): $(SRC) $(RAYLIB_LIB)
	$(CC) $(CFLAGS) $^ -o $@ $(LDFLAGS)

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
