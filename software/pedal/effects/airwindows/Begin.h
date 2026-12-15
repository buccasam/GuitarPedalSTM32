// Airwindows adapter, part 1: what an Airwindows plugin's source needs from the VST SDK, cut down to nothing.
//
// The plugins' sources (deps/airwindows/src) are used exactly as published. Each wrapper (effects/airwindows/Aw*.cpp,
// written by tools/port/airwindows.py) includes its plugin's .h and .cpp files between this file and End.h, inside
// namespace airwindows::<plugin>. Here:
//   - AudioEffectX, the VST base class, only knows the sample rate
//   - std::set/std::string, which plugins only use to list what they can do, do nothing: no heap on the pedal
//   - `virtual` is dropped, so the parts the pedal never calls (names, presets, double precision) aren't linked in
//   - `throw`, for parameter numbers that don't exist, becomes a return: the pedal builds without exceptions
// Included once per plugin: no include guard around the macros.
#ifndef EFFECTS_AIRWINDOWS_SHIM
#define EFFECTS_AIRWINDOWS_SHIM

// Everything the sources include, before any of it lands inside a namespace
#include <math.h>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <set>
#include <string>

#define __audioeffect__  // Keeps the plugins from including the SDK's audioeffectx.h

namespace airwindows {

namespace std {  // Found before ::std by the code inside namespace airwindows
using namespace ::std;
struct string {
    string(const char *) {}
};
template <typename T>
struct set {
    void insert(const char *) {}
    int  find(const char *) const { return 0; }
    int  end() const { return 0; }
};
}  // namespace std

typedef int32_t VstInt32;
typedef int     VstPlugCategory;
typedef void   *audioMasterCallback;
enum {
    kVstMaxProgNameLen = 24, kVstMaxParamStrLen = 8, kVstMaxProductStrLen = 64, kVstMaxVendorStrLen = 64,
    kPlugCategEffect = 1,
};

class AudioEffect {};

class AudioEffectX : public AudioEffect {
public:
    static inline float sampleRate = 48000.0f;  // Set before a plugin is made, as some read it in their constructor
    AudioEffectX(audioMasterCallback, int, int) {}
    float getSampleRate() const { return sampleRate; }
    void  setNumInputs(int) {}
    void  setNumOutputs(int) {}
    void  setUniqueID(int) {}
    void  canProcessReplacing() {}
    void  canDoubleReplacing() {}
    void  programsAreChunks(bool) {}
};

inline void vst_strncpy(char *, const char *, size_t) {}
inline void float2string(float, char *, int) {}
inline void int2string(int, char *, int) {}
inline void dB2string(float, char *, int) {}

}  // namespace airwindows

#endif

#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wall"
#pragma GCC diagnostic ignored "-Wextra"
#pragma GCC diagnostic ignored "-Wmultichar"
#pragma GCC diagnostic ignored "-Wunused-function"
#define virtual
#define throw return
