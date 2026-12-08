/* USER CODE BEGIN Header */
/**
  ******************************************************************************
  * @file           : main.c
  * @brief          : Main program body
  ******************************************************************************
  * @attention
  *
  * Copyright (c) 2026 STMicroelectronics.
  * All rights reserved.
  *
  * This software is licensed under terms that can be found in the LICENSE file
  * in the root directory of this software component.
  * If no LICENSE file comes with this software, it is provided AS-IS.
  *
  ******************************************************************************
  */
/* USER CODE END Header */
/* Includes ------------------------------------------------------------------*/
#include "main.h"

/* Private includes ----------------------------------------------------------*/
/* USER CODE BEGIN Includes */
#include "CS4270-Codec.h"
#include "../../../deps/DaisySP/Source/daisysp.h"
#include <cctype>
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <strings.h>



/* USER CODE END Includes */

/* Private typedef -----------------------------------------------------------*/
/* USER CODE BEGIN PTD */

/* USER CODE END PTD */

/* Private define ------------------------------------------------------------*/
/* USER CODE BEGIN PD */

#define SAMPLING_FREQUENCY_HZ 48000.0f

#define UINT16_TO_FLOAT 0.00001525878f
#define INT16_TO_FLOAT 	0.00003051757f
#define FLOAT_TO_INT16 	32768.0f

#define AUDIO_BUFFER_SIZE 48

// Number of ADC channels for controls (potentiometers)
#define CONTROL_SETTING_COUNT 7

// Controls have to be changed by +- this percentage amount to update FX parameters
#define CONTROL_SETTING_CHANGE_THRESHOLD 0.005f

/* USER CODE END PD */

/* Private macro -------------------------------------------------------------*/
/* USER CODE BEGIN PM */

/* USER CODE END PM */

/* Private variables ---------------------------------------------------------*/
ADC_HandleTypeDef hadc1;
DMA_HandleTypeDef hdma_adc1;

I2C_HandleTypeDef hi2c1;

SAI_HandleTypeDef hsai_BlockA1;
SAI_HandleTypeDef hsai_BlockB1;
DMA_HandleTypeDef hdma_sai1_a;
DMA_HandleTypeDef hdma_sai1_b;

TIM_HandleTypeDef htim3;

/* USER CODE BEGIN PV */


/* NON-CACHEABLE MEMORY */
int32_t adcBuf[AUDIO_BUFFER_SIZE] 		__attribute__ ((section(".audiobuffer")));
int32_t dacBuf[AUDIO_BUFFER_SIZE] 		__attribute__ ((section(".audiobuffer")));

static volatile int32_t *inBufPtr 		__attribute__ ((section(".audiobuffer")));
static volatile int32_t *outBufPtr 		__attribute__ ((section(".audiobuffer")));

volatile uint8_t processHalfFlag		__attribute__ ((section(".audiobuffer")));

volatile uint8_t controlSettingsLocked	__attribute__ ((section(".audiobuffer")));
volatile uint8_t controlSettingsFlag	__attribute__ ((section(".audiobuffer")));

volatile uint16_t controlSettingBuf[CONTROL_SETTING_COUNT] 	__attribute__ ((section(".audiobuffer")));
volatile float controlSetting[CONTROL_SETTING_COUNT]		__attribute__ ((section(".audiobuffer")));
float controlSettingAtAlt[CONTROL_SETTING_COUNT];  // Used for knob movement detection for alternate interval modes
volatile float  prevControlSetting[CONTROL_SETTING_COUNT]	__attribute__ ((section(".audiobuffer"))); // TODO Moved to global, see if knob turning works better


/////////////////////////////////////////////////////////////////////////////////
// fx/flinch: momentary semiquaver stutter
// FS2 taps the tempo. The relay is always on. While FS1 is held, the last semiquaver
// played before the press is frozen and retriggered every semiquaver. With FS1 up the
// codec input passes straight through.
// The duty cycle is set over USART3 (PB10 TX / PB11 RX, 115200 8N1, ST-LINK V3 virtual
// COM port): send "duty 50" or just "50". Send "status" for the current settings.
/////////////////////////////////////////////////////////////////////////////////

#define DEBOUNCE_MS         20u
#define UART_BAUD           115200u
#define TAP_MAX_INTERVAL_MS 2000u   // 30 BPM; a longer gap starts a new tap sequence
#define TAP_AVG_INTERVALS   4       // Moving average over the last 4 intervals (= last 5 taps)
#define TAP_MATCH_BPM_X100  1000u   // A tap within +-10.00 BPM of the current tempo joins the average
#define RELAY_MUTE_MS       40u     // Output muted this long around a relay switch to hide the click
#define FLINCH_DEFAULT_BPM_X100 10000u  // 100 BPM, used until FS2 has been tapped twice
#define FLINCH_DUTY_MIN     10u     // 10% of each semiquaver plays, then 90% silence
#define FLINCH_DUTY_MAX     200u    // Each repeat runs on for a second semiquaver, overlapping the next
#define FLINCH_DUTY_DEFAULT 100u    // Repeats back to back
#define FLINCH_EDGE_SAMPLES 144u    // 3 ms S-curves at the edges of each repeat for duty <= 100
#define FLINCH_SLICE_MAX    24000u  // Longest semiquaver in samples (30 BPM, the slowest tap tempo)
#define FLINCH_HISTORY_SIZE 65536u  // Input history in samples (power of 2, 256 KB). Must hold 2 x FLINCH_SLICE_MAX
#define UART_LINE_IDLE_MS   100u    // A line also ends after this long without a character (terminals that send no line ending)

// ---- USART3 (register level; the HAL UART driver isn't part of this project) ----

static char     uartRxLine[32];
static volatile uint8_t uartRxLen   = 0;
static volatile bool    uartRxReady = false;
static volatile uint32_t uartRxLastMs = 0;  // Tick of the last character received

static void UART3_Init(void)
{
    __HAL_RCC_GPIOB_CLK_ENABLE();
    __HAL_RCC_USART3_CLK_ENABLE();

    GPIO_InitTypeDef gpio = {0};
    gpio.Pin       = GPIO_PIN_10 | GPIO_PIN_11;
    gpio.Mode      = GPIO_MODE_AF_PP;
    gpio.Pull      = GPIO_PULLUP;
    gpio.Speed     = GPIO_SPEED_FREQ_LOW;
    gpio.Alternate = GPIO_AF7_USART3;
    HAL_GPIO_Init(GPIOB, &gpio);

    // USART3 kernel clock defaults to PCLK1
    uint32_t pclk = HAL_RCC_GetPCLK1Freq();
    USART3->CR1 = 0;
    USART3->BRR = (pclk + UART_BAUD / 2) / UART_BAUD;
    USART3->CR1 = USART_CR1_TE | USART_CR1_RE | USART_CR1_RXNEIE_RXFNEIE | USART_CR1_UE;

    // Lower priority than the audio DMA interrupts (priority 0)
    HAL_NVIC_SetPriority(USART3_IRQn, 5, 0);
    HAL_NVIC_EnableIRQ(USART3_IRQn);
}

