#include "lib/dsp/DbGain.h"

float DbGain::Set(float db)
{
    db_ = db;
    gain_ = db <= muteBelow_ ? 0.0f : powf(10.0f, db / 20.0f);
    valid_ = true;
    return gain_;
}
