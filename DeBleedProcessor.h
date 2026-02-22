#ifndef DEBLEED_PROCESSOR_H
#define DEBLEED_PROCESSOR_H

#include <vector>
#include <string>
#include <memory>
#include <cmath>
#include <algorithm>

enum class DrumType {
    SNARE,
    KICK,
    TOMS
};

struct AudioBuffer {
    std::vector<std::vector<float>> channels;
    int sampleRate;
    int numSamples;
    int numChannels;
    
    AudioBuffer() : sampleRate(44100), numSamples(0), numChannels(0) {}
    
    void resize(int channels, int samples) {
        numChannels = channels;
        numSamples = samples;
        this->channels.resize(channels);
        for (auto& ch : this->channels) {
            ch.resize(samples, 0.0f);
        }
    }
};

struct DeBleedParameters {
    DrumType drumType = DrumType::SNARE;
    bool enableDynamicDebleed = true;
    bool enableAIAssistDebleed = false;
    bool useExternalDemucsAI = false;
    std::string demucsModel = "htdemucs";
    float aiAssistStrength = 0.55f;  // 0.0 to 1.0
    bool enableAdaptiveFloorDebleed = false;
    float adaptiveFloorStrength = 0.45f; // 0.0 to 1.0
    float debleedAmount = 0.5f;      // 0.0 to 1.0
    float rangeDB = -60.0f;          // -80.0 to 0.0
    float release = 0.1f;            // 0.0 to 1.0 (mapped to ms)
    float hold = 0.0f;               // 0.0 to 1.0 (mapped to ms)
    float threshold = -20.0f;        // -60.0 to 0.0 dB
    float lookahead = 0.0f;          // 0.0 to 1.0 (mapped to ms)
    bool ghostMode = false;
    float ghostThreshold = -40.0f;   // Threshold for ghost notes (quieter hits)
    bool bypass = false;
    
    // Spectral filtering
    bool suppressCymbals = false;    // High-pass filter to remove cymbals
    bool suppressKick = false;       // Low-pass filter to remove kick
    float cymbalCutoff = 7000.0f;    // Hz
    float kickCutoff = 150.0f;       // Hz
    
    // Reference track usage
    bool useKickReference = false;
    bool useOverheadReference = false;
    float kickSubtractionAmount = 0.8f;     // 0.0 to 1.0
    float overheadSubtractionAmount = 0.8f; // 0.0 to 1.0
    
    // Auto-calculated parameters
    bool autoCalculated = false;
};

class EnvelopeFollower {
private:
    float envelope;
    float attackCoeff;
    float releaseCoeff;
    
public:
    EnvelopeFollower() : envelope(0.0f), attackCoeff(0.999f), releaseCoeff(0.9f) {}
    
    void setSampleRate(float sampleRate) {
        setAttackTime(0.001f, sampleRate);  // 1ms attack
        setReleaseTime(100.0f, sampleRate); // 100ms release
    }
    
    void setAttackTime(float timeMs, float sampleRate) {
        attackCoeff = std::exp(-1.0f / (timeMs * 0.001f * sampleRate));
    }
    
    void setReleaseTime(float timeMs, float sampleRate) {
        releaseCoeff = std::exp(-1.0f / (timeMs * 0.001f * sampleRate));
    }
    
    float process(float input) {
        float inputAbs = std::abs(input);
        if (inputAbs > envelope) {
            envelope = attackCoeff * envelope + (1.0f - attackCoeff) * inputAbs;
        } else {
            envelope = releaseCoeff * envelope + (1.0f - releaseCoeff) * inputAbs;
        }
        return envelope;
    }
    
    void reset() {
        envelope = 0.0f;
    }
};

class TransientDetector {
private:
    std::vector<float> shortTermEnergy;
    std::vector<float> longTermEnergy;
    int windowSize;
    
public:
    TransientDetector() : windowSize(512) {}
    
    std::vector<float> detectTransients(const std::vector<float>& audio, float sampleRate) {
        std::vector<float> transientStrength(audio.size(), 0.0f);
        
        // Calculate short and long-term energy
        for (size_t i = 0; i < audio.size(); ++i) {
            float shortEnergy = 0.0f;
            float longEnergy = 0.0f;
            
            // Short-term window (5ms)
            int shortWindow = static_cast<int>(sampleRate * 0.005f);
            for (int j = 0; j < shortWindow && i >= static_cast<size_t>(j); ++j) {
                float sample = audio[i - j];
                shortEnergy += sample * sample;
            }
            
            // Long-term window (50ms)
            int longWindow = static_cast<int>(sampleRate * 0.05f);
            for (int j = 0; j < longWindow && i >= static_cast<size_t>(j); ++j) {
                float sample = audio[i - j];
                longEnergy += sample * sample;
            }
            
            shortEnergy /= shortWindow;
            longEnergy /= longWindow;
            
            // Transient strength is the ratio
            if (longEnergy > 0.0001f) {
                transientStrength[i] = shortEnergy / longEnergy;
            }
        }
        
        return transientStrength;
    }
};

class DeBleedProcessor {
private:
    AudioBuffer inputBuffer;
    AudioBuffer outputBuffer;
    AudioBuffer kickReferenceBuffer;
    AudioBuffer overheadReferenceBuffer;
    DeBleedParameters params;
    std::string loadedFilePath;
    
    EnvelopeFollower envelopeFollower;
    TransientDetector transientDetector;
    
    std::vector<int> transientPositions;
    std::vector<float> gainReduction;
    
    int holdCounter;
    float currentGain;
    
public:
    DeBleedProcessor() : holdCounter(0), currentGain(1.0f) {}
    
    void setParameters(const DeBleedParameters& newParams) {
        params = newParams;
    }
    
    DeBleedParameters& getParameters() {
        return params;
    }
    
    const DeBleedParameters& getParameters() const {
        return params;
    }
    
    void loadAudioFile(const std::string& filename);
    void saveAudioFile(const std::string& filename);
    void loadKickReference(const std::string& filename);
    void loadOverheadReference(const std::string& filename);
    bool hasKickReference() const { return kickReferenceBuffer.numSamples > 0; }
    bool hasOverheadReference() const { return overheadReferenceBuffer.numSamples > 0; }
    
    void analyzeAudio();
    void processAudio();
    
    AudioBuffer& getInputBuffer() { return inputBuffer; }
    AudioBuffer& getOutputBuffer() { return outputBuffer; }
    const AudioBuffer& getInputBuffer() const { return inputBuffer; }
    const AudioBuffer& getOutputBuffer() const { return outputBuffer; }
    
private:
    float dBToLinear(float dB) {
        return std::pow(10.0f, dB / 20.0f);
    }
    
    float linearTodB(float linear) {
        return 20.0f * std::log10(std::max(linear, 0.00001f));
    }
    
    float computeGain(float inputLevel, float threshold, float ratio, float range);
    bool applyExternalDemucsDebleed(AudioBuffer& buffer);
    void applyAIAssistedDebleed(AudioBuffer& buffer);
    void applyAdaptiveFloorDebleed(AudioBuffer& buffer);
    void applySpectralFiltering(AudioBuffer& buffer);
    void applyReferenceSubtraction(AudioBuffer& target, const AudioBuffer& reference, float amount, const std::string& label = "Reference");
    void detectDrumHits();
};

#endif // DEBLEED_PROCESSOR_H