static void UART3_Write(const char *s)
{
    while (*s) {
        if (*s == '\n') {
            while (!(USART3->ISR & USART_ISR_TXE_TXFNF)) {}
            USART3->TDR = '\r';
        }
        while (!(USART3->ISR & USART_ISR_TXE_TXFNF)) {}
        USART3->TDR = *s++;
    }
}

static void UART3_Printf(const char *fmt, ...)
{
    char buf[96];
    va_list args;
    va_start(args, fmt);
    vsnprintf(buf, sizeof(buf), fmt, args);
    va_end(args);
    UART3_Write(buf);
}

// Collects one line of input; the main loop handles it when uartRxReady is set
extern "C" void USART3_IRQHandler(void)
{
    uint32_t isr = USART3->ISR;
    if (isr & (USART_ISR_ORE | USART_ISR_FE | USART_ISR_NE)) {
        USART3->ICR = USART_ICR_ORECF | USART_ICR_FECF | USART_ICR_NECF;
    }
    if (isr & USART_ISR_RXNE_RXFNE) {
        char c = (char) USART3->RDR;
        if (uartRxReady) {
            return;  // Previous line not handled yet, drop input
        }
        if (c == '\r' || c == '\n') {
            if (uartRxLen > 0) {
                uartRxLine[uartRxLen] = '\0';
                uartRxReady = true;
            }
        } else if (uartRxLen < sizeof(uartRxLine) - 1) {
            uint8_t len = uartRxLen;
            uartRxLine[len] = c;
            uartRxLen = len + 1;
            uartRxLastMs = HAL_GetTick();
        }
    }
}

// ---- Footswitches ----

struct DebouncedInput {
    int stable;           // Debounced value
    int pending;          // Last raw value seen
    uint32_t changedAt;   // Tick when pending last changed
    uint32_t edgeCycles;  // DWT cycle count at the first edge away from 'stable' (before contact bounce)

    // Returns true when the debounced value changes
    bool Update(int raw, uint32_t now) {
        if (raw != pending) {
            if (pending == stable) {
                edgeCycles = DWT->CYCCNT;
            }
            pending = raw;
            changedAt = now;
        }
        if (pending != stable && (now - changedAt) >= DEBOUNCE_MS) {
            stable = pending;
            return true;
        }
        return false;
    }
};

// Footswitches pull the pin low when pressed
DebouncedInput footswitch[2];   // [0] = FS1 (PC11, flinch), [1] = FS2 (PA8, tap tempo)

// ---- Flinch (stutter) ----
//
// The relay stays on, so the codec always hears the guitar. With FS1 up the input passes
// straight through. The input is always recorded into flinchHistory, even while FS1 is
// down, so a quick re-press captures what was just played. On each FS1 down the slice is
// the last semiquaver before the press, and it repeats straight away. Over the next
// semiquaver it is copied into flinchSlice one sample at a time (no burst of work in the
// audio interrupt), together with the semiquaver after the press, so a repeat can run up
// to two semiquavers long (duty 200). Each sample is copied before playback reaches it.
// Engaging and releasing crossfade between the dry input and the stutter over
// FLINCH_EDGE_SAMPLES.
//
// Every semiquaver a new repeat starts at the beginning of the slice and plays for
// duty% of a semiquaver.
// - Up to 100: the end of each repeat S-curves down to silence, and just before the next
//   repeat the output S-curves up to that repeat's first sample, so it starts with no jump.
//   When the gap is too short for both (near 100) the two curves overlap; at 100 it is one
//   S-curve from the outgoing audio to the first sample.
// - Above 100: each repeat runs on by (duty - 100)% of a semiquaver and crossfades into
//   the next one.

float flinchHistory[FLINCH_HISTORY_SIZE];
uint32_t flinchWritePos = 0;  // Only used in the audio interrupt
float flinchSlice[2 * FLINCH_SLICE_MAX];  // The frozen slice: the semiquaver before the press, then the one after

volatile bool     flinchHeld = false;          // FS1 is down
volatile uint32_t flinchSliceLen = 0;          // One semiquaver in samples, from the tap tempo
volatile uint32_t flinchDuty = FLINCH_DUTY_DEFAULT;  // 10-200, percent of a semiquaver each repeat plays
volatile float    flinchGain = 1.0f;           // Volume compensation for the duty cycle

static uint32_t SemiquaverSamples(uint32_t bpmX100)
{
    // A semiquaver is a quarter beat: 48000 * 60 / 4 * 100 / bpmX100, rounded
    uint32_t samples = (72000000u + bpmX100 / 2) / bpmX100;
    if (samples > FLINCH_SLICE_MAX) {
        samples = FLINCH_SLICE_MAX;
    }
    return samples;
}

static void Flinch_SetDuty(uint32_t duty)
{
    // Below 100, keep the average power the same as duty 100: power scales with duty, so
    // gain = sqrt(100 / duty) (+10 dB at 10). Above 100 the equal-power crossfade already keeps the level.
    flinchGain = duty < 100 ? sqrtf(100.0f / (float) duty) : 1.0f;
    flinchDuty = duty;
}

// Raised-cosine S-curve: 0 at t = 0, 1 at t = 1, flat at both ends
static float SCurve(float t)
{
    return 0.5f - 0.5f * cosf(3.1415927f * t);
}

// Called per sample from the audio interrupt
static float Flinch_Process(float in)
{
    static bool wasHeld = false;
    static bool frozen = false;       // Stutter playing (including the release crossfade)
    static bool repeated = false;     // At least one repeat has finished, so a previous one can still be running on
    static uint32_t captureStart = 0; // History position of the slice start (one semiquaver before the press)
    static uint32_t sliceLen = 0;     // Semiquaver length latched at the press
    static uint32_t filled = 0;       // Samples since the press copied into flinchSlice (up to sliceLen)
    static uint32_t pos = 0;          // Position in the current repeat
    static uint32_t mixPos = 0;       // Dry/stutter crossfade: 0 = dry, FLINCH_EDGE_SAMPLES = all stutter

    bool held = flinchHeld;
    if (held && !wasHeld) {  // Every press captures a new slice, even during the release crossfade
        frozen = true;
        sliceLen = flinchSliceLen;
        captureStart = flinchWritePos - sliceLen;
        filled = 0;
        pos = 0;
        repeated = false;
    }
    wasHeld = held;
    if (held) {
        if (mixPos < FLINCH_EDGE_SAMPLES) mixPos++;
    } else if (mixPos > 0) {
        mixPos--;
    } else {
        frozen = false;
    }

    flinchHistory[flinchWritePos & (FLINCH_HISTORY_SIZE - 1)] = in;
    flinchWritePos++;

    if (frozen && filled < sliceLen) {
        flinchSlice[filled] = flinchHistory[(captureStart + filled) & (FLINCH_HISTORY_SIZE - 1)];  // Before the press
        flinchSlice[sliceLen + filled] = in;  // After the press, for repeats running on past a semiquaver
        filled++;
    }

    if (!frozen) {
        return in;
    }

    uint32_t duty = flinchDuty;  // Read every sample so UART changes apply straight away
    float out = 0.0f;
    if (duty <= 100) {
        uint32_t playLen = sliceLen * duty / 100;
        uint32_t fadeLen = playLen / 2 < FLINCH_EDGE_SAMPLES ? playLen / 2 : FLINCH_EDGE_SAMPLES;
        uint32_t approachLen = FLINCH_EDGE_SAMPLES;  // A semiquaver is always far longer than this
        if (pos < playLen) {
            float gain = 1.0f;
            if (pos + fadeLen >= playLen) {  // Fade-out: reaches 0 on the last played sample
                gain = 1.0f - SCurve((float) (pos + fadeLen + 1 - playLen) / (float) fadeLen);
            }
            out = flinchSlice[pos] * gain;
        }
        if (pos + approachLen >= sliceLen) {  // Approach: reaches the first sample on the last sample of the period
            float first = flinchSlice[0];
            out += first * SCurve((float) (pos + approachLen + 1 - sliceLen) / (float) approachLen);
        }
    } else {
        float current = flinchSlice[pos];
        uint32_t fadeLen = sliceLen * (duty - 100) / 100;
        if (repeated && pos < fadeLen) {
            // Equal-power crossfade (sin/cos) from the previous repeat's run-on into this repeat.
            // The two are unrelated audio, so their powers add and the level stays constant.
            float x = ((float) pos + 0.5f) / (float) fadeLen * 1.5707963f;
            float previous = flinchSlice[sliceLen + pos];
            out = current * sinf(x) + previous * cosf(x);
        } else {
            out = current;  // The first repeat has nothing to fade in from; the engage crossfade covers its start
        }
    }
    if (++pos >= sliceLen) {
        pos = 0;
        repeated = true;
    }
    out *= flinchGain;

    if (mixPos < FLINCH_EDGE_SAMPLES) {
        float mix = SCurve((float) mixPos / (float) FLINCH_EDGE_SAMPLES);
        out = in * (1.0f - mix) + out * mix;
    }
    return out;
}

