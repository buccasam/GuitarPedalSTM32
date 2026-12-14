#include "platform/Console.h"

#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <cstring>

#include "main.h"
#include "platform/Bootloader.h"

namespace {

constexpr uint32_t kBaud       = 115200;
constexpr uint32_t kLineIdleMs = 100;  // A line also ends after this long without a character

// Written by the USART3 interrupt until rxReady is set, then read by Console_ReadLine
char rxLine[64];
volatile uint8_t  rxLen    = 0;
volatile bool     rxReady  = false;
volatile uint32_t rxLastMs = 0;  // Tick of the last character received

}  // namespace

void Console_Init()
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
    USART3->BRR = (pclk + kBaud / 2) / kBaud;
    // FIFO mode: the 16-character receive FIFO holds what arrives while the audio interrupt runs (about
    // two characters' time per 250 us block at 64% load). Without it every other character of a line was lost
    USART3->CR1 = USART_CR1_FIFOEN | USART_CR1_TE | USART_CR1_RE | USART_CR1_RXNEIE_RXFNEIE | USART_CR1_UE;

    // Lower priority than the audio DMA interrupts (priority 0)
    HAL_NVIC_SetPriority(USART3_IRQn, 5, 0);
    HAL_NVIC_EnableIRQ(USART3_IRQn);
}

void Console_Write(const char *s)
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

void Console_Printf(const char *fmt, ...)
{
    char buf[96];
    va_list args;
    va_start(args, fmt);
    vsnprintf(buf, sizeof(buf), fmt, args);
    va_end(args);
    Console_Write(buf);
}

bool Console_ReadLine(char *buf, size_t size)
{
    if (!rxReady && rxLen > 0) {
        NVIC_DisableIRQ(USART3_IRQn);  // Don't let a character land between the check and ending the line
        if (rxLen > 0 && (HAL_GetTick() - rxLastMs) >= kLineIdleMs) {
            rxLine[rxLen] = '\0';
            rxReady = true;
        }
        NVIC_EnableIRQ(USART3_IRQn);
    }
    if (!rxReady) {
        return false;
    }

    __asm volatile ("" ::: "memory");  // Read the line the interrupt just finished writing
    size_t i = 0;
    for (; i + 1 < size && rxLine[i] != '\0'; i++) {
        buf[i] = rxLine[i];
    }
    if (size > 0) {
        buf[i] = '\0';
    }

    rxLen = 0;  // Reset the length before rxReady, so the interrupt starts the next line from the beginning
    rxReady = false;

    // The hardware's own command, not the app's: reset into ST's bootloader, to be flashed over this port
    if (strcmp(buf, "bootloader") == 0) {
        Console_Write("ok\n");
        while (!(USART3->ISR & USART_ISR_TC)) {}  // Out before the reset
        Bootloader_Request();
    }
    return true;
}

// Collects one line of input; Console_ReadLine hands it to the main loop
extern "C" void USART3_IRQHandler(void)
{
    uint32_t isr = USART3->ISR;
    if (isr & (USART_ISR_ORE | USART_ISR_FE | USART_ISR_NE)) {
        USART3->ICR = USART_ICR_ORECF | USART_ICR_FECF | USART_ICR_NECF;
    }
    // Empty the FIFO: everything that arrived while a higher-priority interrupt ran
    for (; isr & USART_ISR_RXNE_RXFNE; isr = USART3->ISR) {
        char c = (char) USART3->RDR;
        if (rxReady) {
            continue;  // Previous line not collected yet, drop input
        }
        if (c == '\r' || c == '\n') {
            if (rxLen > 0) {
                rxLine[rxLen] = '\0';
                rxReady = true;
            }
        } else if (rxLen < sizeof(rxLine) - 1) {
            uint8_t len = rxLen;
            rxLine[len] = c;
            rxLen = len + 1;
            rxLastMs = HAL_GetTick();
        }
    }
}
