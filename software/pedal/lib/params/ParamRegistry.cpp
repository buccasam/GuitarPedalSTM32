#include "lib/params/ParamRegistry.h"

#include <cmath>
#include <cstring>

namespace {

constexpr float kSettled = 1e-4f;  // Smoothing snaps to the target when this close (in position)

float Clamp01(float x)
{
    return x < 0.0f ? 0.0f : (x > 1.0f ? 1.0f : x);
}

}  // namespace

float ParamRegistry::ToPos(const ParamDesc &d, float v)
{
    if (d.max <= d.min) return 0.0f;
    if (d.curve == Curve::Log && d.min > 0.0f) {
        return Clamp01(logf(v / d.min) / logf(d.max / d.min));
    }
    return Clamp01((v - d.min) / (d.max - d.min));
}

float ParamRegistry::FromPos(const ParamDesc &d, float pos)
{
    pos = Clamp01(pos);
    if (d.curve == Curve::Log && d.min > 0.0f) {
        return d.min * powf(d.max / d.min, pos);
    }
    float v = d.min + pos * (d.max - d.min);
    return d.curve == Curve::Stepped ? roundf(v) : v;
}

bool ParamRegistry::Add(Module &module)
{
    size_t nCommon, nOwn;
    const ParamDesc *common = module.CommonParams(nCommon);
    const ParamDesc *own = module.Params(nOwn);
    if (slotCount_ >= kMaxModules || count_ + nCommon + nOwn > kMaxParams) {
        return false;
    }

    slots_[slotCount_++] = {&module, count_, nCommon, nOwn};
    for (size_t i = 0; i < nCommon + nOwn; i++) {
        const ParamDesc &d = i < nCommon ? common[i] : own[i - nCommon];
        entries_[count_] = {&module, &d};
        values_[count_] = effective_[count_] = d.def;
        basePos_[count_] = pos_[count_] = ToPos(d, d.def);
        count_++;
    }
    return true;
}

void ParamRegistry::InitAll(float sampleRate)
{
    for (size_t s = 0; s < slotCount_; s++) {
        slots_[s].module->Init(sampleRate);
    }
}

int ParamRegistry::Find(const char *fullId) const
{
    const char *dot = strchr(fullId, '.');
    if (!dot) {
        return -1;
    }
    size_t moduleLen = (size_t) (dot - fullId);
    for (size_t i = 0; i < count_; i++) {
        const char *name = entries_[i].module->Name();
        if (strlen(name) == moduleLen && strncmp(name, fullId, moduleLen) == 0 &&
            strcmp(entries_[i].desc->id, dot + 1) == 0) {
            return (int) i;
        }
    }
    return -1;
}

float ParamRegistry::Set(int index, float value)
{
    const ParamDesc &d = *entries_[index].desc;
    if (d.curve == Curve::Stepped) {
        value = roundf(value);
    }
    if (value < d.min) value = d.min;
    if (value > d.max) value = d.max;
    // Position first: if the audio side reads between the two writes, it sees the new position with the
    // old value for one block, which only delays the change
    *(volatile float *) &basePos_[index] = ToPos(d, value);
    *(volatile float *) &values_[index] = value;
    return value;
}

float ParamRegistry::SetPos(int index, float pos)
{
    return Set(index, FromPos(*entries_[index].desc, pos));
}

void ParamRegistry::Resolve(const float *offsets, float smoothing)
{
    // The first block starts at the values set so far (setup, preset), instead of fading in from the defaults
    if (!primed_) {
        smoothing = 1.0f;
        primed_ = true;
    }
    for (size_t i = 0; i < count_; i++) {
        const ParamDesc &d = *entries_[i].desc;
        float offset = offsets ? offsets[i] : 0.0f;
        float base = values_[i];

        if (d.curve == Curve::Stepped) {
            // Switches and choices jump; no smoothing
            effective_[i] = offset == 0.0f ? base : FromPos(d, basePos_[i] + offset);
            continue;
        }

        float target = Clamp01(basePos_[i] + offset);
        float p = pos_[i];
        if (p == target) {
            // Settled. With no modulation, hand over the base value itself, so a set value arrives exactly
            if (offset == 0.0f) effective_[i] = base;
            continue;
        }
        p += smoothing * (target - p);
        if (fabsf(target - p) < kSettled) p = target;
        pos_[i] = p;
        effective_[i] = (p == target && offset == 0.0f) ? base : FromPos(d, p);
    }
}

void ParamRegistry::UpdateAll(const Context &ctx)
{
    UpdateFirst(ctx, slotCount_);
}

void ParamRegistry::UpdateFirst(const Context &ctx, size_t n)
{
    if (n > slotCount_) n = slotCount_;
    for (size_t s = 0; s < n; s++) {
        const Slot &slot = slots_[s];
        const float *v = &effective_[slot.first];
        if (slot.nCommon > 0) {
            slot.module->UpdateCommon(v);
        }
        slot.module->Update(v + slot.nCommon, ctx);
    }
}

void ParamRegistry::FullId(int index, char *buf, size_t size) const
{
    if (size == 0) return;
    const char *parts[3] = {entries_[index].module->Name(), ".", entries_[index].desc->id};
    size_t pos = 0;
    for (const char *part : parts) {
        for (; *part && pos + 1 < size; part++) {
            buf[pos++] = *part;
        }
    }
    buf[pos] = '\0';
}