static void PrintDuty(void)
{
    // Gain in hundredths of a dB, without float printf: 20 * log10(gain)
    int32_t dbX100 = (int32_t) lroundf(2000.0f * log10f(flinchGain));
    uint32_t mag = (uint32_t) (dbX100 < 0 ? -dbX100 : dbX100);
    UART3_Printf("Duty = %lu%% (gain %c%lu.%02lu dB)\n", (unsigned long) flinchDuty, dbX100 < 0 ? '-' : '+',
                 (unsigned long) (mag / 100), (unsigned long) (mag % 100));
}

// ---- Tap tempo (FS2) ----

uint32_t tapLastMs = 0;        // Tick of the previous tap (for the 2 s timeout; DWT wraps every ~15 s)
uint32_t tapLastCycles = 0;    // DWT cycle count of the previous tap's first edge (for precise timing)
bool     tapHaveFirst = false; // A first tap is waiting for its second
uint32_t tapBpmX100 = 0;       // BPM * 100; 0 until two taps have been made
uint32_t tapIntervals[TAP_AVG_INTERVALS]; // Recent tap intervals in CPU cycles (ring buffer)
uint8_t  tapIntervalCount = 0; // How many entries of tapIntervals are valid
uint8_t  tapIntervalNext = 0;  // Ring buffer write position

static uint32_t CyclesToBpmX100(uint64_t cycles)
{
    // BPM * 100 = 60 s * 100 * cycles_per_second / interval_cycles, rounded
    return (uint32_t) ((6000ull * SystemCoreClock + cycles / 2) / cycles);
}

static void TapTempo_ClearWindow(void)
{
    tapIntervalCount = 0;
    tapIntervalNext = 0;
}

static void TapTempo_AddInterval(uint32_t cycles)
{
    tapIntervals[tapIntervalNext] = cycles;
    tapIntervalNext = (tapIntervalNext + 1) % TAP_AVG_INTERVALS;
    if (tapIntervalCount < TAP_AVG_INTERVALS) {
        tapIntervalCount++;
    }
}

// Cycle counter used to time taps precisely (one count per CPU clock)
static void CycleCounter_Init(void)
{
    CoreDebug->DEMCR |= CoreDebug_DEMCR_TRCENA_Msk;
    *(volatile uint32_t *) 0xE0001FB0 = 0xC5ACCE55;  // DWT lock access register: unlock (needed on some H7s without a debugger)
    DWT->CYCCNT = 0;
    DWT->CTRL |= DWT_CTRL_CYCCNTENA_Msk;
}

static void PrintTapTempo(void)
{
    uint32_t bpmX100 = tapBpmX100 ? tapBpmX100 : FLINCH_DEFAULT_BPM_X100;
    uint32_t sliceMs = (flinchSliceLen + 24) / 48;
    UART3_Printf("Tempo = %lu.%02lu BPM%s, semiquaver = %lu ms\n", (unsigned long) (bpmX100 / 100),
                 (unsigned long) (bpmX100 % 100), tapBpmX100 ? "" : " (default, tap FS2 twice)", (unsigned long) sliceMs);
}

// Call on each FS2 press with the tick it was detected and the cycle count of its first edge.
// - A gap longer than TAP_MAX_INTERVAL_MS makes this tap the first of a new sequence.
// - An interval within +-10 BPM of the current tempo joins a moving average of the last 4 taps.
// - An interval outside that range starts a new tempo.
static void TapTempo_Tap(uint32_t nowMs, uint32_t edgeCycles)
{
    uint32_t intervalMs = nowMs - tapLastMs;
    uint32_t intervalCycles = edgeCycles - tapLastCycles;

    if (!tapHaveFirst || intervalMs > TAP_MAX_INTERVAL_MS || intervalCycles == 0) {
        TapTempo_ClearWindow();  // First tap of a new sequence
    } else {
        uint32_t tapBpm = CyclesToBpmX100(intervalCycles);
        uint32_t diff = (tapBpm > tapBpmX100) ? tapBpm - tapBpmX100 : tapBpmX100 - tapBpm;
        if (tapIntervalCount > 0 && diff > TAP_MATCH_BPM_X100) {
            TapTempo_ClearWindow();  // Too far from the current tempo: treat as a new tempo
        }
        TapTempo_AddInterval(intervalCycles);

        uint64_t sum = 0;
        for (uint8_t i = 0; i < tapIntervalCount; i++) {
            sum += tapIntervals[i];
        }
        tapBpmX100 = CyclesToBpmX100((sum + tapIntervalCount / 2) / tapIntervalCount);
        flinchSliceLen = SemiquaverSamples(tapBpmX100);  // Takes effect on the next FS1 press
        PrintTapTempo();
    }

    tapHaveFirst = true;
    tapLastMs = nowMs;
    tapLastCycles = edgeCycles;
}

// ---- Relay (switched on once at startup and left on) ----

bool     relayMuted = false;
uint32_t relayMutedAt = 0;

// Mute the output, switch the relay, and unmute RELAY_MUTE_MS later (see Relay_Update)
static void Relay_Set(bool on, uint32_t now)
{
    HAL_GPIO_WritePin(GPIO_Out_Mute_GPIO_Port, GPIO_Out_Mute_Pin, GPIO_PIN_SET);
    relayMuted = true;
    relayMutedAt = now;

    HAL_GPIO_WritePin(GPIO_Out_Bypass_GPIO_Port, GPIO_Out_Bypass_Pin, on ? GPIO_PIN_SET : GPIO_PIN_RESET);
}

