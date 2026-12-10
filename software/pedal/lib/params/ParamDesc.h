// Describes one parameter of a module: its range, default and how to show it.
//
// Every module lists its parameters as a static array of these. The registry builds the full id
// ("<module>.<id>", e.g. "lpf.freq") and the web app builds its controls from them.
#pragma once

#include <cstdint>

enum class Curve : uint8_t {
    Linear,  // Evenly spaced between min and max
    Log,     // Evenly spaced in ratio: frequencies, rates. min must be > 0
    Stepped, // Whole numbers only: switches, choices, counts
};

struct ParamDesc {
    const char *id;     // Short id within the module: "freq"
    const char *name;   // Shown to people: "Frequency"
    float       min;
    float       max;
    float       def;    // Default
    const char *unit;   // "Hz", "dB", "ms", "%", or ""
    Curve       curve;
    const char *const *labels = nullptr;  // Stepped only: one name per value from min to max ("sine", "triangle", ...)
};
