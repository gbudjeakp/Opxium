# Opxium Game Engine Makefile
# ============================
# Builds the engine library (build/lib/libopxium.a), the shaders, and the demo project.
# Game projects build against the library with mk/game.mk.

include mk/platform.mk

CFLAGS := -Wall -Wextra -Wpedantic -std=c11 -MMD -MP
CFLAGS += -I./include -isystem ./vendor   # -isystem: no warnings from third-party code
CFLAGS += $(OPX_PKG_CFLAGS)

# Where the built engine looks for its shaders and font. `make install` points it at the installed copy
ENGINE_ROOT ?= $(CURDIR)
CFLAGS += -DOPXIUM_ROOT_DEFAULT=\"$(call native_path,$(ENGINE_ROOT))\"

# Build modes. The default is optimized with debug information; `make debug` is for stepping
# through code in a debugger, `make release` is what `make share` gives players.
OPTIMIZE ?= $(OPX_DEFAULT_OPTIMIZE)
DEBUG_FLAGS := -g -O0 -DDEBUG
RELEASE_FLAGS := -O2 -DNDEBUG
CFLAGS += $(OPTIMIZE)

# Directories
SRC_DIR := src
BUILD_DIR := build
OBJ_DIR := $(BUILD_DIR)/obj
LIB_DIR := $(BUILD_DIR)/lib
SHADER_DIR := shaders
SHADER_BUILD_DIR := $(BUILD_DIR)/shaders
DEMO_DIR := examples/demo

# The project `make run` runs. Order: PROJECT=<path> on the command line, then the project
# last created with `make project`, then the built-in empty starter.
ACTIVE_FILE := .opxium-project
STARTER_DIR := templates/project
PROJECT ?= $(or $(shell cat $(ACTIVE_FILE) 2>/dev/null),$(STARTER_DIR))

# `make project my-game` takes the name as a plain argument. Swallow it so make does not try to
# build a target called "my-game". (NAME=my-game also works, and is needed if the name clashes
# with a make target such as "test".)
ifneq ($(filter project,$(MAKECMDGOALS)),)
  PROJECT_NAME := $(or $(NAME),$(word 2,$(MAKECMDGOALS)))
  PROJECT_ARGS := $(wordlist 2,$(words $(MAKECMDGOALS)),$(MAKECMDGOALS))
  ifneq ($(PROJECT_ARGS),)
    $(eval $(PROJECT_ARGS):;@:)
  endif
endif

# Engine sources (vendored cJSON is compiled into the library too)
SRCS := $(shell find $(SRC_DIR) -name '*.c') vendor/cJSON.c
OBJS := $(patsubst %.c,$(OBJ_DIR)/%.o,$(SRCS))