static void Relay_Update(uint32_t now)
{
    if (relayMuted && (now - relayMutedAt) >= RELAY_MUTE_MS) {
        HAL_GPIO_WritePin(GPIO_Out_Mute_GPIO_Port, GPIO_Out_Mute_Pin, GPIO_PIN_RESET);
        relayMuted = false;
    }
}

static void PrintStatus(void)
{
    UART3_Write("--- status ---\n");
    PrintTapTempo();
    PrintDuty();
    UART3_Printf("FS1 %s (%s)\n", footswitch[0].stable ? "down" : "up", footswitch[0].stable ? "flinch" : "dry");
    UART3_Write("--------------\n");
}

static bool CommandIs(const char *line, const char *cmd)
{
    // Case-insensitive match, ignoring surrounding spaces
    while (*line == ' ') line++;
    while (*cmd) {
        if (tolower((unsigned char) *line++) != *cmd++) return false;
    }
    while (*line == ' ') line++;
    return *line == '\0';
}

// Parses "duty N" or a bare "N". Returns false if the line isn't a duty command.
static bool ParseDuty(const char *line, long *duty)
{
    while (*line == ' ') line++;
    if (strncasecmp(line, "duty", 4) == 0) {
        line += 4;
    }
    char *end;
    *duty = strtol(line, &end, 10);
    if (end == line) return false;
    while (*end == ' ') end++;
    return *end == '\0';
}





/* USER CODE END PV */

/* Private function prototypes -----------------------------------------------*/
void SystemClock_Config(void);
void PeriphCommonClock_Config(void);
static void MPU_Config(void);
static void MX_GPIO_Init(void);
static void MX_DMA_Init(void);
static void MX_SAI1_Init(void);
static void MX_I2C1_Init(void);
static void MX_ADC1_Init(void);
static void MX_TIM3_Init(void);
/* USER CODE BEGIN PFP */


void Process_HalfBuffer() {

    controlSettingsLocked = 1;


    // Input samples  ( TODO: Remove right channel, not used in this hardware)
    static float leftIn	= 0.0f;
    static float rightIn = 0.0f;

    // Output samples
    static float leftOut	= 0.0f;
    static float rightOut	= 0.0f;

    // Loop through half of audio buffer (double buffering), convert int->float, apply processing, convert float->int, set output buffers
    for (uint16_t sampleIndex = 0; sampleIndex < (AUDIO_BUFFER_SIZE/2) - 1; sampleIndex += 2) {

        /*
        * Convert current input samples (24-bits) to floats (two I2S data lines, two channels per data line)
        */

        // Extract 24-bits via bit mask
        inBufPtr[sampleIndex]		&= 0xFFFFFF;
        inBufPtr[sampleIndex + 1]	&= 0xFFFFFF;

        // Check if number is negative (sign bit)
        if (inBufPtr[sampleIndex] & 0x800000) {
            inBufPtr[sampleIndex] |= ~0xFFFFFF;
        }

        if (inBufPtr[sampleIndex + 1] & 0x800000) {
            inBufPtr[sampleIndex + 1] |= ~0xFFFFFF;
        }

        // Normalise to float (-1.0, +1.0)
        leftIn  = (float) inBufPtr[sampleIndex]     / (float) (0x7FFFFF);
        rightIn = (float) inBufPtr[sampleIndex + 1] / (float) (0x7FFFFF);

        /////////////////////////////////////////////////////////////////////////
        // BEGIN DSP ////////////////////////////////////////////////////////////
        ///////////////////////////////////////////////////////////////////////// 

        // fx/flinch: semiquaver stutter while FS1 is held
        leftOut = Flinch_Process(leftIn);

        /////////////////////////////////////////////////////////////////////////
        // END DSP ////////////////////////////////////////////////////////////
        ///////////////////////////////////////////////////////////////////////// 

        /*
        * Convert floats to 32-bit output samples
        */

        // Ensure output samples are within [-1.0,+1.0] range
        if (leftOut < -1.0f) {
            leftOut = -1.0f;
        } else if (leftOut > 1.0f) {
            leftOut =  1.0f;
        }

        if (rightOut < -1.0f) {
            rightOut = -1.0f;
        } else if (rightOut > 1.0f) {
            rightOut =  1.0f;
        }

        // Scale to 24-bit signed integer and set output buffer
        outBufPtr[sampleIndex]	   = (int32_t) (leftOut  * 0x7FFFFF);
        outBufPtr[sampleIndex + 1] = (int32_t) (rightOut * 0x7FFFFF);


    }

    controlSettingsLocked = 0;

}


/* ADC Callbacks */
void HAL_SAI_RxHalfCpltCallback(SAI_HandleTypeDef *hsai) {

	inBufPtr  = &(adcBuf[0]);
	outBufPtr = &(dacBuf[0]);

	Process_HalfBuffer();

}

void HAL_SAI_RxCpltCallback(SAI_HandleTypeDef *hsai) {

	inBufPtr  = &(adcBuf[AUDIO_BUFFER_SIZE/2]);
	outBufPtr = &(dacBuf[AUDIO_BUFFER_SIZE/2]);

	Process_HalfBuffer();

}

void HAL_ADC_ConvCpltCallback(ADC_HandleTypeDef *hadc) {

	if (hadc->Instance == ADC1) {

		controlSettingsFlag = 1;

	}

}



/* USER CODE END PFP */

/* Private user code ---------------------------------------------------------*/
/* USER CODE BEGIN 0 */

/* USER CODE END 0 */

/**
  * @brief  The application entry point.
  * @retval int
  */
