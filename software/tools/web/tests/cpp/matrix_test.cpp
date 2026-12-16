// The mod matrix on made-up controls (lib/mod/ModMatrix): one knob on several parameters, and routes that drive the
// ends of a sweep. Built and run by tests/test_serve.py. Prints a line per check, returns 1 if any failed
#include <cmath>
#include <cstdio>

#include "lib/mod/ModMatrix.h"

namespace {

int failures = 0;

void Near(float got, float want, const char *what)
{
    bool ok = fabsf(got - want) < 0.005f;
    printf("%s %s: %.4f (want %.4f)\n", ok ? "ok  " : "FAIL", what, (double) got, (double) want);
    if (!ok) failures++;
}

struct Knobs : Module {
    using Module::Module;
    const ParamDesc *Params(size_t &count) const override
    {
        static const ParamDesc kParams[] = {
            {"drive", "Drive", 0.0f, 1.0f, 0.5f, "", Curve::Linear},
            {"level", "Level", 0.0f, 1.0f, 0.5f, "", Curve::Linear},
            {"freq", "Freq", 20.0f, 20000.0f, 1000.0f, "Hz", Curve::Log},
        };
        count = 3;
        return kParams;
    }
    void Init(float) override {}
    void Update(const float *, const Context &) override {}
};
enum { kDrive, kLevel, kFreq };

struct Rig {
    Knobs         module{"fx"};
    ParamRegistry reg;
    ModMatrix     m;
    Rig()
    {
        reg.Add(module);
        m.Init(&reg);
    }
    void Turn(ModSource s, float from, float to)
    {
        for (int i = 0; i <= 50; i++) {
            m.SetSource(s, from + (to - from) * (float) i / 50.0f);
            m.ControlUpdate(0, nullptr);
        }
    }
    float Pos(int p)  // Where a sweep puts it
    {
        float off[3];
        m.ComputeOffsets(off, 3);
        return reg.BasePos(p) + off[p];
    }
};

void OneKnobTwoParams()
{
    Rig r;
    r.m.SetSource(ModSource::Knob4, 0.5f);
    r.reg.Set(kDrive, 0.5f);
    r.reg.Set(kLevel, 0.9f);  // Not where this knob would have it (0.5)
    r.m.AddRoute(ModSource::Knob4, kDrive, 1.0f, RouteMode::Abs, 0.0f, 1.0f);
    r.m.AddRoute(ModSource::Knob4, kLevel, 1.0f, RouteMode::Abs, 0.8f, 0.2f);
    r.Turn(ModSource::Knob4, 0.5f, 0.5f);
    Near(r.reg.Get(kLevel), 0.9f, "knob still: the other parameter stays as set");
    r.Turn(ModSource::Knob4, 0.5f, 0.75f);
    Near(r.reg.Get(kDrive), 0.75f, "knob up: drive up");
    Near(r.reg.Get(kLevel), 0.35f, "knob up: level down");
    r.reg.Set(kLevel, 0.6f);  // Set some other way: it waits until the knob turns
    r.m.OnParamSet(kLevel);
    r.Turn(ModSource::Knob4, 0.75f, 0.75f);
    Near(r.reg.Get(kLevel), 0.6f, "a level set by hand stays while the knob is still");
    r.Turn(ModSource::Knob4, 0.75f, 1.0f);
    Near(r.reg.Get(kLevel), 0.2f, "and follows once it turns");

    Rig s;  // One parameter alone keeps its soft takeover
    s.reg.Set(kDrive, 0.8f);
    s.m.AddRoute(ModSource::Knob4, kDrive, 1.0f, RouteMode::Abs);
    s.Turn(ModSource::Knob4, 0.1f, 0.5f);
    Near(s.reg.Get(kDrive), 0.8f, "soft takeover: not before the knob gets there");
}

void SweepEnds()
{
    Rig r;
    r.m.AddRoute(ModSource::Env1, kFreq, 1.0f, RouteMode::Range, 0.4f, 0.6f);
    r.m.AddRoute(ModSource::Knob5, kFreq, 1.0f, RouteMode::Range, 0.1f, 0.5f, RoutePart::Lo);
    r.m.SetSource(ModSource::Knob5, 0.5f);
    r.m.SetEnv(0, 0.0f);
    Near(r.Pos(kFreq), 0.3f, "lo from a knob: at rest");
    r.m.SetEnv(0, 1.0f);
    Near(r.Pos(kFreq), 0.6f, "lo from a knob: the peak stays");
    r.m.AddRoute(ModSource::LfoA, kFreq, 1.0f, RouteMode::Range, 0.6f, 1.0f, RoutePart::Hi);
    r.m.SetLfo(0, 0.0f);
    Near(r.Pos(kFreq), 0.8f, "hi from an LFO");
    if (r.m.AddRoute(ModSource::Knob6, kFreq, 1.0f, RouteMode::Range, 0.0f, 1.0f, RoutePart::Hi) != -2) {
        printf("FAIL one route per part\n");
        failures++;
    }

    Rig c;
    c.m.AddRoute(ModSource::Env1, kFreq, 1.0f, RouteMode::Range, 0.6f, 0.4f);  // Downwards
    c.m.AddRoute(ModSource::Knob5, kFreq, 1.0f, RouteMode::Range, 0.2f, 0.8f, RoutePart::Centre);
    c.m.SetSource(ModSource::Knob5, 0.0f);
    c.m.SetEnv(0, 0.0f);
    Near(c.Pos(kFreq), 0.3f, "centre: moves both ends, at rest");
    c.m.SetEnv(0, 1.0f);
    Near(c.Pos(kFreq), 0.1f, "centre: at the peak");
    c.m.AddRoute(ModSource::Knob6, kFreq, 1.0f, RouteMode::Range, 0.0f, 0.4f, RoutePart::Width);
    c.m.SetSource(ModSource::Knob5, 0.5f);
    c.m.SetSource(ModSource::Knob6, 1.0f);
    Near(c.Pos(kFreq), 0.3f, "width: still downwards");
    c.m.SetSource(ModSource::Knob5, 0.0f);
    c.m.SetEnv(0, 0.0f);
    Near(c.Pos(kFreq), 0.4f, "centre and width together");
    c.m.SetEnv(0, 1.0f);
    Near(c.Pos(kFreq), 0.0f, "and stops at the parameter's own end");

    Rig n;  // No sweep to drive
    n.m.AddRoute(ModSource::Knob5, kFreq, 1.0f, RouteMode::Range, 0.1f, 0.5f, RoutePart::Lo);
    Near(n.Pos(kFreq), n.reg.BasePos(kFreq), "an end without a sweep does nothing");
}

void TurnedInThePage()
{
    Rig r;
    r.m.AddRoute(ModSource::Env1, kFreq, 1.0f, RouteMode::Range, 0.4f, 0.6f);
    r.m.AddRoute(ModSource::Knob5, kFreq, 1.0f, RouteMode::Range, 0.1f, 0.5f, RoutePart::Lo);
    r.m.SetEnv(0, 0.0f);
    r.m.SetSource(ModSource::Knob5, 1.0f);
    r.m.TurnSource(ModSource::Knob5, 0.25f);
    for (int i = 0; i < 1000; i++) r.m.SetSource(ModSource::Knob5, i % 2 ? 1.0f : 0.996f);  // The real one, still
    Near(r.Pos(kFreq), 0.2f, "turned in the page: stays, though the real knob is elsewhere");
    r.m.TurnSource(ModSource::Knob5, 0.0f);
    r.m.SetSource(ModSource::Knob5, 1.0f);
    Near(r.Pos(kFreq), 0.1f, "turned again");
    r.m.SetSource(ModSource::Knob5, 0.9f);
    Near(r.Pos(kFreq), 0.46f, "until the real knob moves");
    r.m.SetSource(ModSource::Knob5, 0.5f);
    Near(r.Pos(kFreq), 0.3f, "which then has it");
}

}  // namespace

int main()
{
    TurnedInThePage();
    OneKnobTwoParams();
    SweepEnds();
    return failures ? 1 : 0;
}
