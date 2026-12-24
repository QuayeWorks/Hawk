# TinyUSB uses the F1 FSDEV layout. The CPU, clocks and flash are GD32F103CB.
# SPDX-License-Identifier: MIT
PORT_CFLAGS   := -mcpu=cortex-m3 -mthumb -DCFG_TUSB_MCU=OPT_MCU_STM32F1 -DSTM32F103xB -DGD32F10X_MD -DQW_HAWK_REV4
PORT_SRC      := port/gd32f103/startup.c port/gd32f103/hal.c
PORT_TUSB_SRC := $(TUSB)/portable/st/stm32_fsdev/dcd_stm32_fsdev.c \
                 $(TUSB)/portable/st/stm32_fsdev/fsdev_common.c
PORT_BOOT_LD  := bootloader.ld
PORT_APP_LD   := app.ld
PORT_LIBDIR ?= $(PICO)/lib/thumb/v7-m/nofp
