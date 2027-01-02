# Opxium game project build rules.
#
# A project Makefile only needs:
#     OPXIUM_DIR ?= /path/to/Opxium
#     include $(OPXIUM_DIR)/mk/game.mk
#
# Compiled automatically: main.c, scripts/**/*.c, ui/**/*.c and the shaders assets/shaders/*.frag

ifndef OPXIUM_DIR
  $(error Set OPXIUM_DIR to the Opxium engine directory)
endif

include $(OPXIUM_DIR)/mk/platform.mk

GAME_NAME ?= $(notdir $(CURDIR))
BUILD_DIR := build
OBJ_DIR   := $(BUILD_DIR)/obj
TARGET    := $(BUILD_DIR)/bin/$(GAME_NAME)$(EXE)
ENGINE_LIB := $(OPXIUM_DIR)/build/lib/libopxium.a

SRCS := $(wildcard main.c) $(shell find scripts ui -name '*.c' 2>/dev/null)
OBJS := $(SRCS:%.c=$(OBJ_DIR)/%.o)

# assets/shaders/water.frag becomes build/shaders/water.frag.spv
SHADERS := $(wildcard assets/shaders/*.frag)
SPV     := $(SHADERS:assets/shaders/%=$(BUILD_DIR)/shaders/%.spv)

OPTIMIZE ?= $(OPX_DEFAULT_OPTIMIZE)
CFLAGS += -Wall -Wextra -std=c11 $(OPTIMIZE) -MMD -MP
CFLAGS += -I. -I$(OPXIUM_DIR)/include -isystem $(OPXIUM_DIR)/vendor $(OPX_PKG_CFLAGS)

.PHONY: all run live art share shaders clean engine check

# The work is done by a second make that runs one compiler per core
ifdef OPX_GAME_INNER
all: $(TARGET) shaders
else
all:
	@$(MAKE) --no-print-directory -j$(OPX_JOBS) OPX_GAME_INNER=1 all
endif

shaders: $(SPV)

# In an engine checkout, always ask its Makefile; it only rebuilds what changed. An installed engine
# (`make install`) has no Makefile and is already built.
ENGINE_SOURCE := $(wildcard $(OPXIUM_DIR)/Makefile)

engine:
ifneq ($(ENGINE_SOURCE),)
	@$(MAKE) --no-print-directory -C $(OPXIUM_DIR) OPX_INNER=1 lib
else
	@[ -f "$(ENGINE_LIB)" ] || { echo "No Opxium in $(OPXIUM_DIR). Run 'make install' in the engine folder."; exit 1; }
endif

$(ENGINE_LIB): engine

# On Windows a program carries its settings and its icon (config/icon.png) inside it
ifeq ($(OS),Windows)
WIN_RES  := $(OBJ_DIR)/windows.o
WIN_ICON := $(wildcard config/icon.png)

$(WIN_RES): $(OPXIUM_DIR)/mk/windows/game.manifest $(WIN_ICON)
	@mkdir -p $(dir $@)
	@cp "$<" $(OBJ_DIR)/game.manifest
	@echo '1 24 "game.manifest"' > $(OBJ_DIR)/windows.rc
ifneq ($(WIN_ICON),)
	@$(CC) $(CFLAGS) "$(OPXIUM_DIR)/tools/icon.c" $(ENGINE_LIB) -o $(OBJ_DIR)/icon.exe $(OPX_LDLIBS)
	@$(OBJ_DIR)/icon.exe $(WIN_ICON) $(OBJ_DIR)/icon.ico
	@echo '1 ICON "icon.ico"' >> $(OBJ_DIR)/windows.rc
endif
	@cd $(OBJ_DIR) && windres windows.rc -o windows.o

$(WIN_RES): | $(ENGINE_LIB)
endif

$(TARGET): $(OBJS) $(ENGINE_LIB) $(WIN_RES)
	@mkdir -p $(dir $@)
	@echo "[LINK] $@"
ifeq ($(OS),Windows)
	@# Windows does not let go of a program that runs, but it may get another name (make live)
	@rm -f $@.old; [ ! -e $@ ] || mv -f $@ $@.old
endif
	@$(CC) $(OBJS) $(WIN_RES) $(ENGINE_LIB) -o $@ $(OPX_LDLIBS) $(if $(SHARING),$(SHARE_LDFLAGS))

GAME_FLAGS_STAMP = $(if $(OPX_GAME_INNER),$(call opx_flags_stamp,$(OBJ_DIR),$(CC) $(CFLAGS)))

$(OBJ_DIR)/%.o: %.c $(GAME_FLAGS_STAMP)
	@mkdir -p $(dir $@)
	@echo "[CC] $<"
	@$(CC) $(CFLAGS) -c $< -o $@

$(BUILD_DIR)/shaders/%.spv: assets/shaders/%
	@mkdir -p $(dir $@)
	@echo "[SHADER] $<"
	@glslc -I$(OPXIUM_DIR)/shaders/include -MD -MF $@.d $< -o $@

run: all
	@./$(TARGET)

# Look for mistakes in the game's levels, without playing. Fails if there are any.
check: all
	@OPXIUM_CHECK=1 ./$(TARGET)

# Run it and keep watching: save a C file and the game builds and starts again, save a shader and it
# changes while you play. (Art and level files are picked up by the game itself.)
live: all
	@MAKE="$(MAKE)" OPXIUM_DIR="$(OPXIUM_DIR)" $(OPXIUM_DIR)/tools/live.sh "./$(TARGET)"

# Show what is in a picture: make art FILE=assets/sprites/hero.aseprite [CELL=16x16]
art:
	@[ -n "$(FILE)" ] || { echo "Usage: make art FILE=<picture or folder> [CELL=16x16]"; exit 1; }
ifneq ($(ENGINE_SOURCE),)
	@$(MAKE) --no-print-directory -C $(OPXIUM_DIR) art FILE="$(abspath $(FILE))" CELL="$(CELL)" OUT="$(CURDIR)/$(BUILD_DIR)/art.png"
else
	@mkdir -p $(BUILD_DIR)
	@$(OPXIUM_DIR)/build/bin/art_info "$(FILE)" "$(BUILD_DIR)/art.png" $(CELL)
endif

# Pack the game for someone without Opxium: an optimized build, its files and the engine in one zip.
# In an engine checkout, the optimized engine is built first
SHARE_ENGINE := $(OPXIUM_DIR)/build$(if $(ENGINE_SOURCE),/package)

share:
ifneq ($(ENGINE_SOURCE),)
	@$(MAKE) --no-print-directory -C $(OPXIUM_DIR) BUILD_DIR=build/package release pack-art
endif
	@$(MAKE) --no-print-directory BUILD_DIR=build/share ENGINE_SOURCE= OPTIMIZE="-O2 -DNDEBUG" ENGINE_LIB="$(SHARE_ENGINE)/lib/libopxium.a" \
		SHARING=1 all
	@$(OPXIUM_DIR)/tools/share.sh "build/share/bin/$(GAME_NAME)$(EXE)" build/share/shaders "$(OPXIUM_DIR)" "$(SHARE_ENGINE)/shaders" \
		"$(SHARE_ENGINE)/bin/pack_art$(EXE)"

clean:
	@rm -rf $(BUILD_DIR)

-include $(OBJS:.o=.d) $(SPV:=.d)
