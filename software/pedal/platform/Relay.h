// The true-bypass relay, with the output muted around each switch to hide the click.
//
// Relay_Set mutes the output and switches the relay; Relay_Update unmutes it 40 ms later.
#pragma once

#include <cstdint>

void Relay_Init();                        // Relay off (bypassed), no mute
void Relay_Set(bool on, uint32_t nowMs);  // on = audio goes through the codec
void Relay_Update(uint32_t nowMs);        // Call often from the main loop
