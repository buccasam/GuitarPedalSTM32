#include "platform/Controls.h"

#include "main.h"

// Defined by CubeMX in Core/Src/main.cpp
extern ADC_HandleTypeDef hadc1;
extern TIM_HandleTypeDef htim3;

namespace {

// DMA target: non-cacheable RAM_CD (see MPU_Config)
volatile uint16_t controlBuf[kControlCount] __attribute__((section(".audiobuffer")));

}  // namespace

void Controls_Start()
{
    HAL_ADCEx_Calibration_Start(&hadc1, ADC_CALIB_OFFSET, ADC_SINGLE_ENDED);
    HAL_ADC_Start_DMA(&hadc1, (uint32_t *) controlBuf, kControlCount);
    HAL_TIM_Base_Start(&htim3);  // Triggers each ADC scan
}

uint16_t Controls_Raw(size_t i)
{
    return i < kControlCount ? controlBuf[i] : 0;
}
