# Windows sets OS=Windows_NT by itself. TARGET=windows on Linux cross-compiles.
ifeq ($(OS),Windows_NT)
    HOST := windows
else
    HOST := linux
endif
TARGET ?= $(HOST)

# Uses all processor cores. "make clean build" must still clean first.
ifeq ($(filter clean clean-all,$(MAKECMDGOALS)),)
    MAKEFLAGS += -j$(shell nproc)
else
    .NOTPARALLEL:
endif

BUILD_DIR      := build/$(TARGET)
RAYLIB_DIR     := $(BUILD_DIR)/raylib
RAYLIB_LIB     := $(RAYLIB_DIR)/src/libraylib.a
RAYLIB_ARCHIVE := build/raylib.tar.gz
RAYLIB_URL     := https://github.com/raysan5/raylib/archive/refs/tags/6.2.tar.gz
RAYLIB_SHA256  := df7a13129b1bec9e73a6962efff170beba310ee6eab8f94cd000b7316b4db5ee

SODIUM_DIR     := $(BUILD_DIR)/libsodium
SODIUM_LIB     := $(SODIUM_DIR)/lib/libsodium.a
SODIUM_ARCHIVE := build/libsodium.tar.gz
SODIUM_URL     := https://github.com/jedisct1/libsodium/releases/download/1.0.23-RELEASE/libsodium-1.0.23.tar.gz
SODIUM_SHA256  := 7a43b97568d3a6b6dbfe1ccef8f13a7a0a04d8ec06499c0353014d5bfe47adf4
SODIUM_FLAGS   := --disable-shared --enable-static --disable-dependency-tracking

VPX_DIR        := $(BUILD_DIR)/libvpx
VPX_LIB        := $(VPX_DIR)/libvpx.a
VPX_ARCHIVE    := build/libvpx.tar.gz
VPX_URL        := https://github.com/webmproject/libvpx/archive/refs/tags/v1.17.0.tar.gz
VPX_SHA256     := 1020f184046187baa2985dbde38e0691f49c44088bca7a1842b0236c6081dc0a
# Only VP8, and only the library.
VPX_FLAGS      := --as=nasm --disable-vp9 --disable-examples --disable-tools --disable-docs \
                  --disable-unit-tests --disable-webm-io --disable-libyuv

# What the app and the tests link with. Only the app also needs raylib.
CORE_LIBS := $(SODIUM_LIB) $(VPX_LIB)
LIBS      := $(RAYLIB_LIB) $(CORE_LIBS)

CC     := clang
# -isystem hides warnings from library headers, not from our code.
CFLAGS := -std=c17 -O2 -g -Wall -Wextra -Wpedantic -Wshadow -Wconversion -Werror \
          -Isrc -isystem $(RAYLIB_DIR)/src -isystem $(SODIUM_DIR)/include -DSODIUM_STATIC \
          -isystem $(VPX_DIR)
# Paths in #embed start at the project folder.
CFLAGS += --embed-dir=.

