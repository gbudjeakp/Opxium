# Opxium game project build rules.
#
# A project Makefile only needs:
#     OPXIUM_DIR ?= /path/to/Opxium
#     include $(OPXIUM_DIR)/mk/game.mk
#
# Sources compiled automatically: main.c, scripts/**/*.c, ui/**/*.c

ifndef OPXIUM_DIR
  $(error Set OPXIUM_DIR to the Opxium engine directory)
endif

include $(OPXIUM_DIR)/mk/platform.mk

GAME_NAME ?= $(notdir $(CURDIR))
BUILD_DIR := build
OBJ_DIR   := $(BUILD_DIR)/obj
TARGET    := $(BUILD_DIR)/bin/$(GAME_NAME)
ENGINE_LIB := $(OPXIUM_DIR)/build/lib/libopxium.a

SRCS := $(wildcard main.c) $(shell find scripts ui -name '*.c' 2>/dev/null)
OBJS := $(SRCS:%.c=$(OBJ_DIR)/%.o)

CFLAGS += -Wall -Wextra -std=c11 -g -O0 -MMD -MP
CFLAGS += -I. -I$(OPXIUM_DIR)/include -I$(OPXIUM_DIR)/vendor $(OPX_PKG_CFLAGS)

.PHONY: all run clean engine

all: $(TARGET)

# Always ask the engine Makefile; it only rebuilds what changed
engine:
	@$(MAKE) --no-print-directory -C $(OPXIUM_DIR) lib

$(ENGINE_LIB): engine

$(TARGET): $(OBJS) $(ENGINE_LIB)
	@mkdir -p $(dir $@)
	@echo "[LINK] $@"
	@$(CC) $(OBJS) $(ENGINE_LIB) -o $@ $(OPX_LDLIBS)

$(OBJ_DIR)/%.o: %.c
	@mkdir -p $(dir $@)
	@echo "[CC] $<"
	@$(CC) $(CFLAGS) -c $< -o $@

run: all
	@./$(TARGET)

clean:
	@rm -rf $(BUILD_DIR)

-include $(OBJS:.o=.d)
