# Builds the PC render tool for one chain: build/render-<chain>. Use render.sh rather than calling this directly.
#   make CHAIN=flinch

CHAIN   ?= flinch
PEDAL   := ../../pedal
DAISYSP := ../../deps/DaisySP/Source
BUILD   := build
ifeq ($(OS),Windows_NT)
# Recipes and $(shell find ...) need a POSIX shell: use Git for Windows' sh, as the firmware Makefile does
GIT_USR_BIN ?= C:/Program Files/Git/usr/bin
export PATH := $(GIT_USR_BIN);$(PATH)
SHELL := sh.exe
EXE   := .exe
# MinGW g++ adds .exe to what it links
endif

CXX      ?= g++
CXXFLAGS := -std=gnu++20 -O2 -g -Wall -Wextra -MMD -MP -I. -I$(PEDAL) -isystem $(DAISYSP) -isystem $(DAISYSP)/Utility
# Make's default CC is cc, which MinGW doesn't have
ifeq ($(origin CC),default)
CC       := gcc
endif
MINIAUDIO := ../../deps/miniaudio
CFLAGS   := -O2 -g -MMD -MP -w -isystem $(MINIAUDIO)

# Every .cpp under a folder. Make's own wildcard, not $(shell find ... -name '*.cpp'): on Windows the quotes can
# be lost on the way to Git's find, and '*.cpp' then expands to this folder's render.cpp and Wav.cpp
rwildcard = $(foreach d,$(wildcard $(1:=/*)),$(call rwildcard,$d,$2) $(filter $(subst *,%,$2),$d))

# Everything except the hardware: lib/, effects/, the engine, the envelope files and one chain
SRCS := render.cpp Wav.cpp $(PEDAL)/app/Engine.cpp $(PEDAL)/app/Commands.cpp $(PEDAL)/app/chains/$(CHAIN).cpp \
        $(wildcard $(PEDAL)/app/envelopes/*.cpp) \
        $(call rwildcard,$(PEDAL)/lib $(PEDAL)/effects,*.cpp) \
        $(call rwildcard,$(DAISYSP),*.cpp)

# MP3/FLAC input through miniaudio's decoders, when the submodule is there; WAV only without it
ifneq ($(wildcard $(MINIAUDIO)/miniaudio.h),)
SRCS     += miniaudio.c
CXXFLAGS += -DRENDER_DECODER -isystem $(MINIAUDIO)
endif

obj  = $(patsubst %,$(BUILD)/obj/%.o,$(subst ../,_up/,$(1)))
OBJS := $(call obj,$(SRCS))

# Linked under a new name, then swapped in: Windows can't overwrite a program while it runs (the web app's
# Listen keeps one running), but can rename it. The old copy is removed once nothing runs it.
$(BUILD)/render-$(CHAIN)$(EXE): $(OBJS)
	$(CXX) $(OBJS) -o $(BUILD)/render-$(CHAIN).new$(EXE)
	rm -f $(BUILD)/render-$(CHAIN).old*$(EXE) 2>/dev/null; [ ! -e $@ ] || mv -f $@ $(BUILD)/render-$(CHAIN).old$$$$$(EXE)
	mv -f $(BUILD)/render-$(CHAIN).new$(EXE) $@

# DaisySP isn't ours: don't show its warnings
$(BUILD)/obj/_up/_up/deps/%: CXXFLAGS += -w

$(BUILD)/obj/_up/_up/%.cpp.o: ../../%.cpp ; @mkdir -p $(@D); $(CXX) $(CXXFLAGS) -c $< -o $@
$(BUILD)/obj/%.cpp.o: %.cpp ; @mkdir -p $(@D); $(CXX) $(CXXFLAGS) -c $< -o $@
$(BUILD)/obj/%.c.o: %.c ; @mkdir -p $(@D); $(CC) $(CFLAGS) -c $< -o $@

clean: ; rm -rf $(BUILD)

-include $(OBJS:.o=.d)
.PHONY: clean
