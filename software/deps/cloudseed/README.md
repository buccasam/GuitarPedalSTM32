# CloudSeedCore

The CloudSeed reverb's engine, from [GhostNoteAudio/CloudSeedCore](https://github.com/GhostNoteAudio/CloudSeedCore) at commit
`deb21ded9eb7dad9b3ff94ce1ba96a963716594e`, without its example plugin, and with `std::sinf`, `std::sqrtf` and `std::expf` written
without `std::` (GCC before 14, such as Ubuntu 24.04's, does not have them there). MIT license. Used by `pedal/effects/cloudseed`.
