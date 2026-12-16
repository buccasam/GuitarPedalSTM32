#include "app/Remote.h"

#include <cstdio>
#include <strings.h>

#include "app/App.h"
#include "app/Bench.h"
#include "app/Commands.h"
#include "app/Engine.h"
#include "lib/params/ParamText.h"
#include "platform/Console.h"

namespace {

constexpr uint32_t kWatchMs = 50;

bool     watching = false;
uint32_t lastWatch = 0;
float    sent[ParamRegistry::kMaxParams];  // Values last sent as "@set"

void Fmt(float v, char *buf) { FormatValue(v, buf, 16); }

void StartWatch()
{
    ParamRegistry &reg = Engine::Params();
    for (size_t i = 0; i < reg.Count(); i++) sent[i] = reg.Get((int) i);
    watching = true;
}

void SendWatch()
{
    ModMatrix &m = Engine::Matrix();
    ParamRegistry &reg = Engine::Params();
    char line[320], v[16];
    size_t len = (size_t) snprintf(line, sizeof(line), "@src");
    for (int s = 0; s < (int) ModSource::Count; s++) {
        Fmt(m.SourceValue((ModSource) s), v);
        len += (size_t) snprintf(line + len, sizeof(line) - len, " %s", v);
    }
    // The input: the loudest RMS since the last line (so short picks aren't missed), then each envelope's output
    // and stage, plus 4 while its trigger is on
    if (Engine::EnvelopeCount()) {
        char env[96], e[16];
        Fmt(Engine::LevelDb(), e);
        size_t elen = (size_t) snprintf(env, sizeof(env), "@env %s", e);
        for (int i = 0; i < Engine::EnvelopeCount(); i++) {
            Fmt(Engine::EnvValue(i), e);
            elen += (size_t) snprintf(env + elen, sizeof(env) - elen, " %s %d", e,
                                      Engine::EnvStage(i) + (Engine::EnvTriggerOn(i) ? 4 : 0));
        }
        Console_Printf("%s\n", env);
    }
    Console_Write(line);  // Longer than Console_Printf takes
    Console_Printf("\n@led %d %d\n", reg.Effective(reg.Find("led.1")) > 0.5f ? 1 : 0,
                   reg.Effective(reg.Find("led.2")) > 0.5f ? 1 : 0);
    // Parameters an LFO or a range sweeps: where they are now
    bool shown[ParamRegistry::kMaxParams] = {};
    for (size_t r = 0; r < m.RouteCount(); r++) {
        const Route &route = m.GetRoute(r);
        if (route.dest < 0 || route.part != RoutePart::Value || shown[route.dest]) continue;
        if (route.mode != RouteMode::Offset && route.mode != RouteMode::Range) continue;
        shown[route.dest] = true;
        char id[48];
        reg.FullId(route.dest, id, sizeof(id));
        Fmt(reg.Effective(route.dest), v);
        Console_Printf("@eff %s %s\n", id, v);
    }
    for (size_t i = 0; i < reg.Count(); i++) {
        float value = reg.Get((int) i);
        if (value == sent[i]) continue;
        sent[i] = value;
        char id[48];
        reg.FullId((int) i, id, sizeof(id));
        Fmt(value, v);
        Console_Printf("@set %s %s\n", id, v);
    }
}

}  // namespace

void Remote_Poll(uint32_t nowMs)
{
    if (watching && nowMs - lastWatch >= kWatchMs) {
        lastWatch = nowMs;
        SendWatch();
    }
}

void Remote_PrintStatus()
{
    Commands_Run("status", Console_Write);
}

void Remote_HandleLine(const char *line)
{
    while (*line == ' ') line++;
    if (strncasecmp(line, "cpu", 3) == 0 && (line[3] == '\0' || line[3] == ' ')) {
        float average, peak;
        App_CpuLoad(&average, &peak);
        char a[16], p[16];
        FormatValue(average, a, sizeof(a));
        FormatValue(peak, p, sizeof(p));
        Console_Printf("cpu average %s%% peak %s%% (since the last 'cpu')\nok\n", a, p);
        return;
    }
    if (strcasecmp(line, "watch on") == 0 || strcasecmp(line, "watch off") == 0) {
        if (line[7] == 'n' || line[7] == 'N') {
            StartWatch();
        } else {
            watching = false;
        }
        Console_Write("ok\n");
        return;
    }
    if (Bench_Command(line)) return;  // bench fx (bench pitch with make BENCH=1)
    Commands_Run(line, Console_Write);
}
