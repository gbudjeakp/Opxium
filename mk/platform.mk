# Shared platform settings for the engine and for game projects
OS := $(shell uname)
ifeq ($(OS),Darwin)
  HOMEBREW_PREFIX := $(shell brew --prefix 2>/dev/null || echo /opt/homebrew)
  export PKG_CONFIG_PATH := $(HOMEBREW_PREFIX)/lib/pkgconfig:$(PKG_CONFIG_PATH)
endif

CC := gcc
comma := ,

# Empty when something is missing; the build then stops with a hint (see deps-check in the Makefile)
OPX_DEPS_OK := $(shell pkg-config --exists glfw3 vulkan 2>/dev/null && echo yes)

OPX_PKG_CFLAGS := $(shell pkg-config --cflags glfw3 vulkan 2>/dev/null)

# A packed game on Linux finds its libraries next to itself
SHARE_LDFLAGS := $(if $(filter Darwin,$(OS)),,'-Wl$(comma)-rpath$(comma)$$ORIGIN/lib')

OPX_LDLIBS := $(shell pkg-config --libs glfw3 vulkan 2>/dev/null) -lm
ifeq ($(OS),Darwin)
  OPX_LDLIBS += -Wl,-rpath,$(HOMEBREW_PREFIX)/lib
  OPX_LDLIBS += -framework CoreAudio -framework AudioToolbox -framework CoreFoundation
endif
