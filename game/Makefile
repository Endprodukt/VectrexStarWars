# Star Wars (Atari 1983) for Vectrex + UVMC2 — build.
#
#   source ../tools/env.sh                (once per shell; paths of the tools)
#   mingw32-make host  < /dev/null        simulator on the PC -> build/sw_host.exe
#   mingw32-make cost  < /dev/null        cost measurement with the SDK's stroke generator -> build/sw_cost.exe
#   mingw32-make uvm2  < /dev/null        cartridge image -> build_uvm2/starwars.um2
#   mingw32-make sd    < /dev/null        both images into the card folder ../sdcard/ (THE one place)
#
# `< /dev/null` is required: without a closed standard input mingw32-make hangs in this environment.
# The same sources (src/) build for both targets; only host/ or the UVMC2 SDK differ.

ifndef UVMC2_KIT
UVMC2_KIT   := $(abspath $(dir $(lastword $(MAKEFILE_LIST)))../uvmc2-starter-kit)
endif
UVM2_SDK    ?= $(UVMC2_KIT)/sdk/uvm2-sdk
RP2350_SDK  ?= $(UVMC2_KIT)/sdk/rp2350-sdk
VPY_C_SDK   ?= $(UVMC2_KIT)/sdk/vpy-c
PITREX_INC  ?= $(UVMC2_KIT)/sdk/pitrex-sim/include
AAE_DIR     ?= $(UVMC2_KIT)/third_party/aae

