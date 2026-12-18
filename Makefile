# Wolves of the Spanish Main — 3D Open-World Age-of-Sail Pirate RPG (RS-97 Plus Native: SDL 2.30.11 + GC200 + JZ4760B AUX/MXU)
#
# Usage:
#   make host          # Build desktop headless visual showcase, demo-reel & profiler
#   make               # Build RS-97 Plus MIPS32r1 binary (SDK 2.3 GCC 11.2.0)
#   make opk           # Build Full OST + Lite Synth-Only -comp gzip OPKs for RetroFW 2.3+

APP       := spanish-main
OPK_NAME  := wolves-of-the-spanish-main
VERSION   := 0.2.5-alpha

SRC_DIR   := src
SRCS      := $(SRC_DIR)/main.c \
             $(SRC_DIR)/weather.c \
             $(SRC_DIR)/raster3d.c \
             $(SRC_DIR)/ocean.c \
             $(SRC_DIR)/ship_voxel.c \
             $(SRC_DIR)/combat.c \
             $(SRC_DIR)/world.c \
             $(SRC_DIR)/world_ui.c \
             $(SRC_DIR)/music.c \
             $(SRC_DIR)/ost_stream.c \
             $(SRC_DIR)/island.c \
             $(SRC_DIR)/sealife.c \
             $(SRC_DIR)/display.c \
             $(SRC_DIR)/hud.c \
             $(SRC_DIR)/aux_bridge.c

HDRS      := $(wildcard $(SRC_DIR)/*.h) aux/corsair_aux_proto.h aux/corsair_raster_strip.h aux/corsair_aux_fw.h

OBJS      := $(patsubst $(SRC_DIR)/%.c,build/rs97_%.o,$(SRCS))
HOST_OBJS := $(patsubst $(SRC_DIR)/%.c,build/host_%.o,$(SRCS))

SDK_DIR   ?= /home/sean/retrofw-dev/sdk-2.3
SYSROOT   ?= $(SDK_DIR)/mipsel-RetroFW-linux-uclibc/sysroot
CROSS     ?= $(SDK_DIR)/bin/mipsel-RetroFW-linux-uclibc-
CC        := $(CROSS)gcc
STRIP     := $(CROSS)strip

CFLAGS_COMMON := -std=gnu99 -Wall -Wextra -Wno-unused-parameter -Wno-sign-compare \
                 -DVERSION=\"$(VERSION)\" -I$(SRC_DIR) -D_GNU_SOURCE

# JZ4760B MIPS32r1: hard-float, no MIPS16, no -flto (protects 16KB L1 I$)
CFLAGS_TARGET := $(CFLAGS_COMMON) -O3 -mips32 -mhard-float -mno-mips16 \
                 -fomit-frame-pointer -fno-stack-protector -ffast-math \
                 -DRETROFW=1 -I$(SYSROOT)/usr/include/SDL2 -I$(SYSROOT)/usr/include
LDFLAGS_TARGET := -L$(SYSROOT)/usr/lib -lSDL2 -lgc200 -ljzaux -lpthread -lm

ifeq ($(PGO),generate)
  CFLAGS_TARGET  += -fprofile-generate=/tmp/spanish_pgo
  LDFLAGS_TARGET += -lgcov
else ifeq ($(PGO),use)
  CFLAGS_TARGET  += -fprofile-use=$(CURDIR)/profile -fprofile-correction -fno-reorder-blocks-and-partition
endif

HOST_CC      ?= gcc
HOST_CFLAGS  := $(CFLAGS_COMMON) -O3 -g -DHOST_BUILD=1
HOST_LDFLAGS := -lm

.PHONY: all host opk clean dirs check-toolchain

all: check-toolchain aux-fw dirs build/$(APP)

aux-fw:
	$(MAKE) -C aux

host: dirs build/$(APP)-host

check-toolchain:
	@command -v $(CC) >/dev/null 2>&1 || { echo "ERROR: $(CC) not found"; exit 1; }

dirs:
	@mkdir -p build opk

build/rs97_%.o: $(SRC_DIR)/%.c $(HDRS) | dirs
	$(CC) $(CFLAGS_TARGET) -c $< -o $@

build/$(APP): $(OBJS)
	$(CC) $(OBJS) -o $@ $(LDFLAGS_TARGET)
	$(STRIP) $@
	@echo "Built RS-97 Plus binary: $@"

build/host_%.o: $(SRC_DIR)/%.c $(HDRS) | dirs
	$(HOST_CC) $(HOST_CFLAGS) -c $< -o $@

build/$(APP)-host: $(HOST_OBJS)
	$(HOST_CC) $(HOST_OBJS) -o $@ $(HOST_LDFLAGS)
	@echo "Built Host showcase/profiler binary: $@"

opk: check-toolchain dirs build/$(APP)
	@rm -rf build/opk-root build/opk-lite
	@mkdir -p build/opk-root/music build/opk-lite
	cp build/$(APP) build/opk-root/
	cp opk/default.retrofw.desktop build/opk-root/
	-cp opk/icon.png build/opk-root/icon.png 2>/dev/null || true
	cp -a build/opk-root/$(APP) build/opk-root/default.retrofw.desktop build/opk-lite/
	-cp opk/icon.png build/opk-lite/icon.png 2>/dev/null || true
	-cp opk/music/*.adp build/opk-root/music/ 2>/dev/null || true
	mksquashfs build/opk-root build/$(OPK_NAME).opk -all-root -noappend -no-exports -no-xattrs -comp gzip
	mksquashfs build/opk-lite build/$(OPK_NAME)-lite.opk -all-root -noappend -no-exports -no-xattrs -comp gzip
	@echo "Full OST OPK ready:  build/$(OPK_NAME).opk"
	@echo "Lite Synth OPK ready: build/$(OPK_NAME)-lite.opk"
	@ls -lh build/$(OPK_NAME).opk build/$(OPK_NAME)-lite.opk
	@md5sum build/$(OPK_NAME).opk build/$(OPK_NAME)-lite.opk

clean:
	rm -rf build
