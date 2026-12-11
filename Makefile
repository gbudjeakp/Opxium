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

# Engine sources (vendored cJSON is compiled into the library too)
SRCS := $(shell find $(SRC_DIR) -name '*.c') vendor/cJSON.c
OBJS := $(patsubst %.c,$(OBJ_DIR)/%.o,$(SRCS))

# Shader files
VERT_SHADERS := $(wildcard $(SHADER_DIR)/*.vert)
FRAG_SHADERS := $(wildcard $(SHADER_DIR)/*.frag)
SPV_SHADERS := $(patsubst $(SHADER_DIR)/%.vert,$(SHADER_BUILD_DIR)/%.vert.spv,$(VERT_SHADERS))
SPV_SHADERS += $(patsubst $(SHADER_DIR)/%.frag,$(SHADER_BUILD_DIR)/%.frag.spv,$(FRAG_SHADERS))

LIB := $(LIB_DIR)/libopxium.a

# Default target: debug build of library, shaders and demo
.PHONY: all
all: debug

.PHONY: debug
debug: CFLAGS += $(DEBUG_FLAGS)
debug: lib demo-build
	@echo "[DONE] Debug build complete"

.PHONY: release
release: CFLAGS += $(RELEASE_FLAGS)
release: lib demo-build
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

# Demo project (a normal game project living in examples/demo)
.PHONY: demo-build
demo-build: lib
	@$(MAKE) --no-print-directory -C $(DEMO_DIR)

# Shader compilation
.PHONY: shaders
shaders: $(SPV_SHADERS)

$(SHADER_BUILD_DIR):
	@mkdir -p $(SHADER_BUILD_DIR)

$(SHADER_BUILD_DIR)/%.vert.spv: $(SHADER_DIR)/%.vert | $(SHADER_BUILD_DIR)
	@echo "[SHADER] $<"
	@glslc $< -o $@

$(SHADER_BUILD_DIR)/%.frag.spv: $(SHADER_DIR)/%.frag | $(SHADER_BUILD_DIR)
	@echo "[SHADER] $<"
	@glslc $< -o $@

# Run the demo from its own project directory (`make demo` is a shorter alias)
.PHONY: run demo
demo: run
run: demo-build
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

# Create a new game project: make new-project NAME=mygame [DIR=..]
.PHONY: new-project
new-project:
	@./tools/new-project.sh "$(NAME)" "$(DIR)"

# Clean build artifacts
.PHONY: clean
clean:
	@echo "[CLEAN] Removing build directories"
	@rm -rf $(BUILD_DIR) $(DEMO_DIR)/build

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
	@echo "Targets:"
	@echo "  all          - Build library, shaders and demo (debug, default)"
	@echo "  release      - Optimized build"
	@echo "  lib          - Build only libopxium.a and shaders"
	@echo "  demo         - Build and run the demo (same as run)"
	@echo "  run          - Build and run the demo"
	@echo "  test         - Run unit tests"
	@echo "  new-project  - Scaffold a game: make new-project NAME=mygame [DIR=..]"
	@echo "  shaders      - Compile GLSL shaders to SPIR-V"
	@echo "  clean        - Remove build artifacts"
	@echo "  rebuild      - Clean and rebuild"
	@echo "  deps         - Install dependencies"
	@echo "  format       - Format source code"
	@echo "  help         - Show this help"

# Dependency tracking
-include $(OBJS:.o=.d)
