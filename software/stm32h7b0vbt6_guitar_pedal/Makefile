# Command-line build for the STM32H7B0 guitar pedal (as the CubeIDE Debug config, with the drivers built small).
#   make            build build/pedal.elf/.hex/.bin
#   make BENCH=1    also build in "bench pitch" (app/Bench.h): measures what the pitch detector costs on this
#                   chip. It adds ~34 KB, about a quarter of the 128 KB flash, so it's off by default.
#                   ("bench fx", what each effect costs, is always there)
#   make flash      build and program via ST-LINK (OpenOCD)
#   make clean

TARGET  := pedal
BUILD   := build
# Where the chain's and envelope files' objects and the firmware itself (.elf/.hex/.bin) go. The rest is built in
# $(BUILD), the same for every chain. The web app's hosted mode gives each user their own OUT, CHAIN_DIR and
# ENV_DIR (make OUT=... CHAIN_DIR=... ENV_DIR=...), so the shared code is built once for everyone.
OUT     := $(BUILD)

ifeq ($(OS),Windows_NT)
# Recipes need a POSIX shell (find, mkdir -p, rm -rf): use Git for Windows' sh. Toolchain is expected on PATH.
GIT_USR_BIN ?= C:/Program Files/Git/usr/bin
export PATH := $(GIT_USR_BIN);$(PATH)
SHELL := sh.exe
TOOLCHAIN ?= arm-none-eabi-
endif
TOOLCHAIN ?= /opt/arm-gnu-toolchain-13.2.Rel1-x86_64-arm-none-eabi/bin/arm-none-eabi-
CC      := $(TOOLCHAIN)gcc
CXX     := $(TOOLCHAIN)g++
OBJCOPY := $(TOOLCHAIN)objcopy
SIZE    := $(TOOLCHAIN)size

DAISYSP := ../deps/DaisySP/Source
# Other people's code that effects wrap: #include "airwindows/src/..." from a wrapper, which compiles it
DEPS    := ../deps
UTIL    := ../util
# Our own code: platform/ (hardware), app/ (the pedal). See ARCHITECTURE.md
PEDAL   := ../pedal