# Shader files
VERT_SHADERS := $(wildcard $(SHADER_DIR)/*.vert)
FRAG_SHADERS := $(wildcard $(SHADER_DIR)/*.frag)
SPV_SHADERS := $(patsubst $(SHADER_DIR)/%.vert,$(SHADER_BUILD_DIR)/%.vert.spv,$(VERT_SHADERS))
SPV_SHADERS += $(patsubst $(SHADER_DIR)/%.frag,$(SHADER_BUILD_DIR)/%.frag.spv,$(FRAG_SHADERS))

LIB := $(LIB_DIR)/libopxium.a

# Default target: the library and shaders, optimized with debug information
.PHONY: all
all: lib
	@echo "[DONE] Build complete. Next: make run"

.PHONY: debug
debug:
	@$(MAKE) --no-print-directory lib OPTIMIZE="$(DEBUG_FLAGS)"
	@echo "[DONE] Debug build complete (no optimization, for a debugger). Next: make run"

.PHONY: release
release:
	@$(MAKE) --no-print-directory lib OPTIMIZE="$(RELEASE_FLAGS)"
	@echo "[DONE] Release build complete"

# Engine library + shaders (what game projects depend on). The work is done by a second make
# that runs one compiler per core.
.PHONY: lib
ifdef OPX_INNER
lib: $(LIB) $(SPV_SHADERS)
else
lib:
	@$(MAKE) --no-print-directory -j$(OPX_JOBS) OPX_INNER=1 lib
endif
FLAGS_STAMP := $(if $(OPX_INNER),$(call opx_flags_stamp,$(OBJ_DIR),$(CC) $(CFLAGS)))

$(LIB): $(OBJS)
	@mkdir -p $(LIB_DIR)
	@echo "[AR] $@"
	@rm -f $@
	@ar rcs $@ $(OBJS)

# Say what is wrong up front instead of failing on a missing header
.PHONY: deps-check
deps-check:
	@[ -n "$(OPX_DEPS_OK)" ] || { \
		echo "GLFW or Vulkan was not found, so the engine cannot be built."; \
		echo "Install them with 'make deps', or run 'make doctor' to see what is missing."; \
		exit 1; }

$(OBJ_DIR)/%.o: %.c $(FLAGS_STAMP) | deps-check
	@mkdir -p $(dir $@)
	@echo "[CC] $<"
	@$(CC) $(CFLAGS) -c $< -o $@

# Shader compilation
.PHONY: shaders
shaders: $(SPV_SHADERS)

$(SHADER_BUILD_DIR):
	@mkdir -p $(SHADER_BUILD_DIR)

define compile_shader
	@command -v glslc >/dev/null 2>&1 || { echo "glslc not found. Run 'make deps' to install it."; exit 1; }
	@echo "[SHADER] $<"
	@glslc -I$(SHADER_DIR)/include -MD -MF $@.d $< -o $@
endef

$(SHADER_BUILD_DIR)/%.vert.spv: $(SHADER_DIR)/%.vert | $(SHADER_BUILD_DIR)
	$(compile_shader)

$(SHADER_BUILD_DIR)/%.frag.spv: $(SHADER_DIR)/%.frag | $(SHADER_BUILD_DIR)
	$(compile_shader)

# Run the active project (see PROJECT above) from its own directory
.PHONY: run
run: lib
	@[ -d "$(PROJECT)" ] || { \
		echo "Project '$(PROJECT)' not found."; \
		echo "Create one with: make project <name>   (or delete $(ACTIVE_FILE) to use the starter)"; \
		exit 1; }
	@echo "[RUN] $(PROJECT)"
	@$(MAKE) --no-print-directory -C "$(PROJECT)" OPXIUM_DIR="$(CURDIR)" run

# Run it and keep watching: saving a C file builds and starts it again, saving a shader, a picture or a
# level file changes it while it runs
.PHONY: live
live: lib
	@[ -d "$(PROJECT)" ] || { echo "Project '$(PROJECT)' not found. Create one with: make project <name>"; exit 1; }
	@echo "[LIVE] $(PROJECT)"
	@$(MAKE) --no-print-directory -C "$(PROJECT)" OPXIUM_DIR="$(CURDIR)" live

# Pack it in a zip for people who do not have Opxium
.PHONY: share
share:
	@[ -d "$(PROJECT)" ] || { echo "Project '$(PROJECT)' not found. Create one with: make project <name>"; exit 1; }
	@$(MAKE) --no-print-directory -C "$(PROJECT)" OPXIUM_DIR="$(CURDIR)" share

# What is in a picture or animation, and which frame has which number:
#   make art FILE=projects/my-game/assets/sprites/hero.aseprite
#   make art FILE=tiles.png CELL=18x18
.PHONY: art
art: OUT ?= $(BUILD_DIR)/art.png
art: $(LIB)
	@[ -n "$(FILE)" ] || { echo "Usage: make art FILE=<picture or folder> [CELL=16x16]"; exit 1; }
	@mkdir -p $(BUILD_DIR)/bin
	@$(CC) $(CFLAGS) tools/art_info.c $(LIB) -o $(BUILD_DIR)/bin/art_info $(OPX_LDLIBS)
	@mkdir -p "$(dir $(OUT))"
	@# A path inside the active project is fine too
	@file="$(FILE)"; [ -e "$$file" ] || [ ! -e "$(PROJECT)/$$file" ] || file="$(PROJECT)/$$file"; \
	./$(BUILD_DIR)/bin/art_info "$$file" "$(OUT)" $(CELL)

# The program `make share` packs folders of animation frames with
.PHONY: pack-art
pack-art: release
	@mkdir -p $(BUILD_DIR)/bin
	@$(CC) $(CFLAGS) $(RELEASE_FLAGS) tools/pack_art.c $(LIB) -o $(BUILD_DIR)/bin/pack_art$(EXE) $(OPX_LDLIBS)

# Put a finished copy of the engine in PREFIX and the `opxium` command in BINDIR, so games can live
# in folders of their own and do not need this checkout:
#   make install && opxium new my-game
# Run it again to update; games pick up the new engine the next time they are built.
PREFIX ?= $(HOME)/.opxium
BINDIR ?= $(HOME)/.local/bin
PACKAGE_DIR := build/package

.PHONY: install uninstall
install: deps-check
	@./tools/install.sh check "$(PREFIX)" "$(BINDIR)"
	@rm -f $(PACKAGE_DIR)/obj/src/core/project.o   # the one file that knows PREFIX
	@$(MAKE) --no-print-directory BUILD_DIR=$(PACKAGE_DIR) ENGINE_ROOT="$(PREFIX)" release
	@mkdir -p $(PACKAGE_DIR)/bin
	@$(CC) $(CFLAGS) $(RELEASE_FLAGS) tools/art_info.c $(PACKAGE_DIR)/lib/libopxium.a -o $(PACKAGE_DIR)/bin/art_info $(OPX_LDLIBS)
	@$(CC) $(CFLAGS) $(RELEASE_FLAGS) tools/pack_art.c $(PACKAGE_DIR)/lib/libopxium.a -o $(PACKAGE_DIR)/bin/pack_art$(EXE) $(OPX_LDLIBS)
	@./tools/install.sh install "$(PREFIX)" "$(BINDIR)" "$(PACKAGE_DIR)"

uninstall:
	@./tools/install.sh uninstall "$(PREFIX)" "$(BINDIR)"

# The version of the engine. Merging a new one into main releases it (.github/workflows/ci.yml):
#   make version V=0.4.0
.PHONY: version
version:
	@./tools/version.sh "$(V)"

# A whole game in one C file: levels, pictures and all
TINY_DIR := examples/tiny

.PHONY: tiny tiny-check
tiny: lib
	@echo "[RUN] $(TINY_DIR)"
	@$(MAKE) --no-print-directory -C $(TINY_DIR) OPXIUM_DIR="$(CURDIR)" run

tiny-check: lib
	@$(MAKE) --no-print-directory -C $(TINY_DIR) OPXIUM_DIR="$(CURDIR)" all

# Run the feature demo (terrain, pathfinding, ECS, UI, sound)
.PHONY: demo
demo: lib
	@echo "[RUN] $(DEMO_DIR)"
	@$(MAKE) --no-print-directory -C $(DEMO_DIR) run

# Run the showcase of slopes, ladders, moving platforms, raycasts, generators, rebinding and saves
FEATURES_DIR := examples/features

.PHONY: features features-check
features: lib
	@echo "[RUN] $(FEATURES_DIR)"
	@$(MAKE) --no-print-directory -C $(FEATURES_DIR) OPXIUM_DIR="$(CURDIR)" run

# Builds it without running it
features-check: lib
	@$(MAKE) --no-print-directory -C $(FEATURES_DIR) OPXIUM_DIR="$(CURDIR)" all

# A stress test, built optimized as a shared game is: a 1024 x 1024 2.5D map and 100 000 moving
# things, printing where the time of each frame goes. BENCH_SPRITES=n changes how many.
BENCH_DIR := examples/bench

.PHONY: bench
bench: lib
	@$(MAKE) --no-print-directory BUILD_DIR=build/package release
	@echo "[RUN] $(BENCH_DIR)"
	@$(MAKE) --no-print-directory -C $(BENCH_DIR) OPXIUM_DIR="$(CURDIR)" ENGINE_LIB="$(CURDIR)/build/package/lib/libopxium.a" run

# Unit tests (no GPU needed): every tests/test_*.c is built (all at once, one per core) and run
TEST_SRCS := $(wildcard tests/test_*.c)
TEST_BINS := $(TEST_SRCS:tests/%.c=$(BUILD_DIR)/bin/%)

$(BUILD_DIR)/bin/test_%: tests/test_%.c $(LIB)
	@mkdir -p $(dir $@)
	@$(CC) $(CFLAGS) -iquote examples/coin-quest $< $(LIB) -o $@ $(OPX_LDLIBS)

.PHONY: test test-build
test-build:
	@$(MAKE) --no-print-directory -j$(OPX_JOBS) OPX_INNER=1 $(TEST_BINS)

test: lib
	@$(MAKE) --no-print-directory test-build
	@for t in $(TEST_BINS); do \
		echo "[TEST] $$(basename $$t)"; \
		./$$t || exit 1; \
	done
	@$(MAKE) --no-print-directory lessons-check
	@if command -v node >/dev/null 2>&1; then node tools/lessons_doc.js --check; fi

# The C lessons (lessons/*.c): C programming taught with the engine's own code.
#   make lesson N=3            build and run lesson 3
#   make lesson N=10 SANITIZE=1   the same, with the address and undefined-behaviour checkers
#   make lessons               run every lesson
LESSON_ENV = CC="$(CC)" CFLAGS="$(CFLAGS)" LIB="$(LIB)" LDLIBS="$(OPX_LDLIBS)" SANITIZE="$(SANITIZE)"

.PHONY: lesson lessons lessons-check
lesson: lib
	@$(LESSON_ENV) ./tools/lesson.sh "$(N)"

lessons: lib
	@$(LESSON_ENV) ./tools/lesson.sh all

# Every lesson must compile cleanly and print exactly what lessons/expected/ says
lessons-check: $(LIB)
	@$(LESSON_ENV) ./tools/lesson.sh all --check

# Fill in the code and output blocks of docs/learn-c.html from lessons/ (needs Node)
.PHONY: lessons-doc
lessons-doc:
	@node tools/lessons_doc.js

# Create a game project in projects/<name> and make it the one `make run` runs:
#   make project my-game        (or NAME=my-game, optionally DIR=<parent folder>)
#   make project my-game FROM=tiny     start from the one-file game instead of an empty window
.PHONY: project
project:
	@./tools/new-project.sh "$(PROJECT_NAME)" "$(DIR)" "$(FROM)"

# The tutorial game (examples/coin-quest). `make tutorial` runs it.
TUTORIAL_DIR := examples/coin-quest

.PHONY: tutorial
tutorial: lib
	@echo "[RUN] $(TUTORIAL_DIR)"
	@$(MAKE) --no-print-directory -C $(TUTORIAL_DIR) OPXIUM_DIR="$(CURDIR)" run

# Builds the tutorial game without running it, so the code shown in the tutorial cannot rot
.PHONY: tutorial-check
tutorial-check: lib
	@$(MAKE) --no-print-directory -C $(TUTORIAL_DIR) OPXIUM_DIR="$(CURDIR)" all

# Regenerate the isometric island on the docs page from the engine's terrain generator
.PHONY: island-art
island-art: lib
	@$(CC) $(CFLAGS) tools/terrain_svg.c $(LIB) -o $(BUILD_DIR)/bin/terrain_svg $(OPX_LDLIBS)
	@./$(BUILD_DIR)/bin/terrain_svg 5 30 docs/images/island.svg
	@echo "Wrote docs/images/island.svg"

# Regenerate the roadmap's isometric factory (needs Node; writes into docs/roadmap.html)
.PHONY: factory-art
factory-art:
	@node tools/factory_svg.js

# Docs: docs/index.html is a single hand-written static page (no build step). Open it locally.
.PHONY: docs
docs:
	@open docs/index.html 2>/dev/null || xdg-open docs/index.html 2>/dev/null || echo "Open docs/index.html in a browser"

# Clean build artifacts
.PHONY: clean
clean:
	@echo "[CLEAN] Removing build directories"
	@rm -rf $(BUILD_DIR) $(DEMO_DIR)/build $(STARTER_DIR)/build $(TUTORIAL_DIR)/build $(FEATURES_DIR)/build $(TINY_DIR)/build

# Rebuild from scratch
.PHONY: rebuild
rebuild: clean all

# Install dependencies
.PHONY: deps
deps:
ifeq ($(OS),Darwin)
	@echo "[DEPS] Installing dependencies via Homebrew..."
	brew install glfw vulkan-headers vulkan-loader molten-vk shaderc
else ifeq ($(OS),Windows)
	@[ -n "$$MINGW_PACKAGE_PREFIX" ] || { echo "Open 'MSYS2 UCRT64' from the Start menu and run this there."; exit 1; }
	@echo "[DEPS] Installing dependencies via pacman..."
	pacman -S --needed --noconfirm git perl libarchive diffutils $(foreach p,gcc pkgconf glfw vulkan-headers vulkan-loader shaderc,$$MINGW_PACKAGE_PREFIX-$(p))
else
	@echo "[DEPS] Installing dependencies via apt-get..."
	sudo apt-get update
	sudo apt-get install -y \
		libglfw3-dev \
		libvulkan-dev \
		vulkan-validationlayers-dev \
		glslc
endif

# Check that everything needed is installed, and say how to fix what is not
.PHONY: doctor
doctor:
	@CC="$(CC)" ./tools/doctor.sh

# Format source code
.PHONY: format
format:
	@echo "[FORMAT] Formatting source files..."
	@find $(SRC_DIR) include -name '*.c' -o -name '*.h' | xargs clang-format -i

# Print help
.PHONY: help
help:
	@echo "Opxium Engine Build System"
	@echo "=========================="
	@echo ""
	@echo "Getting started:"
	@echo "  make deps              - Install what the engine needs (once)"
	@echo "  make doctor            - Check that everything is installed, and how to fix what is not"
	@echo "  make run               - Run the active project (the empty starter until you make one)"
	@echo "  make project my-game   - Create projects/my-game and make it the active project"
	@echo "  make install           - Install the engine and the opxium command, for games in their own folders"
	@echo "  make live              - Run it and start again whenever you save your C code"
	@echo "  make share             - Pack the active project in a zip, for people who do not have Opxium"
	@echo "  make art FILE=<file>   - Show the frames and clips in a picture, with their numbers"
	@echo "  make tiny              - Run a whole game written in one C file (examples/tiny)"
	@echo "  make demo              - Run the feature demo (terrain, pathfinding, ECS, UI)"
	@echo "  make features          - Run the showcase (slopes, lifts, caves, crates, joints, rebinding, saves)"
	@echo "  make tutorial          - Run the tutorial game (examples/coin-quest)"
	@echo "  make lesson N=1        - Learn C: run one of the fourteen lessons ('make lessons' for all)"
	@echo "  make docs              - Open the docs in your browser"
	@echo ""
	@echo "Other targets:"
	@echo "  all / release - Build the engine library and shaders (debug / optimized)"
	@echo "  lib           - Build only libopxium.a and shaders"
	@echo "  island-art    - Regenerate docs/images/island.svg from the terrain generator"
	@echo "  bench         - Stress test: a big 2.5D map and 100 000 moving things, with frame timings"
	@echo "  factory-art   - Regenerate the roadmap factory art in docs/roadmap.html (needs Node)"
	@echo "  uninstall     - Remove what make install put in place"
	@echo "  version V=... - Change the version; merging that into main releases it"
	@echo "  test          - Run unit tests"
	@echo "  shaders       - Compile GLSL shaders to SPIR-V"
	@echo "  clean         - Remove build artifacts"
	@echo "  rebuild       - Clean and rebuild"
	@echo "  format        - Format source code"
	@echo "  help          - Show this help"
	@echo ""
	@echo "Options: PROJECT=<path> picks a project for one 'make run'; DIR=<folder> sets where"
	@echo "'make project' creates it;"
	@echo "FROM=tiny starts it from the one-file game."

# Dependency tracking
-include $(SPV_SHADERS:=.d)
-include $(OBJS:.o=.d)
