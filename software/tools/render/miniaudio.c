// miniaudio's implementation, with only the decoders (MP3, FLAC, WAV) compiled in: the render tool reads
// MP3 and FLAC files with it. No device I/O, encoding or playback engine.
#define MA_NO_DEVICE_IO
#define MA_NO_ENCODING
#define MA_NO_GENERATION
#define MA_NO_RESOURCE_MANAGER
#define MA_NO_NODE_GRAPH
#define MA_NO_ENGINE
#define MINIAUDIO_IMPLEMENTATION
#include "miniaudio.h"