# The UI needs raylib.
UI_DIRS := src src/ui
# Everything but the UI, so the tests can use it without raylib.
CORE_DIRS := src/app src/session src/transport src/platform
# Files ending in _linux.c or _windows.c are built only for that system.
CORE_SRC  := $(filter-out %_linux.c %_windows.c,$(wildcard $(CORE_DIRS:=/*.c))) \
             $(wildcard $(CORE_DIRS:=/*_$(TARGET).c))
SRC       := $(wildcard $(UI_DIRS:=/*.c)) $(CORE_SRC)
HEADERS   := $(wildcard $(UI_DIRS:=/*.h) $(CORE_DIRS:=/*.h) tests/*.h)

# src/ui/text.c puts it into the app.
FONTS := assets/Commissioner-Regular.ttf assets/Commissioner-Bold.ttf

# Also the files of the other system.
ALL_FILES := $(HEADERS) $(wildcard $(UI_DIRS:=/*.c) $(CORE_DIRS:=/*.c) tests/*.c)

# Every tests/test_*.c is a program of its own.
TEST_DIR := $(BUILD_DIR)/tests

PACKAGE_DIR := $(BUILD_DIR)/package/patchcord

# Every source file is compiled once, for the app and all tests.
OBJ_DIR  := $(BUILD_DIR)/obj
OBJ      := $(SRC:src/%.c=$(OBJ_DIR)/%.o)
CORE_OBJ := $(CORE_SRC:src/%.c=$(OBJ_DIR)/%.o)

ifeq ($(TARGET),linux)
    # The app supports both and picks the right one when it starts.
    WAYLAND ?= TRUE
    X11     ?= TRUE

    APP          := $(BUILD_DIR)/patchcord
    # Shows the POSIX functions, which -std=c17 hides.
    CFLAGS       += -D_DEFAULT_SOURCE
    # Pixels of the screen come through PipeWire.
    CFLAGS       += -isystem /usr/include/pipewire-0.3 -isystem /usr/include/spa-0.2
    # libsystemd has sd-bus, which talks to the desktop. libcurl asks for updates.
    LDFLAGS      := -lm -lsystemd -lpipewire-0.3 -lcurl
    APP_LDFLAGS  := -lX11
    VPX_FLAGS    += --target=x86_64-linux-gcc
    RAYLIB_FLAGS := PLATFORM_OS=LINUX GLFW_LINUX_ENABLE_WAYLAND=$(WAYLAND) GLFW_LINUX_ENABLE_X11=$(X11)
    # For the icon and the menu of the desktop.
    PACKAGE_FILES := assets/patchcord.desktop assets/patchcord.png
else ifeq ($(TARGET),windows)
    APP          := $(BUILD_DIR)/patchcord.exe
    # The icon.
    RESOURCES    := $(OBJ_DIR)/patchcord.res
    EXE          := .exe
    # winpthread goes into the app itself, so it needs no DLL next to it.
    LDFLAGS      := -fuse-ld=lld -l:libwinpthread.a -lws2_32 -lshell32 -lole32 -luuid \
                    -ld3d11 -ldxgi -lruntimeobject -lwinhttp
    APP_LDFLAGS  := -mwindows -lopengl32 -lgdi32 -lwinmm
    # raylib cuts the paths of dropped files at 260 bytes here. This is PATH_SIZE in path.h.
    RAYLIB_FLAGS := PLATFORM_OS=WINDOWS AR=llvm-ar CUSTOM_CFLAGS=-DMAX_FILEPATH_LENGTH=4096
    VPX_FLAGS    += --target=x86_64-win64-gcc

    ifeq ($(HOST),linux)
        # Tell clang where Fedora keeps the Windows headers and libraries.
        MINGW   := x86_64-w64-mingw32
        CC      += --target=$(MINGW) --sysroot=/usr/$(MINGW)/sys-root/mingw
        LDFLAGS += -L$(dir $(shell $(MINGW)-gcc -print-libgcc-file-name))
        RUNNER  := wine

        SODIUM_FLAGS += --host=$(MINGW) AR=llvm-ar RANLIB=llvm-ranlib LDFLAGS="$(LDFLAGS)"
        VPX_ENV      := AR=llvm-ar NM=llvm-nm STRIP=llvm-strip LDFLAGS="$(LDFLAGS)"
    endif
else
    $(error TARGET must be linux or windows, not "$(TARGET)")
endif

TESTS := $(patsubst tests/%.c,$(TEST_DIR)/%$(EXE),$(wildcard tests/test_*.c))

# Finds memory errors and undefined behaviour while the tests run.
SANITIZE_FLAGS := -fsanitize=address,undefined -fno-sanitize-recover=all

.PHONY: build run test install package sanitize lint format clean clean-all

build: $(APP)

run: build
	$(RUNNER) ./$(APP)

# Tests run inside their build folder, so the files they make stay out of the project.
test: $(TESTS)
	@cd $(TEST_DIR) && for test in $(notdir $(TESTS)); do \
		$(RUNNER) ./$$test || exit 1; echo "passed: $$test"; \
	done

# Where make install puts the app: for one user without sudo, or for all with PREFIX=/usr/local.
PREFIX ?= $(HOME)/.local

install: build
ifneq ($(TARGET),linux)
	$(error make install works only on Linux)
endif
	install -D $(APP) $(PREFIX)/bin/patchcord
	install -Dm644 assets/patchcord.desktop $(PREFIX)/share/applications/patchcord.desktop
	install -Dm644 assets/patchcord.png $(PREFIX)/share/icons/hicolor/256x256/apps/patchcord.png

# The folder that people download: the app and the licenses of everything in it.
package: build
	rm -rf $(PACKAGE_DIR)
	mkdir -p $(PACKAGE_DIR)/licenses
	cp $(APP) README.md LICENSE $(PACKAGE_FILES) $(PACKAGE_DIR)/
	cp assets/Commissioner-OFL.txt $(PACKAGE_DIR)/licenses/
	cp $(RAYLIB_DIR)/LICENSE $(PACKAGE_DIR)/licenses/raylib.txt
	cp $(SODIUM_DIR)/source/LICENSE $(PACKAGE_DIR)/licenses/libsodium.txt
	cat $(VPX_DIR)/LICENSE $(VPX_DIR)/PATENTS > $(PACKAGE_DIR)/licenses/libvpx.txt

# Builds the tests again in their own folder. The libraries come first, without these flags.
sanitize: $(LIBS)
ifneq ($(TARGET),linux)
	$(error make sanitize works only on Linux)
endif
	$(MAKE) test TEST_DIR=$(BUILD_DIR)/sanitized OBJ_DIR=$(BUILD_DIR)/sanitized/obj \
		CFLAGS="$(CFLAGS) $(SANITIZE_FLAGS)"

# The settings are in .clang-tidy and .clang-format. The libraries are needed for their headers.
lint: $(LIBS)
	clang-format --dry-run --Werror $(ALL_FILES)
	clang-tidy --quiet $(SRC) $(wildcard tests/*.c) -- $(filter-out clang,$(CC)) $(CFLAGS)

format:
	clang-format -i $(ALL_FILES)

# Keeps the libraries, because they take minutes on Windows and do not change.
clean:
	rm -rf $(APP) $(OBJ_DIR) $(TEST_DIR) $(BUILD_DIR)/sanitized $(BUILD_DIR)/package

clean-all:
	rm -rf build

$(APP): $(OBJ) $(RESOURCES) $(LIBS)
	$(CC) $(CFLAGS) $(OBJ) $(RESOURCES) $(LIBS) -o $@ $(LDFLAGS) $(APP_LDFLAGS)

# The libraries come first, because their headers are needed.
$(OBJ_DIR)/%.o: src/%.c Makefile | $(LIBS)
	mkdir -p $(@D)
	$(CC) $(CFLAGS) -MMD -MP -c $< -o $@

$(OBJ_DIR)/ui/text.o: $(FONTS)

$(OBJ_DIR)/patchcord.res: assets/patchcord.rc assets/patchcord.ico
	mkdir -p $(@D)
	llvm-rc -no-preprocess -fo $@ $<

# Written by -MMD: the headers that each file includes.
-include $(OBJ:.o=.d)

$(TEST_DIR)/%$(EXE): tests/%.c $(CORE_OBJ) $(CORE_LIBS) $(HEADERS)
	mkdir -p $(@D)
	$(CC) $(CFLAGS) $< $(CORE_OBJ) $(CORE_LIBS) -o $@ $(LDFLAGS)

# raylib gives its window no name on Wayland, so the desktop could not find the icon.
APP_ID_LINE := glfwWindowHintString(GLFW_WAYLAND_APP_ID, "patchcord");
RAYLIB_GLFW := $(RAYLIB_DIR)/src/platforms/rcore_desktop_glfw.c

$(RAYLIB_LIB): $(RAYLIB_ARCHIVE)
	mkdir -p $(RAYLIB_DIR)
	tar xzf $< -C $(RAYLIB_DIR) --strip-components=1
	sed -i 's/^ *glfwDefaultWindowHints();/&$(APP_ID_LINE)/' $(RAYLIB_GLFW)
	grep -qF '$(APP_ID_LINE)' $(RAYLIB_GLFW)
	$(MAKE) -C $(RAYLIB_DIR)/src CC="$(CC)" $(RAYLIB_FLAGS)

$(SODIUM_LIB): $(SODIUM_ARCHIVE)
	mkdir -p $(SODIUM_DIR)/source
	tar xzf $< -C $(SODIUM_DIR)/source --strip-components=1
	cd $(SODIUM_DIR)/source && ./configure CC="$(CC)" --prefix="$(abspath $(SODIUM_DIR))" $(SODIUM_FLAGS)
	$(MAKE) -C $(SODIUM_DIR)/source install

# Without LD it links with gcc. Only libvpx.a, because the rest needs a C++ compiler.
$(VPX_LIB): $(VPX_ARCHIVE)
	mkdir -p $(VPX_DIR)
	tar xzf $< -C $(VPX_DIR) --strip-components=1
	cd $(VPX_DIR) && CC="$(CC)" LD="$(CC)" $(VPX_ENV) ./configure $(VPX_FLAGS)
	$(MAKE) -C $(VPX_DIR) libvpx.a

$(RAYLIB_ARCHIVE):
	$(call download,$(RAYLIB_URL),$(RAYLIB_SHA256))

$(SODIUM_ARCHIVE):
	$(call download,$(SODIUM_URL),$(SODIUM_SHA256))

$(VPX_ARCHIVE):
	$(call download,$(VPX_URL),$(VPX_SHA256))

# Downloads the URL $(1). The hash $(2) makes sure we always get exactly the same source.
define download
	mkdir -p $(@D)
	curl -sSfL $(1) -o $@.tmp
	echo "$(2)  $@.tmp" | sha256sum -c -
	mv $@.tmp $@
endef
