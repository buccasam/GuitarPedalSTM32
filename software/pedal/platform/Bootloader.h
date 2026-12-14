// Flashing over the console's serial port, with nothing but a browser: ST's ROM bootloader.
//
// The console command `bootloader` resets the chip into the bootloader in system memory, which then listens on
// the same USART3 (PB10/PB11, the ST-LINK's virtual COM port) for ST's USART protocol (AN3155: 115200 baud,
// 8 data bits, even parity). The web app's Flash button speaks it (tools/web/js/stm32boot.js): it erases,
// writes, verifies and starts the new firmware. STM32CubeProgrammer can too (UART, the ST-LINK's COM port).
//
// The request crosses the reset in a backup register, and the jump happens at the very start of main(),
// before clocks, caches or peripherals are set up: the state the bootloader expects. A bootloader that isn't
// there (another chip) leaves the program starting as usual.
#pragma once

// Very first thing in main(): jumps to the bootloader if it was asked for; else sets the vector table to this
// program's (after the bootloader's Go command it would still be the bootloader's) and returns.
void Bootloader_Boot();

// Resets the chip into the bootloader. Doesn't return.
void Bootloader_Request();
