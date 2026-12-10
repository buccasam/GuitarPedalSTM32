#include "app/Remote.h"

#include <cmath>
#include <cstdio>
#include <cstring>
#include <strings.h>

#include "app/Chain.h"
#include "app/Engine.h"
#include "platform/Console.h"

namespace {

// Formats v with up to 3 decimals, trailing zeros removed ("1000", "0.707", "-6.5").
// The console's printf has no float support, to keep the firmware small.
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

// Parses a plain decimal number ("1000", "-6.5", ".25"). The C library's strtof would work too, but it
// costs ~10 KB of flash for exponents and hex floats we don't need.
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
        } else {
            return false;
        }
    }
    if (!digits) return false;
    *out = negative ? -value : value;
    return true;
}

const char *CurveName(Curve c)
{
    switch (c) {
    case Curve::Log:     return "log";
    case Curve::Stepped: return "step";
    default:             return "lin";
    }
}

// The label for value v of a Stepped parameter with labels, or nullptr
const char *LabelFor(const ParamDesc &d, float v)
{
    if (!d.labels) return nullptr;
    long i = lroundf(v - d.min);
    long n = lroundf(d.max - d.min);
    return (i >= 0 && i <= n) ? d.labels[i] : nullptr;
}

void PrintValue(int index)
{
    ParamRegistry &reg = Engine::Params();
    char id[32], value[16];
    reg.FullId(index, id, sizeof(id));
    FormatValue(reg.Get(index), value, sizeof(value));
    const char *label = LabelFor(reg.Desc(index), reg.Get(index));
    const char *unit = reg.Desc(index).unit;
    if (label) {
        Console_Printf("%s %s (%s)\n", id, value, label);
    } else if (unit[0]) {
        Console_Printf("%s %s %s\n", id, value, unit);
    } else {
        Console_Printf("%s %s\n", id, value);
    }
}

}  // namespace

void Remote_PrintTempo()
{
    char bpm[16];
    FormatValue(Engine::Tempo().Bpm(), bpm, sizeof(bpm));
    Console_Printf("tempo %s BPM\n", bpm);
}

namespace {

void List()
{
    ParamRegistry &reg = Engine::Params();
    Console_Printf("chain %s\n", kChainName);
    for (size_t i = 0; i < reg.Count(); i++) {
        const ParamDesc &d = reg.Desc((int) i);
        char id[32], mn[16], mx[16], df[16];
        reg.FullId((int) i, id, sizeof(id));
        FormatValue(d.min, mn, sizeof(mn));
        FormatValue(d.max, mx, sizeof(mx));
        FormatValue(d.def, df, sizeof(df));
        Console_Printf("param %s \"%s\" %s %s %s \"%s\" %s", id, d.name, mn, mx, df, d.unit, CurveName(d.curve));
        if (d.labels) {
            long n = lroundf(d.max - d.min);
            for (long l = 0; l <= n; l++) Console_Printf(" %s", d.labels[l]);
        }
        Console_Write("\n");
    }
}

// Parses a number, or a label of a Stepped parameter. Returns false if it's neither.
bool ParseValue(const ParamDesc &d, const char *text, float *value)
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

bool Set(const char *id, const char *text)
{
    ParamRegistry &reg = Engine::Params();
    int index = reg.Find(id);
    if (index < 0) {
        Console_Printf("err unknown parameter '%s'\n", id);
        return false;
    }
    float value;
    if (!ParseValue(reg.Desc(index), text, &value)) {
        Console_Printf("err bad value '%s'\n", text);
        return false;
    }
    reg.Set(index, value);
    PrintValue(index);
    return true;
}

bool IsNumber(const char *s)
{
    float unused;
    return ParseNumber(s, &unused);
}

}  // namespace

void Remote_PrintStatus()
{
    Remote_PrintTempo();
    ParamRegistry &reg = Engine::Params();
    for (size_t i = 0; i < reg.Count(); i++) {
        PrintValue((int) i);
    }
}

void Remote_HandleLine(const char *line)
{
    // Split into up to 3 words
    char buf[64];
    strncpy(buf, line, sizeof(buf) - 1);
    buf[sizeof(buf) - 1] = '\0';
    char *words[3] = {};
    int n = 0;
    for (char *w = strtok(buf, " \t"); w && n < 3; w = strtok(nullptr, " \t")) {
        words[n++] = w;
    }
    if (n == 0) return;

    const char *cmd = words[0];
    bool ok = true;
    if (strcasecmp(cmd, "list") == 0) {
        List();
    } else if (strcasecmp(cmd, "status") == 0) {
        Remote_PrintStatus();
    } else if (strcasecmp(cmd, "get") == 0 && n == 2) {
        int index = Engine::Params().Find(words[1]);
        if (index < 0) {
            Console_Printf("err unknown parameter '%s'\n", words[1]);
            ok = false;
        } else {
            PrintValue(index);
        }
    } else if (strcasecmp(cmd, "set") == 0 && n == 3) {
        ok = Set(words[1], words[2]);
    } else if (strcasecmp(cmd, "bpm") == 0 && n == 2 && IsNumber(words[1])) {
        float bpm;
        ParseNumber(words[1], &bpm);
        Engine::Tempo().SetBpm(bpm);
        Remote_PrintTempo();
    } else if (strcasecmp(cmd, "duty") == 0 && n == 2) {
        ok = Set("flinch.duty", words[1]);
    } else if (n == 1 && IsNumber(cmd)) {
        ok = Set("flinch.duty", cmd);
    } else if (strcasecmp(cmd, "help") == 0) {
        Console_Write("list | get <id> | set <id> <value> | bpm <value> | status | duty <n>\n");
    } else {
        Console_Printf("err unknown command '%s'. Try: help\n", line);
        ok = false;
    }
    if (ok) {
        Console_Write("ok\n");
    }
}
