// vpedal: the virtual pedal. The pedal's own firmware app (app/App.cpp, Remote, Engine, a chain, its
// envelope file) built for the PC, with a sound card for the codec and the web app for the knobs and switches.
// Plug the guitar into the audio interface and play it as if through the pedal.
//
//   vpedal.sh <chain> [options]
//
// Options:
//   --list-devices        print the sound cards ("in <n> <name>", "out <n> <name>"; * marks the default), exit
//   --in <n>, --out <n>   capture and playback device (default: the system's)
//   --channel <n>         input channel the guitar is on, from 1 (default 1)
//   --period <frames>     device buffer size to ask for (default 64): smaller is less latency, more risk of clicks
//   --shared              Windows: WASAPI shared mode, so other programs can still use the card. The default is
//                         exclusive mode (~8 ms round trip on a Focusrite instead of ~60 ms), falling back to
//                         shared when the card is busy
//   --gain <dB>           input gain before the pedal (default 0): the interface's level isn't the pedal's
//   --volume <0..2>       output volume (default 1)
//
// stdin and stdout are the pedal's UART console: the same commands and replies, "watch on" and its '@' lines.
// On top of that, lines from the web app move the hardware, with no reply:
//   hw knob1..knob6 <0..1>, hw exp <0..1>     a knob or the expression pedal
//   hw fs1|fs2 <1|0>                          a footswitch pressed / released
//   hw tog1|tog2 <0|1|2>                      a toggle left / middle / right
//   hw gain <dB>, hw volume <0..2>            input gain, output volume (PC only)
//   hw bypass <1|0>                           hear the input instead (before/after; PC only)
// "quit" or the end of stdin stops it.
//
// At start-up each knob and toggle is put where its route's parameter already is, so nothing jumps when the
// pedal's App picks the controls up (on the board, the physical knobs are the truth instead).
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <thread>

#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#include <windows.h>
#endif

#include "Audio.h"
#include "Hardware.h"
#include "app/App.h"
#include "app/Engine.h"

namespace {

void Usage()
{
    fprintf(stderr, "usage: vpedal.sh <chain> [--list-devices] [--in <n>] [--out <n>] [--channel <n>] [--period <frames>]\n"
                    "                         [--shared] [--gain <dB>] [--volume <0..2>]\n");
}

// Where a control must be for its abs route to give the parameter its current value: 0..1
float ControlFor(ModSource src, bool *found)
{
    ModMatrix &m = Engine::Matrix();
    ParamRegistry &reg = Engine::Params();
    for (size_t r = 0; r < m.RouteCount(); r++) {
        const Route &route = m.GetRoute(r);
        if (route.src != src || route.mode != RouteMode::Abs || route.dest < 0 || route.amount == 0.0f) continue;
        float pos = reg.BasePos(route.dest);
        float at = route.amount > 0 ? pos / route.amount : (pos - 1.0f) / route.amount;
        *found = true;
        return std::fmin(1.0f, std::fmax(0.0f, at));
    }
    *found = false;
    return 0.0f;
}

void PlaceControls()
{
    bool found;
    for (int i = 0; i < 7; i++) {
        float v = ControlFor(i < 6 ? (ModSource) i : ModSource::Exp, &found);
        hw.controls[i] = found ? v : 0.0f;
    }
    for (int i = 0; i < 2; i++) {
        float v = ControlFor(i == 0 ? ModSource::Tog1 : ModSource::Tog2, &found);
        hw.toggle[i] = found ? (int) lroundf(v * 2.0f) : 1;
    }
    for (int i = 0; i < 2; i++) hw.footswitch[i] = false;
}

}  // namespace

int main(int argc, char **argv)
{
    AudioOptions audio;
    bool list = false;
    float gainDb = 0.0f, volume = 1.0f;
    for (int i = 1; i < argc; i++) {
        std::string a = argv[i];
        auto next = [&]() -> const char * {
            if (i + 1 >= argc) {
                Usage();
                exit(2);
            }
            return argv[++i];
        };
        if (a == "--list-devices") list = true;
        else if (a == "--in") audio.input = atoi(next());
        else if (a == "--out") audio.output = atoi(next());
        else if (a == "--channel") audio.channel = atoi(next()) - 1;
        else if (a == "--period") audio.period = atoi(next());
        else if (a == "--shared") audio.shared = true;
        else if (a == "--gain") gainDb = (float) atof(next());
        else if (a == "--volume") volume = (float) atof(next());
        else {
            Usage();
            return 2;
        }
    }
    if (list) return Audio_ListDevices() ? 0 : 1;
    if (audio.channel < 0) audio.channel = 0;

#ifdef _WIN32
    timeBeginPeriod(1);                    // 1 ms sleeps, so the main loop ticks every millisecond like the board's
    _setmode(_fileno(stdin), _O_BINARY);   // Lines end in \n both ways, as over the UART
    _setmode(_fileno(stdout), _O_BINARY);
#endif
    hw.inputGain = powf(10.0f, gainDb / 20.0f);
    hw.volume = volume;
    for (int i = 0; i < 7; i++) hw.controls[i] = 0.0f;
    for (int i = 0; i < 2; i++) hw.toggle[i] = 1;

    {
        std::lock_guard<std::recursive_mutex> g(engineLock);
        App_Init();  // As on the board: the engine, the chain and its envelope file, the relay, the console banner
        PlaceControls();
    }
    Console_Flush();
    if (!Audio_Open(audio)) return 1;
    fflush(stdout);
    Console_StartReader();

    while (!hw.quit) {
        {
            std::lock_guard<std::recursive_mutex> g(engineLock);
            App_Loop();
        }
        Console_Flush();
        std::this_thread::sleep_for(std::chrono::microseconds(500));
    }
    Audio_Close();
    Console_Flush();
    return 0;
}
