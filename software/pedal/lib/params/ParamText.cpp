#include "lib/params/ParamText.h"

#include <cmath>
#include <cstdio>
#include <strings.h>

bool ParseNumber(const char *s, float *out)
{
    bool negative = (*s == '-');
    if (*s == '-' || *s == '+') s++;
    float value = 0.0f, scale = 1.0f;
    bool digits = false, point = false;
    for (; *s; s++) {
        if (*s >= '0' && *s <= '9') {
            digits = true;
            if (point) {
                scale *= 0.1f;
                value += (float) (*s - '0') * scale;
            } else {
                value = value * 10.0f + (float) (*s - '0');
            }
        } else if (*s == '.' && !point) {
            point = true;
        } else if ((*s == 'e' || *s == 'E') && digits) {  // An exponent: 1e-4
            s++;
            bool down = (*s == '-');
            if (*s == '-' || *s == '+') s++;
            if (!*s) return false;
            int e = 0;
            for (; *s; s++) {
                if (*s < '0' || *s > '9' || e > 38) return false;
                e = e * 10 + (*s - '0');
            }
            for (; e > 0; e--) value = down ? value * 0.1f : value * 10.0f;
            break;
        } else {
            return false;
        }
    }
    if (!digits) return false;
    *out = negative ? -value : value;
    return true;
}

bool ParseParamValue(const ParamDesc &d, const char *text, float *value)
{
    if (d.labels) {
        long n = lroundf(d.max - d.min);
        for (long l = 0; l <= n; l++) {
            if (strcasecmp(text, d.labels[l]) == 0) {
                *value = d.min + (float) l;
                return true;
            }
        }
    }
    return ParseNumber(text, value);
}

void FormatValue(float v, char *buf, size_t size)
{
    long milli = lroundf(v * 1000.0f);
    bool negative = milli < 0;
    unsigned long mag = (unsigned long) (negative ? -milli : milli);
    unsigned long whole = mag / 1000, frac = mag % 1000;
    char fracStr[5] = "";
    if (frac) {
        fracStr[0] = '.';
        fracStr[1] = (char) ('0' + frac / 100);
        fracStr[2] = (char) ('0' + frac / 10 % 10);
        fracStr[3] = (char) ('0' + frac % 10);
        fracStr[4] = '\0';
        for (int i = 3; i > 0 && fracStr[i] == '0'; i--) fracStr[i] = '\0';
    }
    snprintf(buf, size, "%s%lu%s", negative ? "-" : "", whole, fracStr);
}

const char *ParamLabel(const ParamDesc &d, float v)
{
    if (!d.labels) return nullptr;
    long i = lroundf(v - d.min);
    long n = lroundf(d.max - d.min);
    return (i >= 0 && i <= n) ? d.labels[i] : nullptr;
}

const char *CurveName(Curve c)
{
    switch (c) {
    case Curve::Log:     return "log";
    case Curve::Stepped: return "step";
    default:             return "lin";
    }
}
