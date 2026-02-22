#ifndef WAV_FILE_H
#define WAV_FILE_H

#include "DeBleedProcessor.h"
#include <string>
#include <fstream>
#include <vector>
#include <cstring>
#include <cstdint>

struct WavHeader {
    char riff[4];           // "RIFF"
    uint32_t fileSize;      // File size - 8
    char wave[4];           // "WAVE"
    char fmt[4];            // "fmt "
    uint32_t fmtSize;       // Size of fmt chunk
    uint16_t audioFormat;   // Audio format (1 = PCM)
    uint16_t numChannels;   // Number of channels
    uint32_t sampleRate;    // Sample rate
    uint32_t byteRate;      // Byte rate
    uint16_t blockAlign;    // Block align
    uint16_t bitsPerSample; // Bits per sample
    char data[4];           // "data"
    uint32_t dataSize;      // Data size
};

class WavFile {
private:
    AudioBuffer audioBuffer;
    
public:
    bool load(const std::string& filename);
    bool save(const std::string& filename);
    
    AudioBuffer& getAudioBuffer() { return audioBuffer; }
    const AudioBuffer& getAudioBuffer() const { return audioBuffer; }
    void setAudioBuffer(const AudioBuffer& buffer) { audioBuffer = buffer; }
    
private:
    int16_t floatToInt16(float sample);
    float int16ToFloat(int16_t sample);
    float int24ToFloat(const uint8_t* bytes);
    float float32ToFloat(float sample);
};

#endif // WAV_FILE_H
