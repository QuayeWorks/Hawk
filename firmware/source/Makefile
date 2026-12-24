# hybridlink - ST-Link/V2-1 compatible firmware (bootloader + application)
# SPDX-License-Identifier: MIT

BOARD   ?= hawk
PORT    ?= gd32f103
CROSS   ?= arm-none-eabi-
PICO ?= /usr/lib/picolibc/arm-none-eabi
LIBC_SPECS ?= $(PICO)/picolibc.specs
LIBC_INC   ?= $(PICO)/include
CC      := $(CROSS)gcc
OBJCOPY := $(CROSS)objcopy
SIZE    := $(CROSS)size
BUILD   ?= build

TUSB    := lib/tinyusb/src
PORTDIR := port/$(PORT)

include $(PORTDIR)/port.mk

CFLAGS  += --specs=$(LIBC_SPECS) -isystem $(LIBC_INC) $(PORT_CFLAGS) -Os -g3 -std=gnu11 -Wall -Wextra -Wno-unused-parameter \
           -ffunction-sections -fdata-sections -fno-common \
           -Icommon -Iboards/$(BOARD) -I$(PORTDIR) -I$(PORTDIR)/include -I$(TUSB)
LDFLAGS += $(PORT_CFLAGS) -nostartfiles --specs=$(LIBC_SPECS) \
           -Wl,--gc-sections -L$(PORTDIR) $(if $(PORT_LIBDIR),-L$(PORT_LIBDIR))

TUSB_SRC := $(TUSB)/tusb.c $(TUSB)/common/tusb_fifo.c $(TUSB)/device/usbd.c \
            $(PORT_TUSB_SRC)
COMMON_SRC := common/usb_serial.c $(PORT_SRC)

ST_COMPAT ?= 0
DFU_UPLOAD_ANY := 0
RVSWD_RAW := 0
WCH := 0
WCH_SRC := app/wch.c app/wch_usb.c app/wch_flash.c \
           app/rvswd.c app/rvswd_raw.c app/rvdm.c
BOOT_SRC := $(wildcard bootloader/*.c) $(COMMON_SRC) $(TUSB_SRC) $(TUSB)/class/dfu/dfu_device.c
APP_SRC  := $(wildcard app/*.c) $(COMMON_SRC) $(TUSB_SRC) $(TUSB)/class/cdc/cdc_device.c
ifeq ($(WCH),0)
APP_SRC := $(filter-out $(WCH_SRC),$(APP_SRC))
endif

BOOT_OBJ := $(patsubst %.c,$(BUILD)/bootloader/%.o,$(BOOT_SRC))
APP_OBJ  := $(patsubst %.c,$(BUILD)/app/%.o,$(APP_SRC))

all: $(BUILD)/hybridlink-full.bin

$(BUILD)/bootloader/%.o: %.c
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -DHAWK_LOADER=1 -Ibootloader -DST_COMPAT=$(ST_COMPAT) -DDFU_UPLOAD_ANY=$(DFU_UPLOAD_ANY) -MMD -c $< -o $@

$(BUILD)/app/%.o: %.c
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -Iapp -DRVSWD_RAW=$(RVSWD_RAW) -DWCH=$(WCH) -MMD -c $< -o $@

$(BUILD)/bootloader.elf: $(BOOT_OBJ)
	$(CC) $(LDFLAGS) -T$(PORT_BOOT_LD) -Wl,-Map=$(BUILD)/bootloader.map $^ -o $@
	$(SIZE) $@

$(BUILD)/app.elf: $(APP_OBJ)
	$(CC) $(LDFLAGS) -T$(PORT_APP_LD) -Wl,-Map=$(BUILD)/app.map $^ -o $@
	$(SIZE) $@

$(BUILD)/app.bin: $(BUILD)/app.elf tools/stamp.py
	$(OBJCOPY) -O binary $< $@
	python3 tools/stamp.py $@

%.bin: %.elf
	$(OBJCOPY) -O binary $< $@

# bootloader padded to 16 KiB followed by the application, for SWD flashing
$(BUILD)/hybridlink-full.bin: $(BUILD)/bootloader.bin $(BUILD)/app.bin
	python3 tools/mkimage.py $^ $@

clean:
	rm -rf $(BUILD)

.PHONY: all clean
-include $(BOOT_OBJ:.o=.d) $(APP_OBJ:.o=.d) $(INST_OBJ:.o=.d)