# The game: the arcade machine hand-ported to C (src/sw, from Star Wars Enhanced) and the Vectrex side (src/vx).
SW_SRCS      = $(wildcard src/sw/core/*.c src/sw/avg/*.c src/sw/mbox/*.c src/sw/game/*.c src/sw/sound/*.c)
VX_SRCS      = src/vx/main.c src/vx/render.c src/vx/input.c src/vx/menu.c src/vx/settings.c src/vx/romload.c
ZIP_SRCS     = $(AAE_DIR)/romzip.c $(AAE_DIR)/puff.c   # romzip.c includes junzip.c (without stdio on the cartridge)
VPY_SRCS     = $(VPY_C_SDK)/vpy.c
GAME_SRCS    = $(SW_SRCS) $(VX_SRCS) $(ZIP_SRCS) $(VPY_SRCS)
GAME_HDRS    = $(wildcard src/sw/*/*.h src/vx/*.h)
INCS         = -Isrc/sw -Isrc/vx -I$(VPY_C_SDK)/include -I$(PITREX_INC) -I$(AAE_DIR)

# ── Host ────────────────────────────────────────────────────────────────────
HOST_CC      ?= gcc
SDL_INC      ?= -IC:/msys64/mingw64/include/SDL2
SDL_LIB      ?= -LC:/msys64/mingw64/lib -lSDL2
HOST_FLAGS    = -DSW_HOST -O2 -std=gnu11 -Wall -Wextra -Wno-unused-parameter -Wno-sign-compare $(INCS) $(SDL_INC) $(DEBUG_DEFS)

.DEFAULT_GOAL := host

HOST_EXE ?= build/sw_host.exe
host: $(HOST_EXE)

$(HOST_EXE): $(GAME_SRCS) $(GAME_HDRS) host/host_sdl.c host/host_plat.c
	mkdir -p build
	$(HOST_CC) $(HOST_FLAGS) $(GAME_SRCS) host/host_sdl.c host/host_plat.c -o $@ $(SDL_LIB)

# Cost measurement: the game with the REAL stroke generator of the SDK (uvm2_draw.c) on a simulated bus. Needs the
# Rust beam model for the host (once: rustup target add x86_64-pc-windows-gnu). See host/host_cost.c.
RUST_LIB = build/rust/x86_64-pc-windows-gnu/release/libvectrex_draw_cabi.a
$(RUST_LIB):
	cd $(UVMC2_KIT)/sdk/vectrex-draw/cabi && cargo build --release --target x86_64-pc-windows-gnu --target-dir $(abspath build/rust)

# uvm2_draw.c reads the chip's timer register (0x400B000C) in the single-core path; on the PC a copy replaces that with uvm2_now_us().
build/uvm2_draw_bench.c: $(UVM2_SDK)/uvm2_draw.c
	mkdir -p build
	sed 's/\*(volatile uint32_t \*)0x400B000Cu/uvm2_now_us()/' $< > $@

cost: build/sw_cost.exe

build/sw_cost.exe: $(GAME_SRCS) $(GAME_HDRS) host/host_cost.c host/host_plat.c $(RUST_LIB) build/uvm2_draw_bench.c
	$(HOST_CC) -O2 -std=gnu11 -w -DSW_HOST -DSW_COST -DUVM2_BENCH_NO_CORE1 -DUVM2_HOST -DUVM2_HZ=0 -DUVM2_CMD_CAPACITY=65536 $(INCS) -I$(UVM2_SDK) \
	    $(GAME_SRCS) host/host_cost.c host/host_plat.c build/uvm2_draw_bench.c $(RUST_LIB) -o $@

# ── UVMC2 ───────────────────────────────────────────────────────────────────
UVM2_NAME    = starwars
UVM2_SRCS    = $(GAME_SRCS) src/vx/plat.c
UVM2_CC      = arm-none-eabi-gcc
UVM2_CXX     = arm-none-eabi-gcc
UVM2_OBJCOPY = arm-none-eabi-objcopy

UVM2_CFLAGS  = -mthumb -mcpu=cortex-m33 -mfloat-abi=soft -ffreestanding -O2 -std=gnu11 \
               -ffunction-sections -fdata-sections -DVPY_RP2350 -DROMZIP_NO_STDIO \
               $(INCS) -I$(UVM2_SDK) $(DEBUG_DEFS) $(EXTRA_DEFS)

# The PSRAM (8 MB) has to be on: the ROM zips land there at start-up (src/vx/plat.c, vx_big_buffer).
UVM2_PSRAM_START = 1

# RAM (the image lies entirely in SRAM, about 500 KB): buffers of the kit that do nothing here:
#  - the kit's romset buffer (this game reads its zips into PSRAM itself, src/vx/romload.c): to 256 bytes;
#  - the stroke buffer of libvpy (only for the error message without ROMs): 64 strokes.
UVM2_CFLAGS += -DUVM2_ROMZIP_MAX=256u -DVPY_SB_MAX=64

# The command list: 2 buffers of capacity * 3 bytes. Measured (make cost, profile ARCADE): up to 20931 commands in a
# frame (instruction page unshortened, about 1650 strokes); in the game at most about 14500, BALANCED under 10000. Since
# the sound (2026-10-14) 16384 instead of 20480, otherwise the image does not fit; since the stroke buffer (24 KB,
# render.c sb_flush) 12288. More than fits is left out by the renderer (src/vx/render.c, vx_rstats.list_full),
# instead of the SDK cutting off in the middle of a stroke (uvm2_stats.dropped must stay 0).
UVM2_CMD_CAPACITY = 12288
UVM2_PIO_STREAM ?= 1
UVM2_HZ ?= 50

include $(UVM2_SDK)/uvm2.mk

# THE SD CARD IS A FOLDER: ../sdcard/ (owner's requirement 2026-10-15: only ONE place). There lie roms/, config/
# and the two images: the normal one (core at the clock the firmware leaves, 150 MHz) and one with 300 MHz
# (UVM2_SYS_MHZ, in the kit "tried on one console, optional"). Copy the whole folder onto the card.
# The ROMs (roms/starwars.zip from the owner's MAME set) are added by hand.
SD_DIR  = ../sdcard
SD_NAME = Star Wars
sd: uvm2
	$(MAKE) uvm2 UVM2_BUILD=build_uvm2_300 UVM2_SYS_MHZ=300 < /dev/null
	mkdir -p "$(SD_DIR)/roms" "$(SD_DIR)/config"
	cp build_uvm2/$(UVM2_NAME).um2 "$(SD_DIR)/$(SD_NAME).um2"
	cp build_uvm2_300/$(UVM2_NAME).um2 "$(SD_DIR)/$(SD_NAME) 300.um2"
	@echo "=== SD card: $(SD_DIR)/ (copy the whole folder onto the card; roms/starwars.zip from the owner's MAME set) ==="

clean:
	rm -rf build build_uvm2 build_uvm2_300

.PHONY: host cost sd clean
