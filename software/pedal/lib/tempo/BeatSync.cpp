#include "lib/tempo/BeatSync.h"

const char *const BeatSync::kSyncLabels[] = {"off", "4/1", "2/1", "1/1", "1/2", "1/4", "1/4T", "1/8", "1/8T", "1/16"};

float BeatSync::Beats(float sync)
{
    static const float kBeats[] = {0.0f, 16.0f, 8.0f, 4.0f, 2.0f, 1.0f, 2.0f / 3.0f, 0.5f, 1.0f / 3.0f, 0.25f};
    long i = lroundf(sync);
    if (i < 0 || i > (long) kSyncMax) return 0.0f;
    return kBeats[i];
}
