// Text console on USART3: PB10 TX / PB11 RX, 115200 8N1, the ST-LINK V3 virtual COM port
// (/dev/ttyACM0 on Linux, COMx on Windows).
//
// Register-level, because the HAL UART driver isn't part of this project. Sending blocks until each
// character is out. Receiving collects one line at a time in the USART3 interrupt, through the
// 16-character hardware FIFO (so characters survive the audio interrupt); the main loop picks it
// up with Console_ReadLine.
//
// Doesn't: parse commands (that's the app's job), or buffer more than one line: characters arriving before
// the main loop has collected the current line are dropped.
#pragma once

#include <cstddef>

void Console_Init();

// Sends s, turning each '\n' into "\r\n". Blocking: main loop only, never from the audio interrupt.
void Console_Write(const char *s);
void Console_Printf(const char *fmt, ...) __attribute__((format(printf, 1, 2)));

// If a whole line has arrived, copies it into buf (NUL-terminated, truncated to size) and returns true.
// A line ends at '\r' or '\n', or 100 ms after its last character (for terminals that send no line ending).
// The line "bootloader" never gets here: it answers "ok" and resets into ST's bootloader (platform/Bootloader.h).
bool Console_ReadLine(char *buf, size_t size);
