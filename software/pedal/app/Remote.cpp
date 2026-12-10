#include "app/Remote.h"

#include <cmath>
#include <cstring>
#include <strings.h>

#include "app/App.h"
#include "app/Chain.h"
#include "app/Engine.h"
#include "lib/params/ParamText.h"
#include "platform/Console.h"

namespace {

void PrintValue(int index)
{
    ParamRegistry &reg = Engine::Params();
    char id[32], value[16];
    reg.FullId(index, id, sizeof(id));
    FormatValue(reg.Get(index), value, sizeof(value));
    const char *label = ParamLabel(reg.Desc(index), reg.Get(index));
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

bool Set(const char *id, const char *text)
{
    ParamRegistry &reg = Engine::Params();
    int index = reg.Find(id);
    if (index < 0) {
        Console_Printf("err unknown parameter '%s'\n", id);
        return false;
    }
    float value;
    if (!ParseParamValue(reg.Desc(index), text, &value)) {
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
    } else if (strcasecmp(cmd, "cpu") == 0) {
        float average, peak;
        App_CpuLoad(&average, &peak);
        char a[16], p[16];
        FormatValue(average, a, sizeof(a));
        FormatValue(peak, p, sizeof(p));
        Console_Printf("cpu average %s%% peak %s%% (since the last 'cpu')\n", a, p);
    } else if (strcasecmp(cmd, "help") == 0) {
        Console_Write("list | get <id> | set <id> <value> | bpm <value> | status | cpu | duty <n>\n");
    } else {
        Console_Printf("err unknown command '%s'. Try: help\n", line);
        ok = false;
    }
    if (ok) {
        Console_Write("ok\n");
    }
}
