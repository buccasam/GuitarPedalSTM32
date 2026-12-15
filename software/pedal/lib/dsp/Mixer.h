// Sums up to eight signals with a gain each, then a master gain: out = (a * gainA + ... + h * gainH) * master.
//
// Name: Mixer
// Groups: Mixing
//
// The chain says how many channels it uses: Mixer blend("blend", 4) has inputs A-D and only their gains
// (default 2: A and B, as it always had).
//
// Parameters:
//   gainA .. gainH  -60..+12 dB   -60 dB means off (one per channel)
//   master          -60..+12 dB   The sum's level
//
// Gain changes ramp across one block, so moving them doesn't click.
#pragma once

#include "lib/Module.h"
#include "lib/dsp/DbGain.h"

class Mixer : public Module {
public:
    static constexpr int kMaxChannels = 8;

    explicit Mixer(const char *name, int channels = 2)
        : Module(name), channels_(channels < 1 ? 1 : (channels > kMaxChannels ? kMaxChannels : channels)) {}

    const ParamDesc *Params(size_t &count) const override;
    void Init(float sampleRate) override;
    void Update(const float *params, const Context &ctx) override;

    int Channels() const { return channels_; }

    bool BenchRun(float *buf, size_t frames) override
    {
        const float *in[kMaxChannels];
        for (int c = 0; c < channels_; c++) in[c] = buf;
        Process(in, buf, frames);
        return true;
    }

    // in[c] for each channel (nullptr: nothing on that input). out may be one of the inputs.
    void Process(const float *const *in, float *out, size_t frames);
    // Two channels, A and B. out may be a or b.
    void Process(const float *a, const float *b, float *out, size_t frames)
    {
        const float *in[] = {a, b};
        Process(in, out, frames);
    }

private:
    int   channels_;
    mutable ParamDesc params_[kMaxChannels + 1] = {};  // This mixer's channel gains, then master
    float target_[kMaxChannels] = {};  // Linear gains wanted
    float gain_[kMaxChannels] = {};    // Linear gains at the end of the last block
    DbGain db_[kMaxChannels + 1] = {DbGain(-60.0f), DbGain(-60.0f), DbGain(-60.0f), DbGain(-60.0f), DbGain(-60.0f),
                                    DbGain(-60.0f), DbGain(-60.0f), DbGain(-60.0f), DbGain(-60.0f)};  // -60 dB: off
    bool  primed_ = false;             // First Update jumps straight to the targets
};
