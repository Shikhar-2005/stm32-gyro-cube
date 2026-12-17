# Gyro 3D visualizer - STM32F429I-DISC1 + FreeRTOS
# Build:  make            Flash:  make flash        Clean:  make clean

TARGET  = gyro3d
BUILD   = build

# Toolchain and programmer bundled with STM32CubeIDE (change if yours differ)
ST_PLUGINS = C:/ST/STM32CubeIDE_1.19.0/STM32CubeIDE/plugins
GCC_DIR    = $(ST_PLUGINS)/com.st.stm32cube.ide.mcu.externaltools.gnu-tools-for-stm32.14.3.rel1.win32_1.0.100.202602081740/tools/bin
PROG       = $(ST_PLUGINS)/com.st.stm32cube.ide.mcu.externaltools.cubeprogrammer.win32_2.2.500.202603051304/tools/bin/STM32_Programmer_CLI.exe

CC      = $(GCC_DIR)/arm-none-eabi-gcc
OBJCOPY = $(GCC_DIR)/arm-none-eabi-objcopy
SIZE    = $(GCC_DIR)/arm-none-eabi-size

SRC = $(wildcard src/*.c) \
      lib/FreeRTOS/tasks.c lib/FreeRTOS/queue.c lib/FreeRTOS/list.c lib/FreeRTOS/port.c

INC = -Isrc -Ilib/CMSIS -Ilib/FreeRTOS -Ilib/FreeRTOS/include

CPU    = -mcpu=cortex-m4 -mthumb -mfpu=fpv4-sp-d16 -mfloat-abi=hard
CFLAGS = $(CPU) -DSTM32F429xx $(INC) -O2 -g3 -std=gnu11 -Wall -Wextra \
         -Wno-unused-parameter -ffunction-sections -fdata-sections \
         -fno-math-errno -fsingle-precision-constant
LDFLAGS = $(CPU) -Tstm32f429zi.ld -Wl,--gc-sections -Wl,-Map=$(BUILD)/$(TARGET).map \
          -nostartfiles --specs=nano.specs --specs=nosys.specs -lm

OBJ = $(patsubst %.c,$(BUILD)/%.o,$(SRC))

all: $(BUILD)/$(TARGET).elf $(BUILD)/$(TARGET).bin
	$(SIZE) $(BUILD)/$(TARGET).elf

$(BUILD)/%.o: %.c
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -MMD -c $< -o $@

$(BUILD)/$(TARGET).elf: $(OBJ) stm32f429zi.ld
	$(CC) $(OBJ) $(LDFLAGS) -o $@

$(BUILD)/$(TARGET).bin: $(BUILD)/$(TARGET).elf
	$(OBJCOPY) -O binary $< $@

flash: $(BUILD)/$(TARGET).elf
	"$(PROG)" -c port=SWD mode=UR -w $< -v -rst

clean:
	rm -rf $(BUILD)

-include $(OBJ:.o=.d)
.PHONY: all flash clean
