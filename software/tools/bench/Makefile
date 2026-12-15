# Builds the PC bench tool for one chain file: build/bench-<name>. Use bench.py rather than calling this directly.
#   make CHAIN_SRC=../../pedal/app/chains/playground.cpp NAME=playground
#   make CHAIN_SRC=build/all_modules.cpp NAME=all        (bench.py writes that chain: every module, once)

NAME      ?= all
CHAIN_SRC ?= build/all_modules.cpp
PEDAL     := ../../pedal
DAISYSP   := ../../deps/DaisySP/Source
DEPS      := ../../deps
BUILD     := build
ifeq ($(OS),Windows_NT)
GIT_USR_BIN ?= C:/Program Files/Git/usr/bin
export PATH := $(GIT_USR_BIN);$(PATH)
SHELL := sh.exe
EXE   := .exe
endif

CXX      ?= g++
# A chain of every module needs a registry with room for them all (lib/params/ParamRegistry.h)
TIMED    := 3200
# Times 64 blocks per clock reading (app/Bench.cpp): a PC's clock is too coarse for one 12-frame block. And
# 3200 blocks (0.8 s of audio) per setting, against the pedal's 120: a PC's timings are noisy
CXXFLAGS := -std=gnu++20 -O2 -g -Wall -Wextra -MMD -MP -DPEDAL_BENCH_BATCH=64 -DPEDAL_BENCH_TIMED=$(TIMED) -DPEDAL_MAX_MODULES=512 -DPEDAL_MAX_PARAMS=5120 -I. -I$(PEDAL) -isystem $(DAISYSP) -isystem $(DAISYSP)/Utility -isystem $(DEPS) -isystem $(DEPS)/mutable
ifeq ($(origin CC),default)
CC       := gcc
endif
# For C files under pedal/: an effect can be written in C, with a C++ wrapper (DEVELOPMENT.md, "Porting an effect")
PEDAL_CFLAGS := -std=gnu11 -O2 -g -Wall -Wextra -MMD -MP -I$(PEDAL) -isystem $(DEPS) -isystem $(DEPS)/mutable

rwildcard = $(foreach d,$(wildcard $(1:=/*)),$(call rwildcard,$d,$2) $(filter $(subst *,%,$2),$d))

SRCS := bench.cpp check.cpp $(PEDAL)/app/Engine.cpp $(PEDAL)/app/Commands.cpp $(PEDAL)/app/Bench.cpp \
        $(wildcard $(PEDAL)/app/envelopes/*.cpp) \
        $(call rwildcard,$(PEDAL)/lib $(PEDAL)/effects,*.cpp) $(call rwildcard,$(PEDAL)/effects,*.c) \
        $(call rwildcard,$(DAISYSP),*.cpp)

obj  = $(patsubst %,$(BUILD)/obj/%.o,$(subst ../,_up/,$(1)))
OBJS := $(call obj,$(SRCS))
CHAIN_OBJ := $(BUILD)/chain-$(NAME).o

$(BUILD)/bench-$(NAME)$(EXE): $(OBJS) $(CHAIN_OBJ)
	$(file >$(BUILD)/objs-$(NAME).txt,$(OBJS) $(CHAIN_OBJ))
	$(CXX) @$(BUILD)/objs-$(NAME).txt -o $@

$(CHAIN_OBJ): $(CHAIN_SRC) ; @mkdir -p $(@D); $(CXX) $(CXXFLAGS) -c $< -o $@

$(BUILD)/obj/_up/_up/deps/%: CXXFLAGS += -w
$(BUILD)/obj/_up/_up/%.cpp.o: ../../%.cpp ; @mkdir -p $(@D); $(CXX) $(CXXFLAGS) -c $< -o $@
# An effect's own C files (effects/**/*.c). Their warnings show, as our C++'s do
$(BUILD)/obj/_up/_up/%.c.o: ../../%.c ; @mkdir -p $(@D); $(CC) $(PEDAL_CFLAGS) -c $< -o $@
$(BUILD)/obj/%.cpp.o: %.cpp ; @mkdir -p $(@D); $(CXX) $(CXXFLAGS) -c $< -o $@

clean: ; rm -rf $(BUILD)

-include $(OBJS:.o=.d) $(CHAIN_OBJ:.o=.d)
.PHONY: clean
