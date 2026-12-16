#include "app/Commands.h"

#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <strings.h>

#include "app/Chain.h"
#include "app/Engine.h"
#include "lib/params/ParamText.h"

namespace {

CommandOutput output = nullptr;

void Print(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
void Print(const char *fmt, ...)
{
    if (!output) return;
    char buf[128];
    va_list args;
    va_start(args, fmt);
    vsnprintf(buf, sizeof(buf), fmt, args);
    va_end(args);
    output(buf);
}

bool Fail(const char *fmt, const char *arg)
{
    char msg[96];
    snprintf(msg, sizeof(msg), fmt, arg);
    Print("err %s\n", msg);
    return false;
}

void PrintValue(int index)
{
    ParamRegistry &reg = Engine::Params();
    char id[48], value[16];
    reg.FullId(index, id, sizeof(id));
    FormatValue(reg.Get(index), value, sizeof(value));
    const char *label = ParamLabel(reg.Desc(index), reg.Get(index));
    const char *unit = reg.Desc(index).unit;
    if (label) {
        Print("%s %s (%s)\n", id, value, label);
    } else if (unit[0]) {
        Print("%s %s %s\n", id, value, unit);
    } else {
        Print("%s %s\n", id, value);
    }
}

// A route's end as typed: in the parameter's units, or for a sweep's width 0..1 of the parameter's travel
float EndValue(const Route &r, float end)
{
    return r.part == RoutePart::Width ? end : ParamRegistry::FromPos(Engine::Params().Desc(r.dest), end);
}

bool ParseEnd(const ParamDesc &d, RoutePart part, const char *text, float *pos)
{
    float v;
    if (part == RoutePart::Width) {
        if (!ParseNumber(text, &v)) return false;
        *pos = v < 0.0f ? 0.0f : (v > 1.0f ? 1.0f : v);
        return true;
    }
    if (!ParseParamValue(d, text, &v)) return false;
    *pos = ParamRegistry::ToPos(d, v);
    return true;
}

void PrintRoute(size_t index)
{
    const Route &r = Engine::Matrix().GetRoute(index);
    char dest[56], amount[16];
    if (r.dest == kDestTempoTap) {
        strcpy(dest, "tempo.tap");
    } else {
        Engine::Params().FullId(r.dest, dest, 48);
        if (r.part != RoutePart::Value) {
            strcat(dest, ".");
            strcat(dest, ModMatrix::PartName(r.part));
        }
    }
    if (r.mode == RouteMode::Range) {
        // The ends in the parameter's own units, as typed: "route 3 lfoA lpf.freq range 300 3000"
        char lo[16], hi[16];
        FormatValue(EndValue(r, r.lo), lo, sizeof(lo));
        FormatValue(EndValue(r, r.hi), hi, sizeof(hi));
        Print("route %u %s %s range %s %s\n", (unsigned) index, ModMatrix::SourceName(r.src), dest, lo, hi);
        return;
    }
    if (r.dest >= 0 && r.mode != RouteMode::Offset && r.amount == 1.0f && (r.lo != 0.0f || r.hi != 1.0f)) {
        // A control between two values: "route 2 knob1 lpf.freq abs 300 3000"
        const ParamDesc &d = Engine::Params().Desc(r.dest);
        char lo[16], hi[16];
        FormatValue(ParamRegistry::FromPos(d, r.lo), lo, sizeof(lo));
        FormatValue(ParamRegistry::FromPos(d, r.hi), hi, sizeof(hi));
        Print("route %u %s %s %s %s %s\n", (unsigned) index, ModMatrix::SourceName(r.src), dest,
              ModMatrix::ModeName(r.mode), lo, hi);
        return;
    }
    FormatValue(r.amount, amount, sizeof(amount));
    Print("route %u %s %s %s %s\n", (unsigned) index, ModMatrix::SourceName(r.src), dest, amount,
          ModMatrix::ModeName(r.mode));
}

void List()
{
    ParamRegistry &reg = Engine::Params();
    Print("chain %s\n", kChainName);
    Print("envelope %s\n", kChainEnvelopeName);  // The envelope file the chain starts with
    Print("lfos %d\nenvelopes %d\n", Engine::LfoCount(), Engine::EnvelopeCount());
    if (kChainPitch[0]) Print("pitch %s\n", kChainPitch);  // The pitch settings the chain declares
    for (size_t i = 0; i < reg.Count(); i++) {
        const ParamDesc &d = reg.Desc((int) i);
        char id[48], mn[16], mx[16], df[16];
        reg.FullId((int) i, id, sizeof(id));
        FormatValue(d.min, mn, sizeof(mn));
        FormatValue(d.max, mx, sizeof(mx));
        FormatValue(d.def, df, sizeof(df));
        Print("param %s \"%s\" %s %s %s \"%s\" %s", id, d.name, mn, mx, df, d.unit, CurveName(d.curve));
        if (d.labels) {
            long n = lroundf(d.max - d.min);
            for (long l = 0; l <= n; l++) Print(" %s", d.labels[l]);
        }
        Print("\n");
    }
}

void Sources()
{
    ModMatrix &m = Engine::Matrix();
    for (int s = 0; s < (int) ModSource::Count; s++) {
        char v[16];
        FormatValue(m.SourceValue((ModSource) s), v, sizeof(v));
        const char *extra = (s == (int) ModSource::Fs1 || s == (int) ModSource::Fs2) ? (m.Latch((ModSource) s) ? " latch" : " momentary") : "";
        Print("source %s %s%s\n", ModMatrix::SourceName((ModSource) s), v, extra);
    }
    float heel, toe;
    m.ExpRange(&heel, &toe);
    char h[16], t[16];
    FormatValue(heel, h, sizeof(h));
    FormatValue(toe, t, sizeof(t));
    Print("exprange %s %s\n", h, t);
}

void PrintPressTimes()
{
    uint32_t longMs, doubleMs;
    Engine::Matrix().PressTimes(&longMs, &doubleMs);
    char a[16], b[16];
    FormatValue((float) longMs / 1000.0f, a, sizeof(a));
    FormatValue((float) doubleMs / 1000.0f, b, sizeof(b));
    Print("longpress %s\ndoubletap %s\n", a, b);
}

// The whole state as commands that recreate it: a preset. Values first, then the routes, so the routes'
// knobs wait for soft takeover instead of overwriting the values.
void Dump()
{
    ParamRegistry &reg = Engine::Params();
    ModMatrix &m = Engine::Matrix();
    char a[16], b[16];
    Print("chain %s\n", kChainName);
    FormatValue(Engine::Tempo().Bpm(), a, sizeof(a));
    Print("bpm %s\n", a);
    for (size_t i = 0; i < reg.Count(); i++) {
        char id[48];
        reg.FullId((int) i, id, sizeof(id));
        FormatValue(reg.Get((int) i), a, sizeof(a));
        Print("set %s %s\n", id, a);
    }
    Print("unroute all\n");
    for (size_t i = 0; i < m.RouteCount(); i++) {
        PrintRoute(i);  // "route <n> <src> ..." : the index is skipped when read back
    }
    // A latching switch only comes from an older preset's "mode fs1 latch": the routes' modes do that now
    if (m.Latch(ModSource::Fs1)) Print("mode fs1 latch\n");
    if (m.Latch(ModSource::Fs2)) Print("mode fs2 latch\n");
    PrintPressTimes();
    float heel, toe;
    m.ExpRange(&heel, &toe);
    FormatValue(heel, a, sizeof(a));
    FormatValue(toe, b, sizeof(b));
    Print("exprange %s %s\n", a, b);
}

bool Set(const char *id, const char *text)
{
    ParamRegistry &reg = Engine::Params();
    int index = reg.Find(id);
    if (index < 0) return Fail("unknown parameter '%s'", id);
    float value;
    if (!ParseParamValue(reg.Desc(index), text, &value)) return Fail("bad value '%s'", text);
    reg.Set(index, value);
    Engine::Matrix().OnParamSet(index);  // Knobs routed here wait until they pass the new value
    PrintValue(index);
    return true;
}

bool AlreadySwept(int dest, RoutePart part = RoutePart::Value)
{
    char id[48];
    Engine::Params().FullId(dest, id, sizeof(id));
    Print("err %s is already swept by route %d: one LFO/range per parameter\n", id, Engine::Matrix().SweepOf(dest, part));
    return false;
}

// "range <n> <lo> <hi>": new ends for route n (range, abs or trigger), in its parameter's units
bool SetRange(char **w)
{
    ModMatrix &m = Engine::Matrix();
    float index;
    if (!ParseNumber(w[1], &index) || index < 0 || (size_t) index >= m.RouteCount() ||
        m.GetRoute((size_t) index).mode == RouteMode::Offset || m.GetRoute((size_t) index).dest < 0) {
        return Fail("route %s has no ends", w[1]);
    }
    const Route &r = m.GetRoute((size_t) index);
    const ParamDesc &d = Engine::Params().Desc(r.dest);
    float lo, hi;
    if (!ParseEnd(d, r.part, w[2], &lo)) return Fail("bad value '%s'", w[2]);
    if (!ParseEnd(d, r.part, w[3], &hi)) return Fail("bad value '%s'", w[3]);
    m.SetRange((size_t) index, lo, hi);
    PrintRoute((size_t) index);
    return true;
}

// Modes a route can give two ends to: "route fs1 lpf.on trigger 0 1"
bool HasEnds(RouteMode m)
{
    return m == RouteMode::Abs || m == RouteMode::Trigger || m == RouteMode::Long || m == RouteMode::Double;
}

// Long presses and double taps need a footswitch
bool PressModeFits(ModSource src, RouteMode m)
{
    return (m != RouteMode::Long && m != RouteMode::Double) || src == ModSource::Fs1 || src == ModSource::Fs2;
}

bool AddRoute(char **w, int n)
{
    ModSource src;
    if (!ModMatrix::ParseSource(w[1], &src)) return Fail("unknown source '%s'", w[1]);
    if (!Engine::HasSource(src)) {
        char why[64];
        snprintf(why, sizeof(why), "this chain has %d LFOs and %d envelopes: no %s", Engine::LfoCount(), Engine::EnvelopeCount(), w[1]);
        return Fail("%s", why);
    }
    int dest;
    RoutePart part = RoutePart::Value;
    if (strcasecmp(w[2], "tempo.tap") == 0) {
        dest = kDestTempoTap;
    } else {
        dest = Engine::Params().Find(w[2]);
        char *dot = strrchr(w[2], '.');
        if (dest < 0 && dot && ModMatrix::ParsePart(dot + 1, &part)) {  // "lpf.freq.lo": an end of the range on lpf.freq
            *dot = '\0';
            dest = Engine::Params().Find(w[2]);
            if (dest < 0) *dot = '.';
        }
        if (dest < 0) return Fail("unknown destination '%s'", w[2]);
    }
    // "route <src> <dest> range <lo> <hi>": sweep between two values, in the parameter's units
    if (n >= 4 && strcasecmp(w[3], "range") == 0) {
        if (dest < 0) return Fail("%s can't take a range", w[2]);
        if (n != 6) return Fail("%s", "use: route <src> <dest> range <lo> <hi>");
        const ParamDesc &d = Engine::Params().Desc(dest);
        float lo, hi;
        if (!ParseEnd(d, part, w[4], &lo)) return Fail("bad value '%s'", w[4]);
        if (!ParseEnd(d, part, w[5], &hi)) return Fail("bad value '%s'", w[5]);
        int index = Engine::Matrix().AddRoute(src, dest, 1.0f, RouteMode::Range, lo, hi, part);
        if (index == -2) return AlreadySwept(dest, part);
        if (index < 0) return Fail("%s", "route table full");
        PrintRoute((size_t) index);
        return true;
    }

    if (part != RoutePart::Value) return Fail("%s: an end of a sweep takes: range <lo> <hi>", ModMatrix::PartName(part));

    // "route <src> <dest> abs|trigger <lo> <hi>": a control between two values, in the parameter's units
    RouteMode mode;
    if (n == 6 && dest >= 0 && ModMatrix::ParseMode(w[3], &mode) && HasEnds(mode)) {
        if (!PressModeFits(src, mode)) return Fail("%s is for footswitches", w[3]);
        const ParamDesc &d = Engine::Params().Desc(dest);
        float lo, hi;
        if (!ParseParamValue(d, w[4], &lo)) return Fail("bad value '%s'", w[4]);
        if (!ParseParamValue(d, w[5], &hi)) return Fail("bad value '%s'", w[5]);
        int index = Engine::Matrix().AddRoute(src, dest, 1.0f, mode, ParamRegistry::ToPos(d, lo), ParamRegistry::ToPos(d, hi));
        if (index < 0) return Fail("%s", "route table full");
        PrintRoute((size_t) index);
        return true;
    }

    // [amount] [mode], either one optional: "route fs1 clip.on trigger" works too
    float amount = 1.0f;
    mode = dest == kDestTempoTap ? RouteMode::Trigger
           : src >= ModSource::LfoA ? RouteMode::Offset
                                   : RouteMode::Abs;
    int next = 3;
    if (next < n && ParseNumber(w[next], &amount)) next++;
    if (next < n && !ModMatrix::ParseMode(w[next++], &mode)) return Fail("bad amount or mode '%s'", w[next - 1]);
    if (next < n) return Fail("unexpected '%s'", w[next]);
    if (dest == kDestTempoTap && mode != RouteMode::Trigger) return Fail("%s needs mode trigger", "tempo.tap");
    if (!PressModeFits(src, mode)) return Fail("%s is for footswitches", ModMatrix::ModeName(mode));

    int index = Engine::Matrix().AddRoute(src, dest, amount, mode);
    if (index == -2) return AlreadySwept(dest);
    if (index < 0) return Fail("%s", "route table full");
    PrintRoute((size_t) index);
    return true;
}

}  // namespace

void Commands_PrintTempo(CommandOutput out)
{
    if (!out) return;
    char bpm[16], line[32];
    FormatValue(Engine::Tempo().Bpm(), bpm, sizeof(bpm));
    snprintf(line, sizeof(line), "tempo %s BPM\n", bpm);
    out(line);
}

bool Commands_Run(const char *line, CommandOutput out)
{
    output = out;

    // Split into words
    char buf[96];
    strncpy(buf, line, sizeof(buf) - 1);
    buf[sizeof(buf) - 1] = '\0';
    char *w[8] = {};  // The longest: "route <n> <src> <dest> range <lo> <hi>", as dump prints it
    int n = 0;
    for (char *t = strtok(buf, " \t\r\n"); t && n < 8; t = strtok(nullptr, " \t\r\n")) {
        w[n++] = t;
    }
    if (n == 0) return true;

    const char *cmd = w[0];
    bool ok = true;
    ModMatrix &matrix = Engine::Matrix();

    if (strcasecmp(cmd, "list") == 0 && n == 1) {
        List();
    } else if (strcasecmp(cmd, "get") == 0 && n == 2) {
        int index = Engine::Params().Find(w[1]);
        if (index < 0) return Fail("unknown parameter '%s'", w[1]);
        PrintValue(index);
    } else if (strcasecmp(cmd, "set") == 0 && n == 3) {
        ok = Set(w[1], w[2]);
    } else if (n == 2 && strchr(cmd, '.')) {
        ok = Set(w[0], w[1]);  // "<id> <value>"
    } else if (strcasecmp(cmd, "bpm") == 0 && n == 2) {
        float bpm;
        if (!ParseNumber(w[1], &bpm)) return Fail("bad tempo '%s'", w[1]);
        Engine::Tempo().SetBpm(bpm);
        Commands_PrintTempo(output);
    } else if (strcasecmp(cmd, "duty") == 0 && n == 2) {
        ok = Set("flinch.duty", w[1]);  // Shortcut from the first Flinch firmware
    } else if (strcasecmp(cmd, "route") == 0 && n >= 3) {
        // "route <n> <src> ..." as printed by routes/dump: the index is ignored, routes are added in order
        if (n >= 4 && w[1][0] >= '0' && w[1][0] <= '9') {
            ok = AddRoute(w + 1, n - 1);
        } else {
            ok = AddRoute(w, n);
        }
    } else if (strcasecmp(cmd, "unroute") == 0 && n == 2) {
        if (strcasecmp(w[1], "all") == 0) {
            matrix.ClearRoutes();
        } else {
            float index;
            if (!ParseNumber(w[1], &index) || !matrix.RemoveRoute((size_t) index)) return Fail("no route '%s'", w[1]);
        }
    } else if (strcasecmp(cmd, "routes") == 0 && n == 1) {
        for (size_t i = 0; i < matrix.RouteCount(); i++) PrintRoute(i);
    } else if (strcasecmp(cmd, "mode") == 0 && n == 3) {
        ModSource s;
        if (!ModMatrix::ParseSource(w[1], &s) || (s != ModSource::Fs1 && s != ModSource::Fs2)) return Fail("not a footswitch: '%s'", w[1]);
        if (strcasecmp(w[2], "latch") == 0) {
            matrix.SetLatch(s, true);
        } else if (strcasecmp(w[2], "momentary") == 0) {
            matrix.SetLatch(s, false);
        } else {
            return Fail("unknown mode '%s' (momentary or latch)", w[2]);
        }
    } else if ((strcasecmp(cmd, "longpress") == 0 || strcasecmp(cmd, "doubletap") == 0) && n == 2) {
        float seconds;
        bool isLong = strcasecmp(cmd, "longpress") == 0;
        if (!ParseNumber(w[1], &seconds) || seconds < (isLong ? 0.3f : 0.1f) || seconds > (isLong ? 5.0f : 1.0f)) {
            return Fail("%s", isLong ? "longpress <seconds>, 0.3..5" : "doubletap <seconds>, 0.1..1");
        }
        uint32_t longMs, doubleMs;
        matrix.PressTimes(&longMs, &doubleMs);
        (isLong ? longMs : doubleMs) = (uint32_t) lroundf(seconds * 1000.0f);
        matrix.SetPressTimes(longMs, doubleMs);
    } else if (strcasecmp(cmd, "exprange") == 0 && n == 3) {
        float heel, toe;
        if (!ParseNumber(w[1], &heel) || !ParseNumber(w[2], &toe)) return Fail("%s", "exprange <heel> <toe>, 0..1");
        matrix.SetExpRange(heel, toe);
    } else if (strcasecmp(cmd, "source") == 0 && n == 3) {
        ModSource s;
        float v;
        if (!ModMatrix::ParseSource(w[1], &s)) return Fail("unknown source '%s'", w[1]);
        if (!ParseNumber(w[2], &v)) return Fail("bad value '%s'", w[2]);
        matrix.TurnSource(s, v);  // Like a hand on the control: knob routes still use soft takeover
    } else if (strcasecmp(cmd, "sources") == 0 && n == 1) {
        Sources();
    } else if (strcasecmp(cmd, "range") == 0 && n == 4) {
        ok = SetRange(w);
    } else if (strcasecmp(cmd, "dump") == 0 && n == 1) {
        Dump();
    } else if (strcasecmp(cmd, "chain") == 0 && n == 2) {
        // A preset's first line: only a check, as the chain is fixed at build time
        if (strcmp(w[1], kChainName) != 0) return Fail("this pedal runs chain '%s'", kChainName);
    } else if (strcasecmp(cmd, "startup") == 0 && n <= 2) {
        // Back to the power-up state: all, or only the triggers, or only the preset (Engine::Startup)
        Engine::StartupPart part = Engine::StartupPart::All;
        if (n == 2 && strcasecmp(w[1], "triggers") == 0) part = Engine::StartupPart::Triggers;
        else if (n == 2 && strcasecmp(w[1], "preset") == 0) part = Engine::StartupPart::Preset;
        else if (n == 2) return Fail("usage: startup [triggers|preset], not %s", w[1]);
        Engine::Startup(part);
    } else if (strcasecmp(cmd, "status") == 0 && n == 1) {
        Commands_PrintTempo(output);
        for (size_t i = 0; i < Engine::Params().Count(); i++) PrintValue((int) i);
        for (size_t i = 0; i < matrix.RouteCount(); i++) PrintRoute(i);
    } else if (strcasecmp(cmd, "help") == 0) {
        Print("list | get <id> | set <id> <value> | bpm <v> | route <src> <dest> [amount] [abs|offset|trigger]\n"
              "route <src> <dest> abs|trigger|long|double|range <lo> <hi> | range <n> <lo> <hi>\n"
              "route <src> <dest>.lo|.hi|.centre|.width range <lo> <hi>: drives the ends of dest's range\n"
              "unroute <n>|all | routes | longpress <s> | doubletap <s> | exprange <heel> <toe>\n"
              "source <src> <v> | sources | dump | status | cpu | watch on|off | startup [triggers|preset]\n");
    } else {
        return Fail("unknown command '%s'. Try: help", line);
    }

    if (ok) Print("ok\n");
    return ok;
}
