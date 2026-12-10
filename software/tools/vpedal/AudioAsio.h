// ASIO (Windows only): see AudioAsio.cpp. Used by AudioMiniaudio.cpp when the options name an ASIO driver.
#pragma once

#include "Audio.h"

#ifdef _WIN32
void Asio_List();                        // "asio <index> <name>" per installed driver
bool Asio_Open(const AudioOptions &o);   // o.asio, o.channel, o.measure; prints "audio ASIO ..."
void Asio_Close();
bool Asio_Running();
bool Asio_Stats(AudioStats *s);
bool Asio_Measured(float *ms, uint32_t *count, uint32_t *missed);
#endif
