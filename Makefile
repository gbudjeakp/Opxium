# Opxium Game Engine Makefile
# ============================
# Builds the engine library (build/lib/libopxium.a), the shaders, and the demo project.
# Game projects build against the library with mk/game.mk.

include mk/platform.mk

CFLAGS := -Wall -Wextra -Wpedantic -std=c11 -MMD -MP
CFLAGS += -I./include -I./vendor
CFLAGS += $(OPX_PKG_CFLAGS)
CFLAGS += -DOPXIUM_ROOT_DEFAULT=\"$(CURDIR)\"

# Build modes
DEBUG_FLAGS := -g -O0 -DDEBUG
RELEASE_FLAGS := -O2 -DNDEBUG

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

# Default target: debug build of the library and shaders
.PHONY: all
all: debug

.PHONY: debug
debug: CFLAGS += $(DEBUG_FLAGS)
debug: lib
	@echo "[DONE] Debug build complete. Next: make run"

.PHONY: release
release: CFLAGS += $(RELEASE_FLAGS)
release: lib
	@echo "[DONE] Release build complete"

# Engine library + shaders (what game projects depend on)
.PHONY: lib
lib: $(LIB) $(SPV_SHADERS)

$(LIB): $(OBJS)
	@mkdir -p $(LIB_DIR)
	@echo "[AR] $@"
	@rm -f $@
	@ar rcs $@ $(OBJS)

$(OBJ_DIR)/%.o: %.c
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
	@glslc $< -o $@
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

# Run the feature demo (terrain, pathfinding, ECS, UI, sound)
.PHONY: demo
demo: lib
	@echo "[RUN] $(DEMO_DIR)"
	@$(MAKE) --no-print-directory -C $(DEMO_DIR) run

# Unit tests (no GPU needed): every tests/test_*.c is built and run
.PHONY: test
test: $(LIB)
	@mkdir -p $(BUILD_DIR)/bin
	@for t in tests/test_*.c; do \
		name=$$(basename $$t .c); \
		$(CC) $(CFLAGS) $$t $(LIB) -o $(BUILD_DIR)/bin/$$name $(OPX_LDLIBS) || exit 1; \
		echo "[TEST] $$name"; \
		./$(BUILD_DIR)/bin/$$name || exit 1; \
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
.PHONY: project
project:
	@./tools/new-project.sh "$(PROJECT_NAME)" "$(DIR)"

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

# Rebuild the tutorial game's maps and scenes from tools/coin_quest_maps.c
.PHONY: tutorial-maps
tutorial-maps: lib
	@$(CC) $(CFLAGS) tools/coin_quest_maps.c $(LIB) -o $(BUILD_DIR)/bin/coin_quest_maps $(OPX_LDLIBS)
	@./$(BUILD_DIR)/bin/coin_quest_maps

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
	@rm -rf $(BUILD_DIR) $(DEMO_DIR)/build $(STARTER_DIR)/build $(TUTORIAL_DIR)/build

# Rebuild from scratch
.PHONY: rebuild
rebuild: clean all

# Install dependencies
.PHONY: deps
deps:
ifeq ($(OS),Darwin)
	@echo "[DEPS] Installing dependencies via Homebrew..."
	brew install glfw vulkan-headers vulkan-loader molten-vk shaderc
else
	@echo "[DEPS] Installing dependencies via apt-get..."
	sudo apt-get update
	sudo apt-get install -y \
		libglfw3-dev \
		libvulkan-dev \
		vulkan-validationlayers-dev \
		glslc
endif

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
	@echo "  make run               - Run the active project (the empty starter until you make one)"
	@echo "  make project my-game   - Create projects/my-game and make it the active project"
	@echo "  make demo              - Run the feature demo (terrain, pathfinding, ECS, UI)"
	@echo ""
	@echo "Other targets:"
	@echo "  all / release - Build the engine library and shaders (debug / optimized)"
	@echo "  lib           - Build only libopxium.a and shaders"
	@echo "  tutorial      - Run the tutorial game (examples/coin-quest)"
	@echo "  tutorial-maps - Rebuild the tutorial game's maps from tools/coin_quest_maps.c"
	@echo "  island-art    - Regenerate docs/images/island.svg from the terrain generator"
	@echo "  factory-art   - Regenerate the roadmap factory art in docs/roadmap.html (needs Node)"
	@echo "  docs          - Open the docs (docs/index.html) in your browser"
	@echo "  test          - Run unit tests"
	@echo "  shaders       - Compile GLSL shaders to SPIR-V"
	@echo "  clean         - Remove build artifacts"
	@echo "  rebuild       - Clean and rebuild"
	@echo "  deps          - Install dependencies"
	@echo "  format        - Format source code"
	@echo "  help          - Show this help"
	@echo ""
	@echo "Options: PROJECT=<path> picks a project for one 'make run'; DIR=<folder> sets where"
	@echo "'make project' creates it."

# Dependency tracking
-include $(OBJS:.o=.d)
