# QW Hawk v1.0 — STM32H743IIT6 application, separate from the debug probe
CROSS ?= arm-none-eabi-
CC := $(CROSS)gcc
OBJ := $(CROSS)objcopy
BIN := build/QW-Hawk-H743-Rev4
CPU := -mcpu=cortex-m7 -mthumb -mfpu=fpv5-d16 -mfloat-abi=hard
INC := -ICore/Inc -Ivendor/hal/Inc -Ivendor/device -Ivendor/arm -Ivendor/fatfs
DEF := -DUSE_HAL_DRIVER -DSTM32H743xx -DUSE_PWR_LDO_SUPPLY -DHSE_VALUE=8000000UL
CFLAGS := $(CPU) $(INC) $(DEF) -std=gnu11 -O2 -g1 -ffile-prefix-map=$(CURDIR)=. -ffunction-sections -fdata-sections -Wall -Wextra -MMD -MP
CSRC := $(wildcard Core/Src/*.c vendor/hal/Src/*.c) vendor/fatfs/ff.c
OBJS := $(patsubst %.c,build/%.o,$(CSRC)) build/startup.o
.PHONY: all clean test
all: $(BIN).bin $(BIN).hex
	$(CROSS)size $(BIN).elf
build/%.o: %.c
	@mkdir -p $(@D)
	@$(CC) $(CFLAGS) $(EXTRA_CFLAGS) -c $< -o $@
build/startup.o: Core/Startup/startup_stm32h743iitx.s
	@mkdir -p $(@D)
	@$(CC) $(CPU) -c $< -o $@
$(BIN).elf: $(OBJS) STM32H743IITX_FLASH.ld
	$(CC) $(CPU) -nostartfiles $(EXTRA_LDFLAGS) -T STM32H743IITX_FLASH.ld -Wl,--gc-sections,-Map=$(@:.elf=.map) $(OBJS) -Wl,--start-group -lc -lm -lnosys -lgcc -Wl,--end-group -o $@
$(BIN).bin: $(BIN).elf
	$(OBJ) -O binary $< $@
$(BIN).hex: $(BIN).elf
	$(OBJ) -O ihex $< $@
clean:
	rm -rf build
test:
	@mkdir -p build
	cc -std=gnu11 -O2 -Wall -Wextra -Werror -ICore/Inc tests/native.c Core/Src/processing.c Core/Src/geofence.c Core/Src/protocol.c Core/Src/config.c -lm -o build/tests
	./build/tests
	sh tests/test-link.sh
-include $(OBJS:.o=.d)
