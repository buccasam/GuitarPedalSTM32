#include "lib/params/ParamRegistry.h"

#include <cmath>
#include <cstring>

bool ParamRegistry::Add(Module &module)
{
    size_t nCommon, nOwn;
    const ParamDesc *common = module.CommonParams(nCommon);
    const ParamDesc *own = module.Params(nOwn);
    if (slotCount_ >= kMaxModules || count_ + nCommon + nOwn > kMaxParams) {
        return false;
    }

    slots_[slotCount_++] = {&module, count_, nCommon, nOwn};
    for (size_t i = 0; i < nCommon; i++) {
        entries_[count_] = {&module, &common[i]};
        values_[count_] = common[i].def;
        count_++;
    }
    for (size_t i = 0; i < nOwn; i++) {
        entries_[count_] = {&module, &own[i]};
        values_[count_] = own[i].def;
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

void ParamRegistry::UpdateAll(const Context &ctx)
{
    for (size_t s = 0; s < slotCount_; s++) {
        const Slot &slot = slots_[s];
        const float *v = &values_[slot.first];
        if (slot.nCommon > 0) {
            slot.module->UpdateCommon(v);
        }
        slot.module->Update(v + slot.nCommon, ctx);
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
    *(volatile float *) &values_[index] = value;  // Read by the audio interrupt
    return value;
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
