// The chain's own LFOs and envelopes: exactly as many as it asks for (CHAIN_LFOS, CHAIN_ENVELOPES in
// app/Chain.h), made in the chain's file. The engine only reaches them through ChainModulation, so a chain
// without envelopes has no Detector (its 10 KB of input history) and no Envelope code linked in, and one without
// LFOs no Lfo code; unused ones take no RAM and no CPU.
#pragma once

#include <array>
#include <cmath>
#include <cstddef>
#include <type_traits>
#include <utility>

#include "lib/Module.h"
#include "lib/mod/Detector.h"
#include "lib/mod/Envelope.h"
#include "lib/mod/Lfo.h"
#include "lib/mod/ModMatrix.h"

class ChainModulation {
public:
    virtual int  LfoCount() const = 0;
    virtual int  EnvelopeCount() const = 0;
    virtual void Register(void (*add)(Module &)) = 0;  // Their parameters, after the chain's modules
    // Audio, once per block after the modules' Update(): the LFOs' values into the matrix, then the input's power
    // (read before the chain changes it) and each envelope, its trigger reading that or the expression pedal
    virtual void  Process(const float *in, size_t frames, ModMatrix &matrix) = 0;
    virtual float LevelDb() = 0;  // The loudest of the envelopes' levels since the last call (-120 without envelopes)
    virtual float EnvValue(int index) const = 0;
    virtual int   EnvStage(int index) const = 0;
    virtual bool  EnvTriggerOn(int index) const = 0;
};

namespace modulation_detail {

inline constexpr const char *kLfoNames[kMaxLfos] = {"lfoA", "lfoB", "lfoC", "lfoD", "lfoE", "lfoF", "lfoG", "lfoH"};
inline constexpr const char *kEnvNames[kMaxEnvelopes] = {"env1", "env2", "env3", "env4"};

// N modules, each constructed with its name (std::array<T, 0> holds none and builds none)
template <class T, size_t... I>
std::array<T, sizeof...(I)> Bank(const char *const *names, std::index_sequence<I...>)
{
    return {T(names[I])...};
}

struct NoDetector {};

}  // namespace modulation_detail

template <int NL, int NE>
class ChainModulationOf final : public ChainModulation {
    static_assert(NL >= 0 && NL <= kMaxLfos, "CHAIN_LFOS: 0 to 8");
    static_assert(NE >= 0 && NE <= kMaxEnvelopes, "CHAIN_ENVELOPES: 0 to 4");
    using DetectorType = std::conditional_t<(NE > 0), Detector, modulation_detail::NoDetector>;

public:
    int LfoCount() const override { return NL; }
    int EnvelopeCount() const override { return NE; }

    void Register(void (*add)(Module &)) override
    {
        for (Lfo &l : lfos_) add(l);
        if constexpr (NE > 0) {
            detector_.Init();
            for (Envelope &e : envs_) add(e);
        }
    }

    void Process(const float *in, size_t frames, ModMatrix &matrix) override
    {
        for (int i = 0; i < NL; i++) matrix.SetLfo(i, lfos_[i].Value());
        if constexpr (NE > 0) {
            detector_.Process(in, frames);
            const float exp = matrix.SourceValue(ModSource::Exp);
            for (int i = 0; i < NE; i++) {
                envs_[i].Process(detector_, exp, frames);
                matrix.SetEnv(i, envs_[i].Value());
            }
        } else {
            (void) in;
            (void) frames;
        }
    }

    float LevelDb() override
    {
        if constexpr (NE > 0) {
            float pow = 0.0f;
            for (Envelope &e : envs_) {
                float p = e.TakePeakPow();
                if (p > pow) pow = p;
            }
            return pow > 1e-12f ? 10.0f * log10f(pow) : -120.0f;
        } else {
            return -120.0f;
        }
    }
    float EnvValue(int index) const override
    {
        if constexpr (NE > 0) return index >= 0 && index < NE ? envs_[index].Value() : 0.0f;
        else return (void) index, 0.0f;
    }
    bool EnvTriggerOn(int index) const override
    {
        if constexpr (NE > 0) return index >= 0 && index < NE && envs_[index].TriggerOn();
        else return (void) index, false;
    }
    int EnvStage(int index) const override
    {
        if constexpr (NE > 0) return index >= 0 && index < NE ? envs_[index].Stage() : 0;
        else return (void) index, 0;
    }

private:
    std::array<Lfo, NL>      lfos_ = modulation_detail::Bank<Lfo>(modulation_detail::kLfoNames, std::make_index_sequence<NL>());
    DetectorType             detector_;
    std::array<Envelope, NE> envs_ = modulation_detail::Bank<Envelope>(modulation_detail::kEnvNames, std::make_index_sequence<NE>());
};
