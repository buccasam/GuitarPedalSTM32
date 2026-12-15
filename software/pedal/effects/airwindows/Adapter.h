// Airwindows adapter, part 3: runs a plugin as an Effect's insides. Used by the wrappers, after their plugin.
//
// The plugins are stereo; the pedal is mono. Both inputs get the guitar and the left output is kept, so the sound is
// the plugin's own, at the cost of working out both sides. They work in double precision, which the Cortex-M7 does
// in hardware but at a fraction of float's speed.
//
// The plugin lives inside the effect (some are over 1 MB: those only run in the virtual pedal until there's
// hardware with the memory). Init() makes it afresh, which is how Airwindows plugins clear themselves.
#pragma once

#include <cstddef>
#include <cstdlib>

#include "lib/Module.h"
#include "lib/Renew.h"

// parameters: how many. steps[i]: a choice's number of settings (its value is 0..steps-1), or 0 for a 0..1 amount
template <typename Plugin>
void AirwindowsInit(void *mem, float sampleRate)
{
    airwindows::AudioEffectX::sampleRate = sampleRate;
    srand(1);  // They seed their dither and flutter from rand(): the same every time
    Renew(*(Plugin *) mem, (airwindows::audioMasterCallback) nullptr);  // Zeroed too: a few leave some of their state unset
}

template <typename Plugin>
void AirwindowsUpdate(void *mem, const float *params, const unsigned char *steps, size_t count)
{
    Plugin *plugin = (Plugin *) mem;
    for (size_t i = 0; i < count; i++) {
        // A choice: the middle of its slice of 0..1, as the plugin multiplies it back and drops the fraction
        float v = steps[i] ? (params[i] + 0.5f) / (float) steps[i] : params[i];
        plugin->setParameter((int) i, v);
    }
}

template <typename Plugin>
void AirwindowsProcess(void *mem, float *buf, size_t frames)
{
    float right[kMaxBlockFrames], outRight[kMaxBlockFrames];
    while (frames > 0) {
        size_t n = frames < kMaxBlockFrames ? frames : kMaxBlockFrames;
        for (size_t i = 0; i < n; i++) right[i] = buf[i];
        float *in[2] = {buf, right};
        float *out[2] = {buf, outRight};  // Each sample is read before it's written
        ((Plugin *) mem)->processReplacing(in, out, (int) n);
        buf += n;
        frames -= n;
    }
}
