TARGET := pressure_stm32
BUILD_DIR := build
CC := arm-none-eabi-gcc
OBJCOPY := arm-none-eabi-objcopy
SIZE := arm-none-eabi-size
OBJS := $(BUILD_DIR)/startup.o $(BUILD_DIR)/hw.o $(BUILD_DIR)/st7789.o $(BUILD_DIR)/agr12.o $(BUILD_DIR)/main.o $(BUILD_DIR)/filter.o $(BUILD_DIR)/bp_live.o
CFLAGS := -mcpu=cortex-m3 -mthumb -std=gnu11 -Wall -Wextra -Os -g -ffreestanding -fno-builtin -ffunction-sections -fdata-sections -IInc
LDFLAGS := -mcpu=cortex-m3 -mthumb -Tstm32f103rct6.ld -nostdlib -Wl,--gc-sections -Wl,-Map=$(BUILD_DIR)/$(TARGET).map
.PHONY: all clean flash
all: $(BUILD_DIR)/$(TARGET).bin
$(BUILD_DIR):
	mkdir -p $(BUILD_DIR)
$(BUILD_DIR)/startup.o: startup.c | $(BUILD_DIR)
	$(CC) $(CFLAGS) -c $< -o $@
$(BUILD_DIR)/%.o: Src/%.c | $(BUILD_DIR)
	$(CC) $(CFLAGS) -c $< -o $@
$(BUILD_DIR)/$(TARGET).elf: $(OBJS) stm32f103rct6.ld
	$(CC) $(OBJS) $(LDFLAGS) -lgcc -o $@
	$(SIZE) $@
$(BUILD_DIR)/$(TARGET).bin: $(BUILD_DIR)/$(TARGET).elf
	$(OBJCOPY) -O binary $< $@
flash: $(BUILD_DIR)/$(TARGET).elf
	openocd -f interface/stlink.cfg -f target/stm32f1x.cfg -c "program $(BUILD_DIR)/$(TARGET).elf verify reset exit"
clean:
	rm -rf $(BUILD_DIR)