int main(void)
{

  /* USER CODE BEGIN 1 */

  /* USER CODE END 1 */

  /* MPU Configuration--------------------------------------------------------*/
  MPU_Config();

  /* Enable the CPU Cache */

  /* Enable I-Cache---------------------------------------------------------*/
  SCB_EnableICache();

  /* Enable D-Cache---------------------------------------------------------*/
  SCB_EnableDCache();

  /* MCU Configuration--------------------------------------------------------*/

  /* Reset of all peripherals, Initializes the Flash interface and the Systick. */
  HAL_Init();

  /* USER CODE BEGIN Init */

  /* USER CODE END Init */

  /* Configure the system clock */
  SystemClock_Config();

  /* Configure the peripherals common clocks */
  PeriphCommonClock_Config();

  /* USER CODE BEGIN SysInit */

  /* USER CODE END SysInit */

  /* Initialize all configured peripherals */
  MX_GPIO_Init();
  MX_DMA_Init();
  MX_SAI1_Init();
  MX_I2C1_Init();
  MX_ADC1_Init();
  MX_TIM3_Init();
  /* USER CODE BEGIN 2 */


  HAL_StatusTypeDef halStatus;

  /* Initialise Control ADCs */

  halStatus = HAL_ADCEx_Calibration_Start(&hadc1, ADC_CALIB_OFFSET, ADC_SINGLE_ENDED);

  /* Start control setting ADCs and sampling timer */
  halStatus = HAL_ADC_Start_DMA(&hadc1, (uint32_t *) controlSettingBuf, CONTROL_SETTING_COUNT);
  halStatus = HAL_TIM_Base_Start(&htim3); // TODO Make sure timer reference is correct


  /* Initialise SAIs (to start clocks, so that codec PLL locks) */
  halStatus = HAL_SAI_Init(&hsai_BlockA1);
  halStatus = HAL_SAI_Init(&hsai_BlockB1);

  // Relay off until the codec is running; it is switched on below and stays on
  HAL_GPIO_WritePin(GPIOD, GPIO_PIN_0, GPIO_PIN_RESET);

  /*
   * Initialise codec
   */
  uint8_t codecInitStatus = CS4270_Init();

  /*
   * Start SAI DAC transmission
   */
  halStatus = HAL_SAI_Transmit_DMA(&hsai_BlockA1, (uint8_t *) dacBuf, AUDIO_BUFFER_SIZE);

  /*
   * Start SAI ADC reception
   */
  halStatus = HAL_SAI_Receive_DMA(&hsai_BlockB1,  (uint8_t *) adcBuf, AUDIO_BUFFER_SIZE);

  // Placeholders for using PWM for LEDs, currently just using GPIO, need to recheck values if using TIM code below
  //HAL_TIM_PWM_Start(&htim1, TIM_CHANNEL_2);
  //HAL_TIM_PWM_Start(&htim1, TIM_CHANNEL_3);
  //HAL_TIM_PWM_Start(&htim1, TIM_CHANNEL_4);


  UART3_Init();
  CycleCounter_Init();
  flinchSliceLen = SemiquaverSamples(FLINCH_DEFAULT_BPM_X100);
  Flinch_SetDuty(FLINCH_DUTY_DEFAULT);
  Relay_Set(true, HAL_GetTick());  // Audio always goes through the codec; FS1 up passes it straight through

  UART3_Write("\n\n=== GuitarPedalSTM32 flinch (fx/flinch) ===\n"
              "Tap FS2 for tempo, hold FS1 to stutter. Send 'duty 10'..'duty 200' (or just the number), or 'status'.\n");

  footswitch[0].stable = footswitch[0].pending = (HAL_GPIO_ReadPin(GPIOC, GPIO_PIN_11) == GPIO_PIN_RESET);
  footswitch[1].stable = footswitch[1].pending = (HAL_GPIO_ReadPin(GPIOA, GPIO_PIN_8) == GPIO_PIN_RESET);
  PrintStatus();

  /* USER CODE END 2 */

  /* Infinite loop */
  /* USER CODE BEGIN WHILE */
  while (1)
  {
    /* USER CODE END WHILE */

    /* USER CODE BEGIN 3 */
    uint32_t now = HAL_GetTick();

    // Footswitches
    if (footswitch[0].Update(HAL_GPIO_ReadPin(GPIOC, GPIO_PIN_11) == GPIO_PIN_RESET, now)) {
        // FS1 is momentary: held = stutter, released = dry
        flinchHeld = footswitch[0].stable;
        HAL_GPIO_WritePin(GPIOA, GPIO_PIN_11, footswitch[0].stable ? GPIO_PIN_SET : GPIO_PIN_RESET);  // Right LED
        UART3_Write(footswitch[0].stable ? "FS1 down: flinch\n" : "FS1 up: dry\n");
    }
    Relay_Update(now);
    if (footswitch[1].Update(HAL_GPIO_ReadPin(GPIOA, GPIO_PIN_8) == GPIO_PIN_RESET, now)) {
        if (footswitch[1].stable) {  // FS2 pressed: tap tempo
            TapTempo_Tap(now, footswitch[1].edgeCycles);
        }
    }

    // Commands
    if (!uartRxReady && uartRxLen > 0) {
        NVIC_DisableIRQ(USART3_IRQn);  // Don't let a character land between the check and ending the line
        if (uartRxLen > 0 && (HAL_GetTick() - uartRxLastMs) >= UART_LINE_IDLE_MS) {
            uartRxLine[uartRxLen] = '\0';
            uartRxReady = true;
        }
        NVIC_EnableIRQ(USART3_IRQn);
    }
    if (uartRxReady) {
        __asm volatile ("" ::: "memory");  // Read the line the UART interrupt just finished writing
        long duty;
        if (CommandIs(uartRxLine, "status")) {
            PrintStatus();
        } else if (ParseDuty(uartRxLine, &duty)) {
            if (duty < (long) FLINCH_DUTY_MIN || duty > (long) FLINCH_DUTY_MAX) {
                UART3_Printf("Duty must be %u-%u\n", FLINCH_DUTY_MIN, FLINCH_DUTY_MAX);
            } else {
                Flinch_SetDuty((uint32_t) duty);
                PrintDuty();
            }
        } else {
            UART3_Printf("Unknown command '%s'. Try: duty 10-200, status\n", uartRxLine);
        }
        uartRxLen = 0;
        uartRxReady = false;
    }


  } // end while
  /* USER CODE END 3 */
}

/**
  * @brief System Clock Configuration
  * @retval None
  */
void SystemClock_Config(void)
{
  RCC_OscInitTypeDef RCC_OscInitStruct = {0};
  RCC_ClkInitTypeDef RCC_ClkInitStruct = {0};

  /*AXI clock gating */
  RCC->CKGAENR = 0xE003FFFF;

  /** Supply configuration update enable
  */
  HAL_PWREx_ConfigSupply(PWR_LDO_SUPPLY);

  /** Configure the main internal regulator output voltage
  */
  __HAL_PWR_VOLTAGESCALING_CONFIG(PWR_REGULATOR_VOLTAGE_SCALE0);

  while(!__HAL_PWR_GET_FLAG(PWR_FLAG_VOSRDY)) {}

  /** Initializes the RCC Oscillators according to the specified parameters
  * in the RCC_OscInitTypeDef structure.
  */
  RCC_OscInitStruct.OscillatorType = RCC_OSCILLATORTYPE_HSE;
  RCC_OscInitStruct.HSEState = RCC_HSE_ON;
  RCC_OscInitStruct.PLL.PLLState = RCC_PLL_ON;
  RCC_OscInitStruct.PLL.PLLSource = RCC_PLLSOURCE_HSE;
  RCC_OscInitStruct.PLL.PLLM = 1;
  RCC_OscInitStruct.PLL.PLLN = 35;
  RCC_OscInitStruct.PLL.PLLP = 2;
  RCC_OscInitStruct.PLL.PLLQ = 2;
  RCC_OscInitStruct.PLL.PLLR = 2;
  RCC_OscInitStruct.PLL.PLLRGE = RCC_PLL1VCIRANGE_3;
  RCC_OscInitStruct.PLL.PLLVCOSEL = RCC_PLL1VCOWIDE;
  RCC_OscInitStruct.PLL.PLLFRACN = 0;
  if (HAL_RCC_OscConfig(&RCC_OscInitStruct) != HAL_OK)
  {
    Error_Handler();
  }

  /** Initializes the CPU, AHB and APB buses clocks
  */
  RCC_ClkInitStruct.ClockType = RCC_CLOCKTYPE_HCLK|RCC_CLOCKTYPE_SYSCLK
                              |RCC_CLOCKTYPE_PCLK1|RCC_CLOCKTYPE_PCLK2
                              |RCC_CLOCKTYPE_D3PCLK1|RCC_CLOCKTYPE_D1PCLK1;
  RCC_ClkInitStruct.SYSCLKSource = RCC_SYSCLKSOURCE_PLLCLK;
  RCC_ClkInitStruct.SYSCLKDivider = RCC_SYSCLK_DIV1;
  RCC_ClkInitStruct.AHBCLKDivider = RCC_HCLK_DIV1;
  RCC_ClkInitStruct.APB3CLKDivider = RCC_APB3_DIV2;
  RCC_ClkInitStruct.APB1CLKDivider = RCC_APB1_DIV2;
  RCC_ClkInitStruct.APB2CLKDivider = RCC_APB2_DIV2;
  RCC_ClkInitStruct.APB4CLKDivider = RCC_APB4_DIV2;

  if (HAL_RCC_ClockConfig(&RCC_ClkInitStruct, FLASH_LATENCY_6) != HAL_OK)
  {
    Error_Handler();
  }
}

