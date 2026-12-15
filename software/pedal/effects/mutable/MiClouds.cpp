#include "effects/mutable/MiClouds.h"

#include <cmath>

// Mutable's PC tests define this too: no hardware, no assembly
#define TEST
#include "clouds/dsp/granular_processor.cc"
#include "clouds/dsp/correlator.cc"
#include "clouds/dsp/mu_law.cc"
#include "clouds/dsp/pvoc/frame_transformation.cc"
#include "clouds/dsp/pvoc/phase_vocoder.cc"
#include "clouds/dsp/pvoc/stft.cc"
#include "clouds/resources.cc"
#include "stmlib/dsp/atan.cc"
#include "stmlib/dsp/units.cc"
#include "stmlib/utils/random.cc"
#undef TEST

namespace {

const char *const kModeLabels[] = {"grains", "stretch", "loop", "spectral"};
const char *const kFreezeLabels[] = {"off", "on"};
enum { kMode, kPosition, kSize, kPitch, kDensity, kTexture, kFeedback, kReverb, kFreeze };
const ParamDesc kParams[] = {
    {"mode", "Mode", 0.0f, 3.0f, 0.0f, "", Curve::Stepped, kModeLabels},
    {"position", "Position", 0.0f, 1.0f, 0.2f, "", Curve::Linear},
    {"size", "Size", 0.0f, 1.0f, 0.5f, "", Curve::Linear},
    {"pitch", "Pitch", -24.0f, 24.0f, 0.0f, "st", Curve::Linear},
    {"density", "Density", 0.0f, 1.0f, 0.75f, "", Curve::Linear},
    {"texture", "Texture", 0.0f, 1.0f, 0.6f, "", Curve::Linear},
    {"feedback", "Feedback", 0.0f, 1.0f, 0.2f, "", Curve::Linear},
    {"reverb", "Reverb", 0.0f, 1.0f, 0.3f, "", Curve::Linear},
    {"freeze", "Freeze", 0.0f, 1.0f, 0.0f, "", Curve::Stepped, kFreezeLabels},
};

struct State {
    clouds::GranularProcessor clouds;
    // As much as the module has
    alignas(8) uint8_t large[118784];
    alignas(8) uint8_t small[65536 - 128];
};

}  // namespace

const ParamDesc *MiClouds::Params(size_t &count) const
{
    count = sizeof(kParams) / sizeof(kParams[0]);
    return kParams;
}

void MiClouds::Init(float)
{
    State &s = state_.Renew<State>();
    stmlib::Random::Seed(1);
    s.clouds.Init(s.large, sizeof(s.large), s.small, sizeof(s.small));
    s.clouds.set_num_channels(1);
    s.clouds.set_playback_mode(clouds::PLAYBACK_MODE_GRANULAR);
    s.clouds.Prepare();
}

void MiClouds::Update(const float *p, const Context &)
{
    State &s = state_.As<State>();
    s.clouds.set_playback_mode((clouds::PlaybackMode) (int) p[kMode]);
    clouds::Parameters &to = *s.clouds.mutable_parameters();
    to.position = p[kPosition];
    to.size = p[kSize];
    to.pitch = p[kPitch];
    to.density = p[kDensity];
    to.texture = p[kTexture];
    to.feedback = p[kFeedback];
    to.reverb = p[kReverb];
    to.dry_wet = 1.0f;  // mix does that
    to.stereo_spread = 0.0f;
    to.trigger = false;
    to.gate = false;
    to.freeze = p[kFreeze] >= 0.5f;
}

void MiClouds::Process(float *buf, size_t frames)
{
    State &s = state_.As<State>();
    while (frames > 0) {
        size_t n = frames < clouds::kMaxBlockSize ? frames : clouds::kMaxBlockSize;
        clouds::ShortFrame io[clouds::kMaxBlockSize];
        for (size_t i = 0; i < n; i++) io[i].l = io[i].r = (short) (32767.0f * fmaxf(-1.0f, fminf(1.0f, buf[i])));
        s.clouds.Process(io, io, n);
        for (size_t i = 0; i < n; i++) buf[i] = (float) io[i].l / 32768.0f;
        s.clouds.Prepare();  // The module does this between blocks, outside its audio interrupt
        buf += n;
        frames -= n;
    }
}
