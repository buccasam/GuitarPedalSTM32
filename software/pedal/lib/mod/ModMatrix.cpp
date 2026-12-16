#include "lib/mod/ModMatrix.h"

#include <cmath>
#include <cstring>
#include <strings.h>

namespace {

const char *const kSourceNames[] = {
    "knob1", "knob2", "knob3", "knob4", "knob5", "knob6", "exp", "fs1", "fs2", "tog1", "tog2",
    "lfoA", "lfoB", "lfoC", "lfoD", "lfoE", "lfoF", "lfoG", "lfoH", "env1", "env2", "env3", "env4",
    "beat", "engaged",
};
static_assert(sizeof(kSourceNames) / sizeof(kSourceNames[0]) == (size_t) ModSource::Count, "a name per source");
const char *const kModeNames[] = {"abs", "offset", "trigger", "range", "long", "double"};

constexpr float kTakeoverWindow = 0.02f;  // A knob within 2% of the value takes over
constexpr float kHysteresis = 0.005f;  // Ignore knob changes smaller than this (ADC noise is about +-0.004 after smoothing)

}  // namespace

void ModMatrix::Init(ParamRegistry *registry)
{
    registry_ = registry;
}

// ---- Sources ----

void ModMatrix::SetSource(ModSource s, float value)
{
    int i = (int) s;
    if (s == ModSource::Exp) {
        float range = expToe_ - expHeel_;
        value = range != 0.0f ? (value - expHeel_) / range : 0.0f;
        value = value < 0.0f ? 0.0f : (value > 1.0f ? 1.0f : value);
    }
    bool pressed = value >= 0.5f && raw_[i] < 0.5f;
    raw_[i] = value;
    if (s == ModSource::Fs1 || s == ModSource::Fs2) {
        if (pressed) rising_[i] = true;
        if (latch_[i]) {
            if (pressed) out_[i] = out_[i] >= 0.5f ? 0.0f : 1.0f;
            return;
        }
    }
    out_[i] = value;
}

void ModMatrix::SetLatch(ModSource fs, bool latch)
{
    int i = (int) fs;
    latch_[i] = latch;
    out_[i] = latch ? 0.0f : raw_[i];
}

void ModMatrix::SetExpRange(float heel, float toe)
{
    expHeel_ = heel;
    expToe_ = toe;
}

// ---- Routes ----

Route *ModMatrix::BeginEdit()
{
    int next = 1 - active_;
    memcpy(tables_[next], tables_[active_], sizeof(tables_[0]));
    counts_[next] = counts_[active_];
    return tables_[next];
}

void ModMatrix::EndEdit()
{
    active_ = (uint8_t) (1 - active_);
}

int ModMatrix::AddRoute(ModSource src, int dest, float amount, RouteMode mode, float lo, float hi)
{
    if (RouteCount() >= kMaxRoutes) return -1;
    bool sweep = mode == RouteMode::Offset || mode == RouteMode::Range;
    if (sweep && dest >= 0 && SweepOf(dest) >= 0) return -2;
    Route *t = BeginEdit();
    int next = 1 - active_;
    size_t index = counts_[next]++;
    t[index] = {src, (int16_t) dest, amount, mode, lo, hi, false, -1.0f};
    // Switches act when they next move (or on PickAll/PickSource); knobs wait for takeover
    if (!IsContinuous(src)) t[index].lastPos = AbsPos(t[index]);
    EndEdit();
    return (int) index;
}

int ModMatrix::SweepOf(int dest) const
{
    for (size_t i = 0; i < RouteCount(); i++) {
        const Route &r = GetRoute(i);
        if (r.dest == dest && (r.mode == RouteMode::Offset || r.mode == RouteMode::Range)) return (int) i;
    }
    return -1;
}

bool ModMatrix::SetRange(size_t index, float lo, float hi)
{
    if (index >= RouteCount() || GetRoute(index).mode == RouteMode::Offset || GetRoute(index).dest < 0) return false;
    Route *t = BeginEdit();
    t[index].lo = lo;
    t[index].hi = hi;
    if (t[index].mode == RouteMode::Abs && t[index].picked) t[index].lastPos = -1.0f;  // Apply the new ends now
    EndEdit();
    return true;
}

bool ModMatrix::RemoveRoute(size_t index)
{
    if (index >= RouteCount()) return false;
    Route *t = BeginEdit();
    int next = 1 - active_;
    for (size_t i = index; i + 1 < counts_[next]; i++) t[i] = t[i + 1];
    counts_[next]--;
    EndEdit();
    return true;
}

void ModMatrix::ClearRoutes()
{
    BeginEdit();
    counts_[1 - active_] = 0;
    EndEdit();
}

// Picking only changes main-loop state, which the audio side never reads, so it edits the live table
void ModMatrix::Pick(Route &r)
{
    r.picked = true;
    if (!IsContinuous(r.src)) r.lastPos = -1.0f;  // Switches: apply their position on the next update
}

void ModMatrix::PickAll()
{
    for (size_t i = 0; i < RouteCount(); i++) Pick(tables_[active_][i]);
}

void ModMatrix::PickSource(ModSource s)
{
    for (size_t i = 0; i < RouteCount(); i++) {
        if (tables_[active_][i].src == s) Pick(tables_[active_][i]);
    }
}