/**
  * @brief Peripherals Common Clock Configuration
  * @retval None
  */
void PeriphCommonClock_Config(void)
{
  RCC_PeriphCLKInitTypeDef PeriphClkInitStruct = {0};

  /** Initializes the peripherals clock
  */
  PeriphClkInitStruct.PeriphClockSelection = RCC_PERIPHCLK_ADC|RCC_PERIPHCLK_SAI1;
  PeriphClkInitStruct.PLL2.PLL2M = 10;
  PeriphClkInitStruct.PLL2.PLL2N = 192;
  PeriphClkInitStruct.PLL2.PLL2P = 25;
  PeriphClkInitStruct.PLL2.PLL2Q = 2;
  PeriphClkInitStruct.PLL2.PLL2R = 2;
  PeriphClkInitStruct.PLL2.PLL2RGE = RCC_PLL2VCIRANGE_0;
  PeriphClkInitStruct.PLL2.PLL2VCOSEL = RCC_PLL2VCOWIDE;
  PeriphClkInitStruct.PLL2.PLL2FRACN = 0;
  PeriphClkInitStruct.Sai1ClockSelection = RCC_SAI1CLKSOURCE_PLL2;
  PeriphClkInitStruct.AdcClockSelection = RCC_ADCCLKSOURCE_PLL2;
  if (HAL_RCCEx_PeriphCLKConfig(&PeriphClkInitStruct) != HAL_OK)
  {
    Error_Handler();
  }
}

/**
  * @brief ADC1 Initialization Function
  * @param None
  * @retval None
  */
static void MX_ADC1_Init(void)
{

  /* USER CODE BEGIN ADC1_Init 0 */

  /* USER CODE END ADC1_Init 0 */

  ADC_MultiModeTypeDef multimode = {0};
  ADC_ChannelConfTypeDef sConfig = {0};

  /* USER CODE BEGIN ADC1_Init 1 */

  /* USER CODE END ADC1_Init 1 */

  /** Common config
  */
  hadc1.Instance = ADC1;
  hadc1.Init.ClockPrescaler = ADC_CLOCK_ASYNC_DIV1;
  hadc1.Init.Resolution = ADC_RESOLUTION_16B;
  hadc1.Init.ScanConvMode = ADC_SCAN_ENABLE;
  hadc1.Init.EOCSelection = ADC_EOC_SEQ_CONV;
  hadc1.Init.LowPowerAutoWait = DISABLE;
  hadc1.Init.ContinuousConvMode = DISABLE;
  hadc1.Init.NbrOfConversion = 7;
  hadc1.Init.DiscontinuousConvMode = DISABLE;
  hadc1.Init.ExternalTrigConv = ADC_EXTERNALTRIG_T3_TRGO;
  hadc1.Init.ExternalTrigConvEdge = ADC_EXTERNALTRIGCONVEDGE_RISING;
  hadc1.Init.ConversionDataManagement = ADC_CONVERSIONDATA_DMA_CIRCULAR;
  hadc1.Init.Overrun = ADC_OVR_DATA_PRESERVED;
  hadc1.Init.LeftBitShift = ADC_LEFTBITSHIFT_NONE;
  hadc1.Init.OversamplingMode = DISABLE;
  if (HAL_ADC_Init(&hadc1) != HAL_OK)
  {
    Error_Handler();
  }

  /** Configure the ADC multi-mode
  */
  multimode.Mode = ADC_MODE_INDEPENDENT;
  if (HAL_ADCEx_MultiModeConfigChannel(&hadc1, &multimode) != HAL_OK)
  {
    Error_Handler();
  }

  /** Configure Regular Channel
  */
  sConfig.Channel = ADC_CHANNEL_5;
  sConfig.Rank = ADC_REGULAR_RANK_1;
  sConfig.SamplingTime = ADC_SAMPLETIME_32CYCLES_5;
  sConfig.SingleDiff = ADC_SINGLE_ENDED;
  sConfig.OffsetNumber = ADC_OFFSET_NONE;
  sConfig.Offset = 0;
  sConfig.OffsetSignedSaturation = DISABLE;
  if (HAL_ADC_ConfigChannel(&hadc1, &sConfig) != HAL_OK)
  {
    Error_Handler();
  }

  /** Configure Regular Channel
  */
  sConfig.Channel = ADC_CHANNEL_9;
  sConfig.Rank = ADC_REGULAR_RANK_2;
  if (HAL_ADC_ConfigChannel(&hadc1, &sConfig) != HAL_OK)
  {
    Error_Handler();
  }

  /** Configure Regular Channel
  */
  sConfig.Channel = ADC_CHANNEL_8;
  sConfig.Rank = ADC_REGULAR_RANK_3;
  if (HAL_ADC_ConfigChannel(&hadc1, &sConfig) != HAL_OK)
  {
    Error_Handler();
  }

  /** Configure Regular Channel
  */
  sConfig.Channel = ADC_CHANNEL_4;
  sConfig.Rank = ADC_REGULAR_RANK_4;
  if (HAL_ADC_ConfigChannel(&hadc1, &sConfig) != HAL_OK)
  {
    Error_Handler();
  }

  /** Configure Regular Channel
  */
  sConfig.Channel = ADC_CHANNEL_7;
  sConfig.Rank = ADC_REGULAR_RANK_5;
  if (HAL_ADC_ConfigChannel(&hadc1, &sConfig) != HAL_OK)
  {
    Error_Handler();
  }

  /** Configure Regular Channel
  */
  sConfig.Channel = ADC_CHANNEL_3;
  sConfig.Rank = ADC_REGULAR_RANK_6;
  if (HAL_ADC_ConfigChannel(&hadc1, &sConfig) != HAL_OK)
  {
    Error_Handler();
  }

  /** Configure Regular Channel
  */
  sConfig.Channel = ADC_CHANNEL_19;
  sConfig.Rank = ADC_REGULAR_RANK_7;
  if (HAL_ADC_ConfigChannel(&hadc1, &sConfig) != HAL_OK)
  {
    Error_Handler();
  }
  /* USER CODE BEGIN ADC1_Init 2 */

  /* USER CODE END ADC1_Init 2 */

}

/**
  * @brief I2C1 Initialization Function
  * @param None
  * @retval None
  */
