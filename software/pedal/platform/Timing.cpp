#include "platform/Timing.h"

#include "main.h"

void Timing_Init()
{
    CoreDebug->DEMCR |= CoreDebug_DEMCR_TRCENA_Msk;
    *(volatile uint32_t *) 0xE0001FB0 = 0xC5ACCE55;  // DWT lock access register: unlock (needed on some H7s without a debugger)
    DWT->CYCCNT = 0;
    DWT->CTRL |= DWT_CTRL_CYCCNTENA_Msk;
}

uint32_t Timing_Millis()
{
    return HAL_GetTick();
}

uint32_t Timing_Cycles()
{
    return DWT->CYCCNT;
}

uint32_t Timing_CpuHz()
{
    return SystemCoreClock;
}