C_SRCS   := $(shell find Core Drivers -name '*.c') $(shell find $(PEDAL)/effects -name '*.c')
# Chain to build: one file in $(CHAIN_DIR) (make CHAIN=<name>). Every envelope file in $(ENV_DIR) goes in.
CHAIN_DIR := $(PEDAL)/app/chains
ENV_DIR   := $(PEDAL)/app/envelopes
CHAIN   ?= flinch
CHAINS  := $(notdir $(basename $(wildcard $(CHAIN_DIR)/*.cpp)))
ifeq ($(filter $(CHAIN),$(CHAINS)),)
$(error Unknown CHAIN '$(CHAIN)'. Available: $(CHAINS))
endif

CXX_SRCS := $(shell find Core $(PEDAL) -name '*.cpp' -not -path '*/app/chains/*' -not -path '*/app/envelopes/*') $(shell find $(DAISYSP) -name '*.cpp') $(wildcard $(UTIL)/*.cpp)
ENV_SRCS := $(wildcard $(ENV_DIR)/*.cpp)
ASM_SRCS := Core/Startup/startup_stm32h7b0vbtx.s

MCU  := -mcpu=cortex-m7 -mthumb -mfpu=fpv5-d16 -mfloat-abi=hard
DEFS := -DDEBUG -DUSE_PWR_LDO_SUPPLY -DUSE_HAL_DRIVER -DSTM32H7B0xx
BENCH ?= 0
ifeq ($(BENCH),1)
DEFS += -DPEDAL_BENCH_PITCH
endif
INCS := -ICore/Inc -IDrivers/STM32H7xx_HAL_Driver/Inc -IDrivers/STM32H7xx_HAL_Driver/Inc/Legacy \
        -IDrivers/CMSIS/Device/ST/STM32H7xx/Include -IDrivers/CMSIS/Include \
        -I$(PEDAL) -I$(DAISYSP) -I$(DAISYSP)/Utility -I$(UTIL) -isystem $(DEPS) -isystem $(DEPS)/mutable
COMMON := $(MCU) $(DEFS) $(INCS) -g3 -ffunction-sections -fdata-sections -Wall -MMD -MP --specs=nano.specs

# The drivers (C) are built small: -O0 takes 22 KB more of the 128 KB flash. To step through them, put -O0 back
CFLAGS   := $(COMMON) -std=gnu11 -Os
CXXFLAGS := $(COMMON) -std=gnu++20 -O3 -fno-exceptions -fno-rtti -fno-use-cxa-atexit
# The linker script: tools/bench gives one with more flash, to size a firmware of every module (too big to fit)
LDSCRIPT ?= STM32H7B0VBTX_FLASH.ld
LDFLAGS  := $(MCU) -T$(LDSCRIPT) --specs=nano.specs --specs=nosys.specs \
            -Wl,--gc-sections -Wl,-Map=$(OUT)/$(TARGET).map -static \
            -Wl,--start-group -lc -lm -lstdc++ -lsupc++ -Wl,--end-group

# Map ../ paths into the build dir so objects don't escape it
obj = $(patsubst %,$(BUILD)/%.o,$(subst ../,_up/,$(1)))
# The chain's and the envelope files' objects go in $(OUT), wherever their sources are
CHAIN_OBJ := $(OUT)/chain/$(CHAIN).cpp.o
ENV_OBJS  := $(patsubst $(ENV_DIR)/%,$(OUT)/envelopes/%.o,$(ENV_SRCS))
OBJS := $(call obj,$(C_SRCS)) $(call obj,$(CXX_SRCS)) $(call obj,$(ASM_SRCS)) $(CHAIN_OBJ) $(ENV_OBJS)

all: $(OUT)/$(TARGET).elf $(OUT)/$(TARGET).hex $(OUT)/$(TARGET).bin

$(CHAIN_OBJ): $(CHAIN_DIR)/$(CHAIN).cpp ; @mkdir -p $(@D); $(CXX) $(CXXFLAGS) -c $< -o $@
$(ENV_OBJS): $(OUT)/envelopes/%.o: $(ENV_DIR)/% ; @mkdir -p $(@D); $(CXX) $(CXXFLAGS) -c $< -o $@

# C under pedal/ is an effect's audio code: for speed, as the C++ (the drivers are built small)
$(BUILD)/_up/pedal/%: CFLAGS := $(COMMON) -std=gnu11 -O3
# Built again when the flags here change
$(call obj,$(C_SRCS)): Makefile
$(BUILD)/_up/%.c.o: ../%.c ; @mkdir -p $(@D); $(CC) $(CFLAGS) -c $< -o $@
$(BUILD)/_up/%.cpp.o: ../%.cpp ; @mkdir -p $(@D); $(CXX) $(CXXFLAGS) -c $< -o $@
$(BUILD)/%.c.o: %.c ; @mkdir -p $(@D); $(CC) $(CFLAGS) -c $< -o $@
$(BUILD)/%.cpp.o: %.cpp ; @mkdir -p $(@D); $(CXX) $(CXXFLAGS) -c $< -o $@
$(BUILD)/%.s.o: %.s ; @mkdir -p $(@D); $(CC) $(MCU) -x assembler-with-cpp -c $< -o $@

# Marks which chain the last link used, so switching CHAIN always relinks
CHAIN_STAMP := $(OUT)/chain.$(CHAIN)
$(CHAIN_STAMP): ; @mkdir -p $(@D); rm -f $(OUT)/chain.*; touch $@
# The same for BENCH: app/Bench.cpp is built with or without bench pitch
BENCH_STAMP := $(BUILD)/bench.$(BENCH)
$(BENCH_STAMP): ; @mkdir -p $(@D); rm -f $(BUILD)/bench.*; touch $@
$(call obj,$(PEDAL)/app/Bench.cpp): $(BENCH_STAMP)

$(OUT)/$(TARGET).elf: $(OBJS) $(CHAIN_STAMP)
	$(CXX) $(OBJS) $(LDFLAGS) -o $@
	$(SIZE) $@

%.hex: %.elf ; $(OBJCOPY) -O ihex $< $@
%.bin: %.elf ; $(OBJCOPY) -O binary $< $@

flash: $(OUT)/$(TARGET).elf
	openocd -f interface/stlink.cfg -f target/stm32h7x.cfg \
	  -c "program $< verify reset exit"

clean: ; rm -rf $(BUILD)

-include $(OBJS:.o=.d)
.PHONY: all flash clean
