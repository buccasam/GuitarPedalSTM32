#include "Wav.h"

#include <cstdint>
#include <cstring>
#include <fstream>

namespace {

uint32_t U32(const uint8_t *p) { return p[0] | (p[1] << 8) | (p[2] << 16) | ((uint32_t) p[3] << 24); }
uint16_t U16(const uint8_t *p) { return (uint16_t) (p[0] | (p[1] << 8)); }

void PutU32(std::vector<uint8_t> &b, uint32_t v) { for (int i = 0; i < 4; i++) b.push_back((uint8_t) (v >> (8 * i))); }
void PutU16(std::vector<uint8_t> &b, uint16_t v) { b.push_back((uint8_t) v); b.push_back((uint8_t) (v >> 8)); }

}  // namespace

bool ReadWav(const std::string &path, Audio &audio, std::string &error)
{
    std::ifstream f(path, std::ios::binary);
    if (!f) { error = "can't open " + path; return false; }
    std::vector<uint8_t> d((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
    if (d.size() < 12 || memcmp(d.data(), "RIFF", 4) != 0 || memcmp(d.data() + 8, "WAVE", 4) != 0) {
        error = path + " is not a WAV file";
        return false;
    }

    uint16_t format = 0, channels = 0, bits = 0;
    uint32_t rate = 0;
    const uint8_t *data = nullptr;
    size_t dataSize = 0;
    for (size_t pos = 12; pos + 8 <= d.size();) {
        uint32_t size = U32(&d[pos + 4]);
        const uint8_t *body = &d[pos + 8];
        size_t avail = d.size() - (pos + 8);
        if (memcmp(&d[pos], "fmt ", 4) == 0 && size >= 16 && avail >= 16) {
            format = U16(body);
            channels = U16(body + 2);
            rate = U32(body + 4);
            bits = U16(body + 14);
            if (format == 0xFFFE && size >= 26) format = U16(body + 24);  // WAVE_FORMAT_EXTENSIBLE: real format
        } else if (memcmp(&d[pos], "data", 4) == 0) {
            data = body;
            dataSize = size < avail ? size : avail;
        }
        pos += 8 + size + (size & 1);
    }
    if (!data || channels == 0) { error = path + ": no audio data"; return false; }

    bool isFloat = (format == 3 && bits == 32);
    bool isPcm = (format == 1 && (bits == 16 || bits == 24 || bits == 32));
    if (!isFloat && !isPcm) { error = path + ": only 16/24/32-bit PCM or 32-bit float WAV is supported"; return false; }

    size_t frameBytes = (size_t) channels * bits / 8;
    size_t frames = dataSize / frameBytes;
    audio.sampleRate = (float) rate;
    audio.samples.resize(frames);
    for (size_t i = 0; i < frames; i++) {
        const uint8_t *s = data + i * frameBytes;  // First channel
        float v;
        if (isFloat) {
            memcpy(&v, s, 4);
        } else if (bits == 16) {
            v = (float) (int16_t) U16(s) / 32768.0f;
        } else if (bits == 24) {
            int32_t x = (int32_t) ((uint32_t) s[0] << 8 | (uint32_t) s[1] << 16 | (uint32_t) s[2] << 24) >> 8;
            v = (float) x / 8388608.0f;
        } else {
            v = (float) ((double) (int32_t) U32(s) / 2147483648.0);
        }
        audio.samples[i] = v;
    }
    return true;
}

bool WriteWav(const std::string &path, const Audio &audio, std::string &error)
{
    uint32_t rate = (uint32_t) audio.sampleRate;
    uint32_t dataSize = (uint32_t) audio.samples.size() * 3;
    std::vector<uint8_t> b;
    b.insert(b.end(), {'R', 'I', 'F', 'F'});
    PutU32(b, 36 + dataSize);
    b.insert(b.end(), {'W', 'A', 'V', 'E', 'f', 'm', 't', ' '});
    PutU32(b, 16);
    PutU16(b, 1);         // PCM
    PutU16(b, 1);         // Mono
    PutU32(b, rate);
    PutU32(b, rate * 3);  // Bytes per second
    PutU16(b, 3);         // Bytes per frame
    PutU16(b, 24);
    b.insert(b.end(), {'d', 'a', 't', 'a'});
    PutU32(b, dataSize);
    for (float v : audio.samples) {
        if (v > 1.0f) v = 1.0f;
        if (v < -1.0f) v = -1.0f;
        int32_t x = (int32_t) (v * 8388607.0f);
        b.push_back((uint8_t) x);
        b.push_back((uint8_t) (x >> 8));
        b.push_back((uint8_t) (x >> 16));
    }

    std::ofstream f(path, std::ios::binary);
    if (!f) { error = "can't write " + path; return false; }
    f.write((const char *) b.data(), (std::streamsize) b.size());
    return true;
}