static void MX_I2C1_Init(void)
{

  /* USER CODE BEGIN I2C1_Init 0 */

  /* USER CODE END I2C1_Init 0 */

  /* USER CODE BEGIN I2C1_Init 1 */

  /* USER CODE END I2C1_Init 1 */
  hi2c1.Instance = I2C1;
  hi2c1.Init.Timing = 0x20B0CCFF;
  hi2c1.Init.OwnAddress1 = 0;
  hi2c1.Init.AddressingMode = I2C_ADDRESSINGMODE_7BIT;
  hi2c1.Init.DualAddressMode = I2C_DUALADDRESS_DISABLE;
  hi2c1.Init.OwnAddress2 = 0;
  hi2c1.Init.OwnAddress2Masks = I2C_OA2_NOMASK;
  hi2c1.Init.GeneralCallMode = I2C_GENERALCALL_DISABLE;
  hi2c1.Init.NoStretchMode = I2C_NOSTRETCH_DISABLE;
  if (HAL_I2C_Init(&hi2c1) != HAL_OK)
  {
    Error_Handler();
  }

  /** Configure Analogue filter
  */
  if (HAL_I2CEx_ConfigAnalogFilter(&hi2c1, I2C_ANALOGFILTER_ENABLE) != HAL_OK)
  {
    Error_Handler();
  }

  /** Configure Digital filter
  */
  if (HAL_I2CEx_ConfigDigitalFilter(&hi2c1, 0) != HAL_OK)
  {
    Error_Handler();
  }
  /* USER CODE BEGIN I2C1_Init 2 */

  /* USER CODE END I2C1_Init 2 */

}

/**
  * @brief SAI1 Initialization Function
  * @param None
  * @retval None
  */
static void MX_SAI1_Init(void)
{

  /* USER CODE BEGIN SAI1_Init 0 */

  /* USER CODE END SAI1_Init 0 */

  /* USER CODE BEGIN SAI1_Init 1 */

  /* USER CODE END SAI1_Init 1 */
  hsai_BlockA1.Instance = SAI1_Block_A;
  hsai_BlockA1.Init.AudioMode = SAI_MODEMASTER_TX;
  hsai_BlockA1.Init.Synchro = SAI_ASYNCHRONOUS;
  hsai_BlockA1.Init.OutputDrive = SAI_OUTPUTDRIVE_DISABLE;
  hsai_BlockA1.Init.NoDivider = SAI_MASTERDIVIDER_ENABLE;
  hsai_BlockA1.Init.FIFOThreshold = SAI_FIFOTHRESHOLD_EMPTY;
  hsai_BlockA1.Init.AudioFrequency = SAI_AUDIO_FREQUENCY_48K;
  hsai_BlockA1.Init.SynchroExt = SAI_SYNCEXT_DISABLE;
  hsai_BlockA1.Init.MonoStereoMode = SAI_STEREOMODE;
  hsai_BlockA1.Init.CompandingMode = SAI_NOCOMPANDING;
  hsai_BlockA1.Init.TriState = SAI_OUTPUT_NOTRELEASED;
  if (HAL_SAI_InitProtocol(&hsai_BlockA1, SAI_I2S_STANDARD, SAI_PROTOCOL_DATASIZE_24BIT, 2) != HAL_OK)
  {
    Error_Handler();
  }
  hsai_BlockB1.Instance = SAI1_Block_B;
  hsai_BlockB1.Init.AudioMode = SAI_MODESLAVE_RX;
  hsai_BlockB1.Init.Synchro = SAI_SYNCHRONOUS;
  hsai_BlockB1.Init.OutputDrive = SAI_OUTPUTDRIVE_DISABLE;
  hsai_BlockB1.Init.FIFOThreshold = SAI_FIFOTHRESHOLD_EMPTY;
  hsai_BlockB1.Init.SynchroExt = SAI_SYNCEXT_DISABLE;
  hsai_BlockB1.Init.MonoStereoMode = SAI_STEREOMODE;
  hsai_BlockB1.Init.CompandingMode = SAI_NOCOMPANDING;
  hsai_BlockB1.Init.TriState = SAI_OUTPUT_NOTRELEASED;
  if (HAL_SAI_InitProtocol(&hsai_BlockB1, SAI_I2S_STANDARD, SAI_PROTOCOL_DATASIZE_24BIT, 2) != HAL_OK)
  {
    Error_Handler();
  }
  /* USER CODE BEGIN SAI1_Init 2 */

  /* USER CODE END SAI1_Init 2 */

}

/**
  * @brief TIM3 Initialization Function
  * @param None
  * @retval None
  */
static void MX_TIM3_Init(void)
{

  /* USER CODE BEGIN TIM3_Init 0 */

  /* USER CODE END TIM3_Init 0 */

  TIM_ClockConfigTypeDef sClockSourceConfig = {0};
  TIM_MasterConfigTypeDef sMasterConfig = {0};
  TIM_OC_InitTypeDef sConfigOC = {0};

  /* USER CODE BEGIN TIM3_Init 1 */

  /* USER CODE END TIM3_Init 1 */
  htim3.Instance = TIM3;
  htim3.Init.Prescaler = 16000 - 1;
  htim3.Init.CounterMode = TIM_COUNTERMODE_UP;
  htim3.Init.Period = 100-1;
  htim3.Init.ClockDivision = TIM_CLOCKDIVISION_DIV1;
  htim3.Init.AutoReloadPreload = TIM_AUTORELOAD_PRELOAD_DISABLE;
  if (HAL_TIM_Base_Init(&htim3) != HAL_OK)
  {
    Error_Handler();
  }
  sClockSourceConfig.ClockSource = TIM_CLOCKSOURCE_INTERNAL;
  if (HAL_TIM_ConfigClockSource(&htim3, &sClockSourceConfig) != HAL_OK)
  {
    Error_Handler();
  }
  if (HAL_TIM_PWM_Init(&htim3) != HAL_OK)
  {
    Error_Handler();
  }
  sMasterConfig.MasterOutputTrigger = TIM_TRGO_UPDATE;
  sMasterConfig.MasterSlaveMode = TIM_MASTERSLAVEMODE_DISABLE;
  if (HAL_TIMEx_MasterConfigSynchronization(&htim3, &sMasterConfig) != HAL_OK)
  {
    Error_Handler();
  }
  sConfigOC.OCMode = TIM_OCMODE_PWM1;
  sConfigOC.Pulse = 0;
  sConfigOC.OCPolarity = TIM_OCPOLARITY_HIGH;
  sConfigOC.OCFastMode = TIM_OCFAST_DISABLE;
  if (HAL_TIM_PWM_ConfigChannel(&htim3, &sConfigOC, TIM_CHANNEL_1) != HAL_OK)
  {
    Error_Handler();
  }
  /* USER CODE BEGIN TIM3_Init 2 */

  /* USER CODE END TIM3_Init 2 */

}

/**
  * Enable DMA controller clock
  */
static void MX_DMA_Init(void)
{

  /* DMA controller clock enable */
  __HAL_RCC_DMA1_CLK_ENABLE();

  /* DMA interrupt init */
  /* DMA1_Stream0_IRQn interrupt configuration */
  HAL_NVIC_SetPriority(DMA1_Stream0_IRQn, 0, 0);
  HAL_NVIC_EnableIRQ(DMA1_Stream0_IRQn);
  /* DMA1_Stream1_IRQn interrupt configuration */
  HAL_NVIC_SetPriority(DMA1_Stream1_IRQn, 0, 0);
  HAL_NVIC_EnableIRQ(DMA1_Stream1_IRQn);
  /* DMA1_Stream2_IRQn interrupt configuration */
  HAL_NVIC_SetPriority(DMA1_Stream2_IRQn, 0, 0);
  HAL_NVIC_EnableIRQ(DMA1_Stream2_IRQn);

}