void ModMatrix::OnParamSet(int dest)
{
    for (size_t i = 0; i < RouteCount(); i++) {
        Route &r = tables_[active_][i];
        if (r.dest == dest && r.mode == RouteMode::Abs && IsContinuous(r.src)) r.picked = false;
    }
}

void ModMatrix::Flip(const Route &r)
{
    if (r.dest < 0) return;
    // To whichever end it's further from
    float pos = registry_->BasePos(r.dest);
    registry_->SetPos(r.dest, fabsf(pos - r.hi) <= fabsf(pos - r.lo) ? r.lo : r.hi);
}

void ModMatrix::ControlUpdate(uint32_t nowMs, TriggerHandler onTapTempo)
{
    Route *t = tables_[active_];
    size_t n = RouteCount();

    // The footswitches' long presses and double taps since the last update
    bool longPress[kSources] = {}, doubleTap[kSources] = {};
    for (int s = (int) ModSource::Fs1; s <= (int) ModSource::Fs2; s++) {
        if (rising_[s]) {
            downAt_[s] = nowMs;
            longDone_[s] = false;
            if (tapArmed_[s] && nowMs - tapAt_[s] <= doubleMs_) {
                doubleTap[s] = true;
                tapArmed_[s] = false;
            } else {
                tapArmed_[s] = true;
                tapAt_[s] = nowMs;
            }
        }
        if (raw_[s] >= 0.5f && !longDone_[s] && nowMs - downAt_[s] >= longMs_) {
            longPress[s] = true;
            longDone_[s] = true;
        }
    }

    for (size_t i = 0; i < n; i++) {
        Route &r = t[i];
        int s = (int) r.src;
        if (r.mode == RouteMode::Trigger) {
            if (!rising_[s]) continue;
            if (r.dest == kDestTempoTap) {
                if (onTapTempo) onTapTempo(r.src, r.dest);
            } else {
                Flip(r);
            }
            continue;
        }
        if (r.mode == RouteMode::Long) {
            if (longPress[s]) Flip(r);
            continue;
        }
        if (r.mode == RouteMode::Double) {
            if (doubleTap[s]) Flip(r);
            continue;
        }
        if (r.mode != RouteMode::Abs || r.dest < 0) continue;

        float pos = AbsPos(r);

        if (!IsContinuous(r.src)) {
            // Switches: apply on change
            if (pos != r.lastPos) {
                registry_->SetPos(r.dest, pos);
                r.lastPos = pos;
            }
            continue;
        }

        if (!r.picked) {
            // Soft takeover: wait until the knob is close to the value, or has passed through it. A value
            // outside the route's ends can't be reached: the knob takes over at the nearer end.
            float base = registry_->BasePos(r.dest);
            float lo = fminf(r.lo, r.hi), hi = fmaxf(r.lo, r.hi);
            base = base < lo ? lo : (base > hi ? hi : base);
            bool crossed = r.lastPos >= 0.0f && (r.lastPos - base) * (pos - base) <= 0.0f;
            bool close = fabsf(pos - base) < kTakeoverWindow;
            r.lastPos = pos;
            if (!crossed && !close) continue;
            r.picked = true;
            registry_->SetPos(r.dest, pos);
            continue;
        }
        if (r.lastPos < 0.0f || fabsf(pos - r.lastPos) > kHysteresis) {
            registry_->SetPos(r.dest, pos);
            r.lastPos = pos;
        }
    }

    for (int s = 0; s < kSources; s++) rising_[s] = false;
}

void ModMatrix::ComputeOffsets(float *offsets, size_t count)
{
    for (size_t i = 0; i < count; i++) offsets[i] = 0.0f;

    int table = active_;
    const Route *t = tables_[table];
    size_t n = counts_[table];
    for (size_t i = 0; i < n; i++) {
        const Route &r = t[i];
        if (r.dest < 0 || (size_t) r.dest >= count) continue;
        float v = out_[(int) r.src];
        if (r.mode == RouteMode::Offset) {
            offsets[r.dest] += r.amount * v;
        } else if (r.mode == RouteMode::Range) {
            // LFOs swing -1..1, other sources 0..1: either way, the ends land on lo and hi
            bool lfo = r.src >= ModSource::LfoA && r.src <= ModSource::LfoH;
            float u = lfo ? 0.5f * (v + 1.0f) : v;
            offsets[r.dest] += r.lo + (r.hi - r.lo) * u - registry_->BasePos(r.dest);
        }
    }
}

// ---- Names ----

const char *ModMatrix::SourceName(ModSource s)
{
    return (int) s < kSources ? kSourceNames[(int) s] : "?";
}

bool ModMatrix::ParseSource(const char *name, ModSource *s)
{
    for (int i = 0; i < kSources; i++) {
        if (strcasecmp(name, kSourceNames[i]) == 0) {
            *s = (ModSource) i;
            return true;
        }
    }
    return false;
}

const char *ModMatrix::ModeName(RouteMode m)
{
    return kModeNames[(int) m];
}

bool ModMatrix::ParseMode(const char *name, RouteMode *m)
{
    for (int i = 0; i < (int) (sizeof(kModeNames) / sizeof(kModeNames[0])); i++) {
        if (strcasecmp(name, kModeNames[i]) == 0) {
            *m = (RouteMode) i;
            return true;
        }
    }
    return false;
}
