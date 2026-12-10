# Builds the PC render tool for one chain: build/render-<chain>. Use render.sh rather than calling this directly.
#   make CHAIN=flinch

CHAIN   ?= flinch
PEDAL   := ../../pedal
DAISYSP := ../../deps/DaisySP/Source
BUILD   := build

CXX      ?= g++
CXXFLAGS := -std=gnu++20 -O2 -g -Wall -Wextra -MMD -MP -I. -I$(PEDAL) -isystem $(DAISYSP) -isystem $(DAISYSP)/Utility

# Everything except the hardware: lib/, effects/, the engine and one chain
SRCS := render.cpp Wav.cpp $(PEDAL)/app/Engine.cpp $(PEDAL)/app/Commands.cpp $(PEDAL)/app/chains/$(CHAIN).cpp \
        $(shell find $(PEDAL)/lib $(PEDAL)/effects -name '*.cpp') \
        $(shell find $(DAISYSP) -name '*.cpp')

obj  = $(patsubst %,$(BUILD)/obj/%.o,$(subst ../,_up/,$(1)))
OBJS := $(call obj,$(SRCS))

$(BUILD)/render-$(CHAIN): $(OBJS)
	$(CXX) $(OBJS) -o $@

# DaisySP isn't ours: don't show its warnings
$(BUILD)/obj/_up/_up/deps/%: CXXFLAGS += -w

$(BUILD)/obj/_up/_up/%.cpp.o: ../../%.cpp ; @mkdir -p $(@D); $(CXX) $(CXXFLAGS) -c $< -o $@
$(BUILD)/obj/%.cpp.o: %.cpp ; @mkdir -p $(@D); $(CXX) $(CXXFLAGS) -c $< -o $@

clean: ; rm -rf $(BUILD)

-include $(OBJS:.o=.d)
.PHONY: clean
