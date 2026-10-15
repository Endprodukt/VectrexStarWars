# Star Wars (Atari 1983) fuer Vectrex + UVMC2 — Build.
#
#   source ../tools/env.sh                (einmal je Shell; Pfade der Werkzeuge)
#   mingw32-make host  < /dev/null        Simulator am PC -> build/sw_host.exe
#   mingw32-make cost  < /dev/null        Kostenmessung mit dem Strichgenerator des SDK -> build/sw_cost.exe
#   mingw32-make uvm2  < /dev/null        Cartridge-Image -> build_uvm2/starwars.um2
#   mingw32-make sd    < /dev/null        beide Images in den Kartenordner ../sdcard/ (DER eine Ort)
#
# `< /dev/null` ist noetig: ohne geschlossene Standardeingabe haengt mingw32-make in dieser Umgebung.
# Dieselben Quellen (src/) bauen fuer beide Ziele; nur host/ bzw. das SDK der UVMC2 sind verschieden.

ifndef UVMC2_KIT
UVMC2_KIT   := $(abspath $(dir $(lastword $(MAKEFILE_LIST)))../uvmc2-starter-kit)
endif
UVM2_SDK    ?= $(UVMC2_KIT)/sdk/uvm2-sdk
RP2350_SDK  ?= $(UVMC2_KIT)/sdk/rp2350-sdk
VPY_C_SDK   ?= $(UVMC2_KIT)/sdk/vpy-c
PITREX_INC  ?= $(UVMC2_KIT)/sdk/pitrex-sim/include
AAE_DIR     ?= $(UVMC2_KIT)/third_party/aae

# Das Spiel: der von Hand nach C portierte Automat (src/sw, aus Star Wars Enhanced) und der Vectrex-Teil (src/vx).
SW_SRCS      = $(wildcard src/sw/core/*.c src/sw/avg/*.c src/sw/mbox/*.c src/sw/game/*.c src/sw/sound/*.c)
VX_SRCS      = src/vx/main.c src/vx/render.c src/vx/input.c src/vx/menu.c src/vx/settings.c src/vx/romload.c
ZIP_SRCS     = $(AAE_DIR)/romzip.c $(AAE_DIR)/puff.c   # romzip.c bindet junzip.c ein (ohne stdio auf der Cartridge)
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

# Kostenmessung: das Spiel mit dem ECHTEN Strichgenerator des SDK (uvm2_draw.c) auf simuliertem Bus. Braucht das
# Rust-Strahlmodell fuer den Host (einmal: rustup target add x86_64-pc-windows-gnu). Siehe host/host_cost.c.
RUST_LIB = build/rust/x86_64-pc-windows-gnu/release/libvectrex_draw_cabi.a
$(RUST_LIB):
	cd $(UVMC2_KIT)/sdk/vectrex-draw/cabi && cargo build --release --target x86_64-pc-windows-gnu --target-dir $(abspath build/rust)

# uvm2_draw.c liest im Einzelkern-Pfad das Zeitregister des Chips (0x400B000C); am PC ersetzt eine Kopie das durch uvm2_now_us().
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

# Das PSRAM (8 MB) muss an sein: dort landen beim Start die ROM-Zips (src/vx/plat.c, vx_big_buffer).
UVM2_PSRAM_START = 1

# RAM (das Image liegt ganz im SRAM, rund 500 KB): Puffer des Kits, die hier nichts tun:
#  - der Romset-Puffer des Kits (dieses Spiel liest seine Zips selbst ins PSRAM, src/vx/romload.c): auf 256 Byte;
#  - der Strichpuffer von libvpy (nur fuer die Fehlermeldung ohne ROMs): 64 Striche.
UVM2_CFLAGS += -DUVM2_ROMZIP_MAX=256u -DVPY_SB_MAX=64

# Die Kommandoliste: 2 Puffer je Kapazitaet * 3 Byte. Gemessen (make cost, Profil ARCADE): bis 20931 Befehle im Bild
# (Anleitungsseite ungekuerzt, rund 1650 Striche); im Spiel hoechstens rund 14500, BALANCED unter 10000. Seit dem Ton
# (2026-10-14) 16384 statt 20480, sonst passt das Image nicht; seit dem Strichpuffer (24 KB, render.c sb_flush) 12288. Mehr als passt, laesst der Renderer weg (src/vx/render.c, vx_rstats.list_full),
# statt dass das SDK mitten im Strich abschneidet (uvm2_stats.dropped muss 0 bleiben).
UVM2_CMD_CAPACITY = 12288
UVM2_PIO_STREAM ?= 1
UVM2_HZ ?= 50

include $(UVM2_SDK)/uvm2.mk

# DIE SD-KARTE, fertig zum Kopieren: build_uvm2/sd/ enthaelt das Image unter seinem Namen fuer das Menue der UVMC2.
# Die ROMs (roms/starwars.zip aus dem eigenen MAME-Satz) legt man selbst dazu.
# DIE SD-KARTE IST EIN ORDNER: ../sdcard/ (Vorgabe des Besitzers 2026-10-15: nur EIN Ort). Dort liegen roms/,
# config/ und die beiden Images: das normale (Kern mit dem Takt, den die Firmware laesst, 150 MHz) und eines mit
# 300 MHz (UVM2_SYS_MHZ, im Kit "auf einer Konsole erprobt, freiwillig"). Den Ordner ganz auf die Karte kopieren.
SD_DIR  = ../sdcard
SD_NAME = Star Wars
sd: uvm2
	$(MAKE) uvm2 UVM2_BUILD=build_uvm2_300 UVM2_SYS_MHZ=300 < /dev/null
	mkdir -p "$(SD_DIR)/roms" "$(SD_DIR)/config"
	cp build_uvm2/$(UVM2_NAME).um2 "$(SD_DIR)/$(SD_NAME).um2"
	cp build_uvm2_300/$(UVM2_NAME).um2 "$(SD_DIR)/$(SD_NAME) 300.um2"
	@echo "=== SD-Karte: $(SD_DIR)/ (den ganzen Ordner auf die Karte; roms/starwars.zip aus dem eigenen MAME-Satz) ==="

clean:
	rm -rf build build_uvm2 build_uvm2_300

.PHONY: host cost sd clean
