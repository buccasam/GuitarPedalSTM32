#include "platform/AudioIO.h"

#include "main.h"
#include "platform/CS4270-Codec.h"

// Defined by CubeMX in Core/Src/main.cpp
extern SAI_HandleTypeDef hsai_BlockA1;  // DAC (transmit)
extern SAI_HandleTypeDef hsai_BlockB1;  // ADC (receive)

namespace {

constexpr size_t kChannels = 2;                             // The codec always sends left + right
constexpr size_t kDmaWords = 2 * kChannels * kBlockFrames;  // Two halves (double buffering): 48 words

// Non-cacheable RAM_CD (see MPU_Config), so the CPU and DMA always see the same data
int32_t adcBuf[kDmaWords] __attribute__((section(".audiobuffer")));
int32_t dacBuf[kDmaWords] __attribute__((section(".audiobuffer")));

// The block just processed, handed to the DAC when the next one starts. The DAC's DMA reads about two frames ahead of
// the ADC's, so written straight into dacBuf a block had to be ready by ~83 % of its time: a chain between that and
// 100 % played a few old samples at every block's start, heard as a ringing at 4, 8, 12... kHz.
int32_t ready[kBlockFrames] = {};

AudioCallback audioCallback = nullptr;
uint32_t      savedPrimask = 0;

// Converts one half of the DMA buffers: 24-bit samples in, floats to the callback, 24-bit samples out
void ProcessHalf(size_t offset)
{
    const volatile int32_t *rx = adcBuf + offset;
    volatile int32_t *tx = dacBuf + offset;
    float in[kBlockFrames];
    float out[kBlockFrames];

    for (size_t i = 0; i < kBlockFrames; i++) {
        tx[kChannels * i]     = ready[i];
        tx[kChannels * i + 1] = 0;  // Right channel: unused on this hardware
    }

    for (size_t i = 0; i < kBlockFrames; i++) {
        int32_t s = rx[kChannels * i] & 0xFFFFFF;  // Left channel, 24 bits
        if (s & 0x800000) {
            s |= ~0xFFFFFF;  // Sign-extend
        }
        in[i] = (float) s / (float) 0x7FFFFF;
    }

    if (audioCallback) {
        audioCallback(in, out, kBlockFrames);
    } else {
        for (size_t i = 0; i < kBlockFrames; i++) out[i] = 0.0f;
    }

    for (size_t i = 0; i < kBlockFrames; i++) {
        float s = out[i];
        if (s < -1.0f) {
            s = -1.0f;
        } else if (s > 1.0f) {
            s = 1.0f;
        }
        ready[i] = (int32_t) (s * 0x7FFFFF);
    }
}

}  // namespace

bool AudioIO_Start(AudioCallback callback)
{
    audioCallback = callback;

    // Start the SAI clocks first, so the codec's PLL can lock
    HAL_SAI_Init(&hsai_BlockA1);
    HAL_SAI_Init(&hsai_BlockB1);

    bool codecOk = (CS4270_Init() == 0);

    HAL_SAI_Transmit_DMA(&hsai_BlockA1, (uint8_t *) dacBuf, kDmaWords);
    HAL_SAI_Receive_DMA(&hsai_BlockB1, (uint8_t *) adcBuf, kDmaWords);
    return codecOk;
}

void AudioIO_Lock()
{
    uint32_t primask = __get_PRIMASK();
    __disable_irq();
    savedPrimask = primask;
}

void AudioIO_Unlock()
{
    __set_PRIMASK(savedPrimask);
}

// HAL calls these from the SAI receive DMA interrupt
extern "C" void HAL_SAI_RxHalfCpltCallback(SAI_HandleTypeDef *)
{
    ProcessHalf(0);
}

extern "C" void HAL_SAI_RxCpltCallback(SAI_HandleTypeDef *)
{
    ProcessHalf(kDmaWords / 2);
}
