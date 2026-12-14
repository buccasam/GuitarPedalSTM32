// Parameter values as text: parsing what people type, and printing values compactly.
// Shared by the UART console (app/Remote) and the PC render tool.
#pragma once

#include <cstddef>

#include "lib/params/ParamDesc.h"

// Parses a plain decimal number ("1000", "-6.5", ".25"). The C library's strtof would work too, but on
// the pedal it costs ~8 KB of flash for exponents and hex floats we don't need.
bool ParseNumber(const char *text, float *value);

// A number, or for Stepped parameters with labels, one of the labels ("1/8", "sine"; any case).
bool ParseParamValue(const ParamDesc &desc, const char *text, float *value);

// Up to 3 decimals, trailing zeros removed: "1000", "0.707", "-6.5".
void FormatValue(float value, char *buf, size_t size);

// The label for a Stepped value, or nullptr if the parameter has none.
const char *ParamLabel(const ParamDesc &desc, float value);

// "lin", "log" or "step"
const char *CurveName(Curve curve);
