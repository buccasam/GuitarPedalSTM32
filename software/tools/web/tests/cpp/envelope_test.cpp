// The envelopes' triggers (lib/mod/Envelope), on made-up input: built and run by tests/test_serve.py (Firmware,
// with PEDAL_TEST_BUILD=1). Prints "ok <name>" or "FAIL <name>: why" per check; exits 1 if any failed.
#include <cmath>
#include <cstdio>
#include <cstring>
#include <vector>

#include "lib/mod/Detector.h"
#include "lib/mod/Envelope.h"

namespace {

constexpr float  kRate = 48000.0f;
constexpr size_t kBlock = 12;
int failures = 0;

void Check(bool ok, const char *name, const char *why)
{
    if (ok) printf("ok %s\n", name);
    else { printf("FAIL %s: %s\n", name, why); failures++; }
}

struct Rig {
    Detector det;
    Envelope env{"env1"};
    std::vector<float> params;
    std::vector<const ParamDesc *> descs;
    int fires = 0;

    Rig()
    {
        size_t n;
        const ParamDesc *d = env.Params(n);
        for (size_t i = 0; i < n; i++) { params.push_back(d[i].def); descs.push_back(&d[i]); }
        det.Init();
        env.Init(kRate);
        Apply();
    }
    void Set(const char *id, float v)
    {
        for (size_t i = 0; i < descs.size(); i++) if (!strcmp(descs[i]->id, id)) params[i] = v;
        Apply();
    }
    void Apply() { env.Update(params.data(), Context{kRate, 120.0f, 0.0f, kBlock}); }
    // ms of a sine at `db` dBFS RMS (-120: silence); exp: the pedal. Returns the stage at the end.
    int Play(float ms, float db, float exp = 0.0f)
    {
        static float phase = 0.0f;
        float amp = db <= -119.0f ? 0.0f : sqrtf(2.0f) * powf(10.0f, db / 20.0f);
        size_t frames = (size_t) (ms * kRate / 1000.0f);
        float buf[kBlock];
        for (size_t at = 0; at < frames; at += kBlock) {
            for (size_t i = 0; i < kBlock; i++) {
                buf[i] = amp * sinf(phase);
                phase += 2.0f * 3.14159265f * 220.0f / kRate;
            }
            det.Process(buf, kBlock);
            env.Process(det, exp, kBlock);
            if (env.Fired()) fires++;
        }
        return env.Stage();
    }
};

void LevelSource()
{
    Rig r;  // level -40, rearm 6, window 5 ms, reset on
    r.Play(50, -120);
    Check(r.fires == 0, "level: silence doesn't fire", "fired");
    r.Play(50, -50);
    Check(r.fires == 0, "level: under the level doesn't fire", "fired");
    r.Play(100, -20);
    Check(r.fires == 1, "level: fires once rising through it", "not once");
    Check(fabsf(r.env.LevelDb() - -20.0f) < 0.5f, "level: reads the sine's RMS", "off");
    r.Play(100, -43);  // Below the level, above the re-arm line
    r.Play(100, -20);
    Check(r.fires == 1, "level: doesn't re-arm above the re-arm line", "fired again");
    r.Play(100, -60);
    Check(!r.env.TriggerOn(), "level: the trigger is off below the re-arm line", "on");
    r.Play(100, -20);
    Check(r.fires == 2, "level: re-arms below the re-arm line", "didn't fire again");
    Check(r.env.TriggerOn(), "level: the trigger is on while the note sounds", "off");
    r.Play(100, -43);
    Check(r.env.TriggerOn(), "level: ... and stays on above the re-arm line", "off");
    Rig q;
    q.Play(100, -43);  // Between the re-arm line and the level, never through it
    Check(!q.env.TriggerOn(), "level: under the level the trigger never turns on", "on");
}

void Delta()
{
    Rig r;
    r.Set("measure", 1);  // delta: up 6 dB within the 5 ms window; re-arms down 1 dB within one
    r.Set("reset", 0);
    r.Play(100, -20);
    Check(r.fires == 1, "delta: a note from silence fires", "didn't");
    r.Play(200, -20);
    r.Play(200, -14);  // +6 dB, but it hasn't gone down since: not re-armed
    Check(r.fires == 1, "delta: a steady note doesn't re-arm", "did");
    r.Play(200, -18);  // Down 4 dB: re-armed
    Check(!r.env.TriggerOn(), "delta: the trigger is off once the level goes down", "on");
    r.Play(200, -8);   // A new, louder note over the one still ringing: +10 dB
    Check(r.fires == 2, "delta: a louder note over a ringing one fires", "didn't");
    r.Play(200, -9);
    r.Play(200, -7);   // +2 dB: not enough
    Check(r.fires == 2, "delta: a small swell doesn't fire", "did");
    r.Play(200, -60);
    r.Play(200, -50);  // +10 dB, quiet: the level doesn't count
    Check(r.fires == 3, "delta: fires whatever the level", "didn't");

    Rig a;  // level-and-delta: a new note, only a loud enough one
    a.Set("measure", 3);
    a.Set("level", -30);
    a.Set("reset", 0);
    a.Play(100, -35);
    Check(a.fires == 0, "and: a rise under the level doesn't fire", "did");
    a.Play(100, -60);
    a.Play(100, -20);
    Check(a.fires == 1, "and: a rise through the level fires", "didn't");
    a.Play(100, -23);
    a.Play(100, -12);
    Check(a.fires == 2, "and: a new note over a ringing one fires", "didn't");

    Rig o;  // level-or-delta: on while either is
    o.Set("measure", 2);
    o.Set("reset", 0);
    o.Play(100, -20);
    Check(o.fires == 1, "or: a note fires", "didn't");
    o.Play(100, -23);  // The delta goes off, the level is still on
    o.Play(100, -10);
    Check(o.fires == 1, "or: on while the level is", "fired again");
    o.Play(100, -60);
    o.Play(100, -20);
    Check(o.fires == 2, "or: re-arms once both are off", "didn't");
}

void ExpSource()
{
    Rig r;
    r.Set("source", 2);  // exp: explevel 0.5
    r.Play(50, -10, 0.3f);
    Check(r.fires == 0, "exp: the instrument's level isn't read", "fired");
    r.Play(50, -120, 0.6f);
    Check(r.fires == 1, "exp: fires above its level", "didn't");
    r.Play(50, -120, 0.47f);
    r.Play(50, -120, 0.6f);
    Check(r.fires == 1, "exp: doesn't re-arm within 0.05", "did");
    r.Play(50, -120, 0.4f);
    Check(!r.env.TriggerOn(), "exp: the trigger is off below it", "on");
    r.Play(50, -120, 0.6f);
    Check(r.fires == 2, "exp: re-arms below it", "didn't");
    Check(r.env.TriggerOn(), "exp: the trigger is on above it", "off");
}

void HoldBy()
{
    Rig t;  // holdby time: attack 5, hold 30, release 300
    t.Play(50, -120);
    t.Play(100, -20);
    Check(t.env.Stage() == 3, "holdby time: in release while the note sounds", "not releasing");
    Rig g;
    g.Set("holdby", 1);
    g.Play(50, -120);
    g.Play(500, -20);
    Check(g.env.Stage() == 2 && g.env.Value() > 0.99f, "holdby trigger: holds while the note sounds", "not holding");
    g.Play(50, -60);
    Check(g.env.Stage() == 3, "holdby trigger: releases once the note stops", "not releasing");
    Rig e;
    e.Set("source", 2);
    e.Set("holdby", 1);
    e.Play(500, -120, 0.9f);
    Check(e.env.Stage() == 2, "holdby trigger: holds while the pedal is down", "not holding");
    e.Play(50, -120, 0.1f);  // Longer than the 30 ms hold
    Check(e.env.Stage() == 3, "holdby trigger: releases when the pedal comes up", "not releasing");
}

void FollowTrigger()
{
    Rig r;  // attack 5, release 300; the settings it ignores set to get in the way
    r.Set("hcurve", 4);
    r.Set("peak", 0.5f);
    r.Set("holdend", 0.2f);
    r.Set("hold", 500);
    r.Play(50, -120);
    r.Play(2000, -20);
    Check(r.env.Stage() == 2 && r.env.Value() == 1.0f, "follow-trigger: 1 while the note sounds", "not at 1");
    r.Play(50, -60);
    Check(r.env.Stage() == 3 && r.env.Value() < 1.0f, "follow-trigger: releases once the note stops", "not releasing");
    r.Play(400, -120);
    Check(r.env.Stage() == 0 && r.env.Value() == 0.0f, "follow-trigger: ends at 0", "not idle");

    Rig e;
    e.Set("hcurve", 4);
    e.Set("source", 2);
    e.Set("hold", 0);
    e.Play(300, -120, 0.9f);
    Check(e.env.Stage() == 2 && e.env.Value() == 1.0f, "follow-trigger: 1 while the pedal is down", "not at 1");
    e.Play(2, -120, 0.1f);
    Check(e.env.Stage() == 3, "follow-trigger: releases at once when the pedal comes up", "not releasing");

    Rig h;  // The same hold without the curve: no hold time of its own, still held by the trigger
    h.Set("holdby", 1);
    h.Set("hold", 0);
    h.Set("holdend", 0.2f);
    h.Play(50, -120);
    h.Play(300, -20);
    Check(h.env.Stage() == 2 && h.env.Value() == 1.0f, "holdby trigger with hold 0: holds at the peak", "not holding");
}

void WindowAndFloor()
{
    Rig r;
    r.Play(100, -30);
    r.Set("window", 40);  // Recomputed over the history it has
    r.Play(1, -30);
    Check(fabsf(r.env.LevelDb() - -30.0f) < 0.5f, "window: a new length keeps the level", "jumped");
    r.Set("floor", -25);
    r.Play(1, -30);
    Check(r.env.LevelDb() < -100.0f, "floor: under it counts as silence", "still there");
    r.Set("floor", -120);
    r.Play(50, -30);
    Check(fabsf(r.env.LevelDb() - -30.0f) < 0.5f, "floor: off again", "not back");
}

void PerEnvelope()
{
    // Two envelopes over one detector, with their own windows: each reads the level its own way
    Detector det;
    det.Init();
    Envelope a("env1"), b("env2");
    size_t n;
    const ParamDesc *d = a.Params(n);
    std::vector<float> pa, pb;
    for (size_t i = 0; i < n; i++) { pa.push_back(d[i].def); pb.push_back(d[i].def); }
    for (size_t i = 0; i < n; i++) if (!strcmp(d[i].id, "window")) pb[i] = 50;
    a.Init(kRate);
    b.Init(kRate);
    a.Update(pa.data(), Context{kRate, 120.0f, 0.0f, kBlock});
    b.Update(pb.data(), Context{kRate, 120.0f, 0.0f, kBlock});
    float buf[kBlock];
    float phase = 0.0f;
    int fa = -1, fb = -1;
    for (int blk = 0; blk < 400; blk++) {
        for (float &x : buf) { x = 0.1f * sinf(phase); phase += 2.0f * 3.14159265f * 220.0f / kRate; }
        det.Process(buf, kBlock);
        a.Process(det, 0.0f, kBlock);
        b.Process(det, 0.0f, kBlock);
        if (a.Fired() && fa < 0) fa = blk;
        if (b.Fired() && fb < 0) fb = blk;
    }
    Check(fa >= 0 && fb > fa, "windows: the shorter one fires first", "didn't");
}

}  // namespace

int main()
{
    LevelSource();
    Delta();
    ExpSource();
    HoldBy();
    FollowTrigger();
    WindowAndFloor();
    PerEnvelope();
    return failures ? 1 : 0;
}
