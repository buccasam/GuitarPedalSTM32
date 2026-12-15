# Builds the virtual pedal for one chain: build/vpedal-<chain>. Use vpedal.sh rather than calling this directly.
#   make CHAIN=flinch
#
# The pedal's app, engine, effects and one chain, with tools/vpedal standing in for platform/. Sound comes
# from software/deps/miniaudio (git submodule update --init); without it the virtual pedal has no sound card.

CHAIN   ?= flinch
PEDAL   := ../../pedal
DAISYSP := ../../deps/DaisySP/Source
# Other people's code that effects wrap: #include "airwindows/src/..." from a wrapper, which compiles it
DEPS    := ../../deps
MINIAUDIO := ../../deps/miniaudio
BUILD   := build
# The chain's folder: the web app builds its users' own chains from elsewhere (serve.py, cache/user/chains)
CHAIN_DIR := $(PEDAL)/app/chains

ifeq ($(OS),Windows_NT)
# Recipes need a POSIX shell: use Git for Windows' sh, as the firmware Makefile does
GIT_USR_BIN ?= C:/Program Files/Git/usr/bin
export PATH := $(GIT_USR_BIN);$(PATH)
SHELL := sh.exe
EXE   := .exe
# MinGW g++ adds .exe to what it links
LIBS  := -lwinmm -lole32 -luuid -ladvapi32
ASIO  := AudioAsio.cpp
else
LIBS  := -lpthread -lm -ldl
endif

ifeq ($(origin CC),default)
CC       := gcc
endif
CXX      ?= g++
CXXFLAGS := -std=gnu++20 -O2 -g -Wall -Wextra -MMD -MP -DPEDAL_BENCH_PITCH -I. -I$(PEDAL) -isystem $(DAISYSP) -isystem $(DAISYSP)/Utility -isystem $(DEPS) -isystem $(DEPS)/mutable
CFLAGS   := -O2 -g -MMD -MP -isystem $(MINIAUDIO)
# For C files under pedal/: an effect can be written in C, with a C++ wrapper (DEVELOPMENT.md, "Porting an effect")
PEDAL_CFLAGS := -std=gnu11 -O2 -g -Wall -Wextra -MMD -MP -I$(PEDAL) -isystem $(DEPS) -isystem $(DEPS)/mutable

# Every .cpp under a folder (make's own wildcard: see tools/render/Makefile)
rwildcard = $(foreach d,$(wildcard $(1:=/*)),$(call rwildcard,$d,$2) $(filter $(subst *,%,$2),$d))

# The pedal's app and everything it runs, minus the hardware: platform/ is replaced by this folder, except the
# switches' debouncing (Footswitch.cpp, Toggle.cpp), which is the board's own code
SRCS := vpedal.cpp Platform.cpp AudioIO.cpp LivePitch.cpp \
        $(PEDAL)/app/App.cpp $(PEDAL)/app/Remote.cpp $(PEDAL)/app/Bench.cpp $(PEDAL)/app/Engine.cpp $(PEDAL)/app/Commands.cpp \
        $(CHAIN_DIR)/$(CHAIN).cpp $(wildcard $(PEDAL)/app/envelopes/*.cpp) \
        $(PEDAL)/platform/Footswitch.cpp $(PEDAL)/platform/Toggle.cpp \
        $(call rwildcard,$(PEDAL)/lib $(PEDAL)/effects,*.cpp) $(call rwildcard,$(PEDAL)/effects,*.c) \
        $(call rwildcard,$(DAISYSP),*.cpp)

ifneq ($(wildcard $(MINIAUDIO)/miniaudio.h),)
SRCS += AudioMiniaudio.cpp miniaudio.c $(ASIO)
CXXFLAGS += -isystem $(MINIAUDIO)
else
SRCS += AudioNone.cpp
endif

obj  = $(patsubst %,$(BUILD)/obj/%.o,$(subst ../,_up/,$(1)))
OBJS := $(call obj,$(SRCS))

# Linked under a new name, then swapped in, as in tools/render: Windows can't overwrite a running program
$(BUILD)/vpedal-$(CHAIN)$(EXE): $(OBJS)
	$(CXX) $(OBJS) -o $(BUILD)/vpedal-$(CHAIN).new$(EXE) $(LIBS)
	rm -f $(BUILD)/vpedal-$(CHAIN).old*$(EXE) 2>/dev/null; [ ! -e $@ ] || mv -f $@ $(BUILD)/vpedal-$(CHAIN).old$$$$$(EXE)
	mv -f $(BUILD)/vpedal-$(CHAIN).new$(EXE) $@

# Not ours: don't show their warnings
$(BUILD)/obj/_up/_up/deps/%: CXXFLAGS += -w
$(BUILD)/obj/miniaudio.c.o: CFLAGS += -w

$(BUILD)/obj/_up/_up/%.cpp.o: ../../%.cpp ; @mkdir -p $(@D); $(CXX) $(CXXFLAGS) -c $< -o $@
# An effect's own C files (effects/**/*.c). Their warnings show, as our C++'s do
$(BUILD)/obj/_up/_up/%.c.o: ../../%.c ; @mkdir -p $(@D); $(CC) $(PEDAL_CFLAGS) -c $< -o $@
$(BUILD)/obj/%.cpp.o: %.cpp ; @mkdir -p $(@D); $(CXX) $(CXXFLAGS) -c $< -o $@
$(BUILD)/obj/%.c.o: %.c ; @mkdir -p $(@D); $(CC) $(CFLAGS) -c $< -o $@

clean: ; rm -rf $(BUILD)

-include $(OBJS:.o=.d)
.PHONY: clean
