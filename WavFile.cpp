#include "WavFile.h"
#include <iostream>
#include <algorithm>

int16_t WavFile::floatToInt16(float sample) {
    sample = std::max(-1.0f, std::min(1.0f, sample));
    return static_cast<int16_t>(sample * 32767.0f);
}

float WavFile::int16ToFloat(int16_t sample) {
    return static_cast<float>(sample) / 32768.0f;
}

bool WavFile::load(const std::string& filename) {
    std::ifstream file(filename, std::ios::binary);
    if (!file.is_open()) {
        std::cerr << "Failed to open file: " << filename << std::endl;
        return false;
    }
    
    // Read RIFF header
    char riff[4];
    uint32_t fileSize;
    char wave[4];
    
    file.read(riff, 4);
    file.read(reinterpret_cast<char*>(&fileSize), 4);
    file.read(wave, 4);
    
    // Verify RIFF and WAVE
    if (std::strncmp(riff, "RIFF", 4) != 0 || 
        std::strncmp(wave, "WAVE", 4) != 0) {
        std::cerr << "Not a valid WAV file" << std::endl;
        return false;
    }
    
    // Initialize format variables
    uint16_t audioFormat = 0;
    uint16_t numChannels = 0;
    uint32_t sampleRate = 0;
    uint16_t bitsPerSample = 0;
    uint32_t dataSize = 0;
    bool foundFmt = false;
    bool foundData = false;
    
    // Find and read fmt and data chunks
    char chunkId[4];
    uint32_t chunkSize;
    
    while (file.read(chunkId, 4)) {
        file.read(reinterpret_cast<char*>(&chunkSize), 4);
        
        if (std::strncmp(chunkId, "fmt ", 4) == 0) {
            // Read format chunk
            file.read(reinterpret_cast<char*>(&audioFormat), 2);
            file.read(reinterpret_cast<char*>(&numChannels), 2);
            file.read(reinterpret_cast<char*>(&sampleRate), 4);
            uint32_t byteRate;
            uint16_t blockAlign;
            file.read(reinterpret_cast<char*>(&byteRate), 4);
            file.read(reinterpret_cast<char*>(&blockAlign), 2);
            file.read(reinterpret_cast<char*>(&bitsPerSample), 2);
            
            // Skip any extra format bytes
            if (chunkSize > 16) {
                file.seekg(chunkSize - 16, std::ios::cur);
            }
            
            foundFmt = true;
        }
        else if (std::strncmp(chunkId, "data", 4) == 0) {
            dataSize = chunkSize;
            foundData = true;
            break;  // Data chunk found, stop here
        }
        else {
            // Skip unknown chunks
            file.seekg(chunkSize, std::ios::cur);
        }
    }
    
    if (!foundFmt || !foundData) {
        std::cerr << "Invalid WAV file: missing fmt or data chunk" << std::endl;
        return false;
    }
    
    // Support PCM (16/24-bit) and float (32-bit)
    if ((audioFormat != 1 && audioFormat != 3) || 
        (bitsPerSample != 16 && bitsPerSample != 24 && bitsPerSample != 32)) {
        std::cerr << "Unsupported format. Supported: 16/24-bit PCM, 32-bit Float" << std::endl;
        std::cerr << "Your file: Format=" << audioFormat << ", BitsPerSample=" << bitsPerSample << std::endl;
        return false;
    }
    
    // Calculate bytes per sample
    int bytesPerSample = bitsPerSample / 8;
    int numSamples = dataSize / (numChannels * bytesPerSample);
    
    // Resize audio buffer
    audioBuffer.resize(numChannels, numSamples);
    audioBuffer.sampleRate = sampleRate;
    
    // Read audio data as bytes
    std::vector<uint8_t> rawData(dataSize);
    file.read(reinterpret_cast<char*>(rawData.data()), dataSize);
    
    // De-interleave and convert to float based on format
    for (int sample = 0; sample < numSamples; ++sample) {
        for (int ch = 0; ch < numChannels; ++ch) {
            int byteOffset = (sample * numChannels + ch) * bytesPerSample;
            
            if (audioFormat == 1 && bitsPerSample == 16) {
                // 16-bit PCM
                int16_t intSample = *reinterpret_cast<int16_t*>(&rawData[byteOffset]);
                audioBuffer.channels[ch][sample] = int16ToFloat(intSample);
            } else if (audioFormat == 1 && bitsPerSample == 24) {
                // 24-bit PCM
                audioBuffer.channels[ch][sample] = int24ToFloat(&rawData[byteOffset]);
            } else if (audioFormat == 3 && bitsPerSample == 32) {
                // 32-bit Float
                float floatSample = *reinterpret_cast<float*>(&rawData[byteOffset]);
                audioBuffer.channels[ch][sample] = float32ToFloat(floatSample);
            }
        }
    }
    
    file.close();
    return true;
}

bool WavFile::save(const std::string& filename) {
    std::ofstream file(filename, std::ios::binary);
    if (!file.is_open()) {
        std::cerr << "Failed to create file: " << filename << std::endl;
        return false;
    }
    
    // Prepare header
    WavHeader header;
    std::memcpy(header.riff, "RIFF", 4);
    std::memcpy(header.wave, "WAVE", 4);
    std::memcpy(header.fmt, "fmt ", 4);
    std::memcpy(header.data, "data", 4);
    
    header.fmtSize = 16;
    header.audioFormat = 1; // PCM
    header.numChannels = audioBuffer.numChannels;
    header.sampleRate = audioBuffer.sampleRate;
    header.bitsPerSample = 16;
    header.blockAlign = header.numChannels * header.bitsPerSample / 8;
    header.byteRate = header.sampleRate * header.blockAlign;
    header.dataSize = audioBuffer.numSamples * header.blockAlign;
    header.fileSize = 36 + header.dataSize;
    
    // Write header
    file.write(reinterpret_cast<const char*>(&header), sizeof(WavHeader));
    
    // Interleave and convert to int16
    std::vector<int16_t> interleavedData;
    interleavedData.reserve(audioBuffer.numSamples * audioBuffer.numChannels);
    
    for (int sample = 0; sample < audioBuffer.numSamples; ++sample) {
        for (int ch = 0; ch < audioBuffer.numChannels; ++ch) {
            int16_t intSample = floatToInt16(audioBuffer.channels[ch][sample]);
            interleavedData.push_back(intSample);
        }
    }
    
    // Write audio data
    file.write(reinterpret_cast<const char*>(interleavedData.data()), 
               interleavedData.size() * sizeof(int16_t));
    
    file.close();
    return true;
}

float WavFile::int24ToFloat(const uint8_t* bytes) {
    // 24-bit is stored as 3 bytes, little-endian
    int32_t value = (bytes[2] << 16) | (bytes[1] << 8) | bytes[0];
    // Sign extend if negative (bit 23 is set)
    if (value & 0x800000) {
        value |= 0xFF000000;
    }
    // Normalize to -1.0 to 1.0
    return static_cast<float>(value) / 8388608.0f; // 2^23
}

float WavFile::float32ToFloat(float sample) {
    // Already float, just clamp to valid range
    return std::max(-1.0f, std::min(1.0f, sample));
}
