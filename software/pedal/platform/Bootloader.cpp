#include "platform/Bootloader.h"

#include <cstdint>

#include "main.h"

namespace {

constexpr uint32_t kRequest = 0xB0071DADu;     // In TAMP backup register 0: "start the bootloader"
constexpr uint32_t kSystemMemory = 0x1FF0A000u;  // The bootloader's vector table, STM32H7A3/B3/B0 (AN2606)
constexpr uint32_t kProgram = 0x08000000u;       // This program's (flash)

// The backup registers: kept across a reset (not a power cycle), written only with the backup domain open
void OpenBackupDomain()
{
    RCC->APB4ENR |= RCC_APB4ENR_RTCAPBEN;  // TAMP's registers are on the RTC's APB clock
    (void) RCC->APB4ENR;
    PWR->CR1 |= PWR_CR1_DBP;
    while (!(PWR->CR1 & PWR_CR1_DBP)) {}
}

}  // namespace

void Bootloader_Boot()
{
    OpenBackupDomain();
    const bool asked = TAMP->BKP0R == kRequest;
    TAMP->BKP0R = 0;  // Once: the next reset starts the program
    PWR->CR1 &= ~PWR_CR1_DBP;

    const uint32_t sp = *reinterpret_cast<volatile uint32_t *>(kSystemMemory);
    const uint32_t pc = *reinterpret_cast<volatile uint32_t *>(kSystemMemory + 4);
    // Only into something that looks like the bootloader: a stack in RAM, a reset handler in system memory
    const bool there = sp >= 0x20000000u && sp < 0x38010000u && pc >= 0x1FF00000u && pc < 0x1FF20000u;
    if (!asked || !there) {
        SCB->VTOR = kProgram;
        __DSB();
        __ISB();
        return;
    }
    // Straight after a reset: no interrupt, cache or clock of ours is on yet
    __set_MSP(sp);
    reinterpret_cast<void (*)()>(pc)();
    for (;;) {}
}

void Bootloader_Request()
{
    OpenBackupDomain();
    TAMP->BKP0R = kRequest;
    __DSB();
    NVIC_SystemReset();
}