/**
  * @brief GPIO Initialization Function
  * @param None
  * @retval None
  */
static void MX_GPIO_Init(void)
{
  GPIO_InitTypeDef GPIO_InitStruct = {0};
  /* USER CODE BEGIN MX_GPIO_Init_1 */

  /* USER CODE END MX_GPIO_Init_1 */

  /* GPIO Ports Clock Enable */
  __HAL_RCC_GPIOE_CLK_ENABLE();
  __HAL_RCC_GPIOH_CLK_ENABLE();
  __HAL_RCC_GPIOA_CLK_ENABLE();
  __HAL_RCC_GPIOC_CLK_ENABLE();
  __HAL_RCC_GPIOB_CLK_ENABLE();
  __HAL_RCC_GPIOD_CLK_ENABLE();

  /*Configure GPIO pin Output Level */
  HAL_GPIO_WritePin(GPIOA, GPIO_PIN_9|GPIO_PIN_11, GPIO_PIN_RESET);

  /*Configure GPIO pin Output Level */
  HAL_GPIO_WritePin(GPIOD, GPIO_Out_Bypass_Pin|GPIO_Out_Mute_Pin, GPIO_PIN_RESET);

  /*Configure GPIO pin Output Level */
  HAL_GPIO_WritePin(GPIO_Output_CODEC_RESET_GPIO_Port, GPIO_Output_CODEC_RESET_Pin, GPIO_PIN_RESET);

  /*Configure GPIO pins : GPIO_INP_SW1_DOWN_Pin GPIO_input_Footswitch2_or_ledR_Pin */
  GPIO_InitStruct.Pin = GPIO_INP_SW1_DOWN_Pin|GPIO_input_Footswitch2_or_ledR_Pin;
  GPIO_InitStruct.Mode = GPIO_MODE_INPUT;
  GPIO_InitStruct.Pull = GPIO_PULLUP;
  HAL_GPIO_Init(GPIOA, &GPIO_InitStruct);

  /*Configure GPIO pins : GPIO_INP_SW1_UP_Pin GPIO_INP_SW2_DOWN_Pin GPIO_INP_SW2_UP_Pin */
  GPIO_InitStruct.Pin = GPIO_INP_SW1_UP_Pin|GPIO_INP_SW2_DOWN_Pin|GPIO_INP_SW2_UP_Pin;
  GPIO_InitStruct.Mode = GPIO_MODE_INPUT;
  GPIO_InitStruct.Pull = GPIO_PULLUP;
  HAL_GPIO_Init(GPIOE, &GPIO_InitStruct);

  /*Configure GPIO pins : PA9 PA11 */
  GPIO_InitStruct.Pin = GPIO_PIN_9|GPIO_PIN_11;
  GPIO_InitStruct.Mode = GPIO_MODE_OUTPUT_PP;
  GPIO_InitStruct.Pull = GPIO_NOPULL;
  GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_LOW;
  HAL_GPIO_Init(GPIOA, &GPIO_InitStruct);

  /*Configure GPIO pin : GPIO_In_Footsw_Pin */
  GPIO_InitStruct.Pin = GPIO_In_Footsw_Pin;
  GPIO_InitStruct.Mode = GPIO_MODE_INPUT;
  GPIO_InitStruct.Pull = GPIO_PULLUP;
  HAL_GPIO_Init(GPIO_In_Footsw_GPIO_Port, &GPIO_InitStruct);

  /*Configure GPIO pins : GPIO_Out_Bypass_Pin GPIO_Out_Mute_Pin */
  GPIO_InitStruct.Pin = GPIO_Out_Bypass_Pin|GPIO_Out_Mute_Pin;
  GPIO_InitStruct.Mode = GPIO_MODE_OUTPUT_PP;
  GPIO_InitStruct.Pull = GPIO_NOPULL;
  GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_LOW;
  HAL_GPIO_Init(GPIOD, &GPIO_InitStruct);

  /*Configure GPIO pin : GPIO_Output_CODEC_RESET_Pin */
  GPIO_InitStruct.Pin = GPIO_Output_CODEC_RESET_Pin;
  GPIO_InitStruct.Mode = GPIO_MODE_OUTPUT_PP;
  GPIO_InitStruct.Pull = GPIO_NOPULL;
  GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_LOW;
  HAL_GPIO_Init(GPIO_Output_CODEC_RESET_GPIO_Port, &GPIO_InitStruct);

  /* USER CODE BEGIN MX_GPIO_Init_2 */

  /* USER CODE END MX_GPIO_Init_2 */
}

/* USER CODE BEGIN 4 */

/* USER CODE END 4 */

 /* MPU Configuration */

void MPU_Config(void)
{
  MPU_Region_InitTypeDef MPU_InitStruct = {0};

  /* Disables the MPU */
  HAL_MPU_Disable();

  /** Initializes and configures the Region and the memory to be protected
  */
  MPU_InitStruct.Enable = MPU_REGION_ENABLE;
  MPU_InitStruct.Number = MPU_REGION_NUMBER0;
  MPU_InitStruct.BaseAddress = 0x30000000;
  MPU_InitStruct.Size = MPU_REGION_SIZE_128KB;
  MPU_InitStruct.SubRegionDisable = 0x0;
  MPU_InitStruct.TypeExtField = MPU_TEX_LEVEL0;
  MPU_InitStruct.AccessPermission = MPU_REGION_FULL_ACCESS;
  MPU_InitStruct.DisableExec = MPU_INSTRUCTION_ACCESS_DISABLE;
  MPU_InitStruct.IsShareable = MPU_ACCESS_NOT_SHAREABLE;
  MPU_InitStruct.IsCacheable = MPU_ACCESS_NOT_CACHEABLE;
  MPU_InitStruct.IsBufferable = MPU_ACCESS_NOT_BUFFERABLE;

  HAL_MPU_ConfigRegion(&MPU_InitStruct);
  /* Enables the MPU */
  HAL_MPU_Enable(MPU_PRIVILEGED_DEFAULT);

}

/**
  * @brief  This function is executed in case of error occurrence.
  * @retval None
  */
void Error_Handler(void)
{
  /* USER CODE BEGIN Error_Handler_Debug */
  /* User can add his own implementation to report the HAL error return state */
  __disable_irq();
  while (1)
  {
  }
  /* USER CODE END Error_Handler_Debug */
}
#ifdef USE_FULL_ASSERT
/**
  * @brief  Reports the name of the source file and the source line number
  *         where the assert_param error has occurred.
  * @param  file: pointer to the source file name
  * @param  line: assert_param error line source number
  * @retval None
  */
void assert_failed(uint8_t *file, uint32_t line)
{
  /* USER CODE BEGIN 6 */
  /* User can add his own implementation to report the file name and line number,
     ex: printf("Wrong parameters value: file %s on line %d\r\n", file, line) */
  /* USER CODE END 6 */
}
#endif /* USE_FULL_ASSERT */
