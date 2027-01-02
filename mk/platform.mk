# Shared platform settings for the engine and for game projects
OS := $(shell uname)
# In the terminals of MSYS2 uname says things like MINGW64_NT-10.0
ifneq ($(findstring _NT,$(OS)),)
  OS := Windows
  EXE := .exe
endif
ifeq ($(OS),Darwin)
  HOMEBREW_PREFIX := $(shell brew --prefix 2>/dev/null || echo /opt/homebrew)
  export PKG_CONFIG_PATH := $(HOMEBREW_PREFIX)/lib/pkgconfig:$(PKG_CONFIG_PATH)
endif

# /home/me/game on Windows is a path that only MSYS2 knows; programs need C:/msys64/home/me/game
native_path = $(if $(filter Windows,$(OS)),$(shell cygpath -m "$(1)"),$(1))

CC := gcc
comma := ,

# Builds use every core. A make that was already given -j keeps its own number.
OPX_JOBS := $(shell sysctl -n hw.ncpu 2>/dev/null || nproc 2>/dev/null || echo 4)

# Optimized but still debuggable: how both the engine and games are built unless told otherwise.
# For stepping through code line by line in a debugger, build with OPTIMIZE="-g -O0".
OPX_DEFAULT_OPTIMIZE := -O2 -g

# Objects are built again when the flags change (switching between debug and optimized), so the
# two are never mixed. Call with the object folder and the flags; gives the stamp file's path.
opx_flags_stamp = $(shell mkdir -p $(1) && { printf '%s' '$(2)' | cmp -s - $(1)/.flags || printf '%s' '$(2)' > $(1)/.flags; } && echo $(1)/.flags)

# Empty when something is missing; the build then stops with a hint (see deps-check in the Makefile)
OPX_DEPS_OK := $(shell pkg-config --exists glfw3 vulkan 2>/dev/null && echo yes)

OPX_PKG_CFLAGS := $(shell pkg-config --cflags glfw3 vulkan 2>/dev/null)

ifeq ($(OS),Windows)
  # gnu11 and the rest: the C library of Windows hides fileno, strdup and M_PI from plain C11
  OPX_PKG_CFLAGS += -std=gnu11 -D__USE_MINGW_ANSI_STDIO=1
  # The first Windows 10. The headers for newer ones want functions the linker does not find
  OPX_PKG_CFLAGS += -D_WIN32_WINNT=0x0A00 -DNTDDI_VERSION=0x0A000000
endif

# A packed game on Linux finds its libraries next to itself. On Windows it opens no terminal
SHARE_LDFLAGS := $(if $(filter Linux,$(OS)),'-Wl$(comma)-rpath$(comma)$$ORIGIN/lib')

OPX_LDLIBS := $(shell pkg-config --libs glfw3 vulkan 2>/dev/null) -lm
ifeq ($(OS),Darwin)
  OPX_LDLIBS += -Wl,-rpath,$(HOMEBREW_PREFIX)/lib
  OPX_LDLIBS += -framework CoreAudio -framework AudioToolbox -framework CoreFoundation -framework IOKit
endif
ifeq ($(OS),Windows)
  SHARE_LDFLAGS := -mwindows
  OPX_LDLIBS += -lws2_32
endif
