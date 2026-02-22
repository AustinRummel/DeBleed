#include "DeBleedProcessor.h"
#include "WavFile.h"
#include <iostream>
#include <algorithm>
#include <cmath>
#include <numeric>
#include <filesystem>
#include <fstream>
#include <cstdlib>

void DeBleedProcessor::loadAudioFile(const std::string& filename) {
    std::cout << "Loading audio file: " << filename << std::endl;
    
    WavFile wavFile;
    if (!wavFile.load(filename)) {
        throw std::runtime_error("Failed to load WAV file");
    }
    
    inputBuffer = wavFile.getAudioBuffer();
    outputBuffer = inputBuffer; // Copy input to output initially
    loadedFilePath = filename;
    
    // Initialize envelope follower
    envelopeFollower.setSampleRate(static_cast<float>(inputBuffer.sampleRate));
    
    std::cout << "Loaded: " << inputBuffer.numChannels << " channels, " 
              << inputBuffer.numSamples << " samples, " 
              << inputBuffer.sampleRate << " Hz" << std::endl;
}

void DeBleedProcessor::saveAudioFile(const std::string& filename) {
    std::cout << "Saving audio file: " << filename << std::endl;
    
    WavFile wavFile;
    wavFile.setAudioBuffer(outputBuffer);
    
    if (!wavFile.save(filename)) {
        throw std::runtime_error("Failed to save WAV file");
    }
    
    std::cout << "File saved successfully" << std::endl;
}

void DeBleedProcessor::loadKickReference(const std::string& filename) {
    std::cout << "Loading kick reference: " << filename << std::endl;
    
    WavFile wavFile;
    if (!wavFile.load(filename)) {
        throw std::runtime_error("Failed to load kick reference file");
    }
    
    kickReferenceBuffer = wavFile.getAudioBuffer();
    std::cout << "Kick reference loaded: " << kickReferenceBuffer.numSamples << " samples" << std::endl;
}

void DeBleedProcessor::loadOverheadReference(const std::string& filename) {
    std::cout << "Loading overhead reference: " << filename << std::endl;
    
    WavFile wavFile;
    if (!wavFile.load(filename)) {
        throw std::runtime_error("Failed to load overhead reference file");
    }
    
    overheadReferenceBuffer = wavFile.getAudioBuffer();
    std::cout << "Overhead reference loaded: " << overheadReferenceBuffer.numSamples << " samples" << std::endl;
}

void DeBleedProcessor::analyzeAudio() {
    if (inputBuffer.numSamples == 0) {
        std::cout << "No audio to analyze" << std::endl;
        return;
    }
    
    std::cout << "Analyzing audio for " << 
        (params.drumType == DrumType::SNARE ? "Snare" :
         params.drumType == DrumType::KICK ? "Kick" : "Toms") << std::endl;
    
    // Analyze the first channel for simplicity
    const auto& channel = inputBuffer.channels[0];
    
    // Detect transients
    auto transients = transientDetector.detectTransients(channel, 
                                                         static_cast<float>(inputBuffer.sampleRate));
    
    // Find peaks in transient strength
    float maxTransient = *std::max_element(transients.begin(), transients.end());
    float transientThreshold = maxTransient * 0.3f;
    
    transientPositions.clear();
    for (size_t i = 100; i < transients.size() - 100; ++i) {
        if (transients[i] > transientThreshold &&
            transients[i] > transients[i-1] &&
            transients[i] > transients[i+1]) {
            transientPositions.push_back(static_cast<int>(i));
        }
    }
    
    std::cout << "Found " << transientPositions.size() << " drum hits" << std::endl;
    
    // Calculate optimal threshold based on signal level
    float sumSquares = 0.0f;
    for (const auto& sample : channel) {
        sumSquares += sample * sample;
    }
    float rms = std::sqrt(sumSquares / channel.size());
    float rmsDB = linearTodB(rms);
    
    // Detect ghost note threshold by analyzing signal distribution
    std::vector<float> absSamples;
    for (const auto& sample : channel) {
        absSamples.push_back(std::abs(sample));
    }
    std::sort(absSamples.begin(), absSamples.end(), std::greater<float>());
    
    // Ghost level is around the 10th percentile (quieter hits)
    float ghostLevel = absSamples[static_cast<size_t>(absSamples.size() * 0.10)];
    float ghostDB = linearTodB(ghostLevel);
    
    // Auto-calculate parameters based on drum type
    switch (params.drumType) {
        case DrumType::SNARE:
            params.threshold = rmsDB + 6.0f;  // Higher threshold for snare
            params.release = 0.15f;            // Fast release
            params.hold = 0.05f;               // Short hold
            params.rangeDB = -50.0f;
            params.ghostThreshold = std::max(ghostDB, rmsDB - 10.0f);
            break;
        case DrumType::KICK:
            params.threshold = rmsDB + 3.0f;   // Lower threshold for kick
            params.release = 0.3f;             // Slower release
            params.hold = 0.1f;                // Longer hold
            params.rangeDB = -45.0f;
            params.ghostThreshold = std::max(ghostDB, rmsDB - 12.0f);
            break;
        case DrumType::TOMS:
            params.threshold = rmsDB + 4.0f;
            params.release = 0.25f;
            params.hold = 0.08f;
            params.rangeDB = -48.0f;
            params.ghostThreshold = std::max(ghostDB, rmsDB - 15.0f);
            break;
    }
    
    params.autoCalculated = true;
    
    std::cout << "Auto-calculated parameters:" << std::endl;
    std::cout << "  Threshold: " << params.threshold << " dB" << std::endl;
    std::cout << "  Ghost Note Threshold: " << params.ghostThreshold << " dB" << std::endl;
    std::cout << "  Release: " << params.release << std::endl;
    std::cout << "  Hold: " << params.hold << std::endl;
    std::cout << "  Range: " << params.rangeDB << " dB" << std::endl;
}

float DeBleedProcessor::computeGain(float inputLevel, float threshold, float ratio, float range) {
    float thresholdLinear = dBToLinear(threshold);
    float rangeLinear = dBToLinear(range);
    
    if (inputLevel < thresholdLinear) {
        // Below threshold - apply gain reduction
        float reductionAmount = (thresholdLinear - inputLevel) / thresholdLinear;
        reductionAmount = std::min(reductionAmount, 1.0f);
        
        // Apply debleed amount as ratio
        float targetGain = 1.0f - (reductionAmount * params.debleedAmount);
        targetGain = std::max(targetGain, rangeLinear);
        
        return targetGain;
    }
    
    return 1.0f; // Above threshold - no reduction
}

void DeBleedProcessor::processAudio() {
    if (inputBuffer.numSamples == 0) {
        std::cout << "No audio to process" << std::endl;
        return;
    }
    
    if (params.bypass) {
        outputBuffer = inputBuffer;
        std::cout << "Processing bypassed" << std::endl;
        return;
    }
    
    std::cout << "Processing audio..." << std::endl;
    
    // Convert parameters to usable values
    float releaseTimeMs = params.release * 500.0f; // 0 to 500ms
    float holdTimeMs = params.hold * 200.0f;       // 0 to 200ms
    float lookaheadMs = params.lookahead * 20.0f;  // 0 to 20ms
    
    envelopeFollower.setReleaseTime(releaseTimeMs, static_cast<float>(inputBuffer.sampleRate));
    
    int holdSamples = static_cast<int>(holdTimeMs * 0.001f * inputBuffer.sampleRate);
    int lookaheadSamples = static_cast<int>(lookaheadMs * 0.001f * inputBuffer.sampleRate);
    
    // Pre-compute envelope with lookahead
    std::vector<float> envelopeLookahead;
    
    // Process each channel
    for (int ch = 0; ch < inputBuffer.numChannels; ++ch) {
        const auto& inputCh = inputBuffer.channels[ch];
        auto& outputCh = outputBuffer.channels[ch];
        
        envelopeFollower.reset();
        holdCounter = 0;
        currentGain = 1.0f;
        
        gainReduction.resize(inputCh.size());
        envelopeLookahead.resize(inputCh.size());
        
        // First pass: compute envelope with lookahead
        for (size_t i = 0; i < inputCh.size(); ++i) {
            int lookaheadIdx = std::min(i + lookaheadSamples, inputCh.size() - 1);
            envelopeLookahead[i] = envelopeFollower.process(inputCh[lookaheadIdx]);
        }
        
        // Second pass: apply gain with computed envelope
        envelopeFollower.reset();
        for (size_t i = 0; i < inputCh.size(); ++i) {
            // Use lookahead envelope
            float envelope = envelopeLookahead[i];
            
            // Compute target gain
            float targetGain = params.enableDynamicDebleed
                ? computeGain(envelope, params.threshold, params.debleedAmount, params.rangeDB)
                : 1.0f;
            
            // Hold logic
            if (params.enableDynamicDebleed) {
                if (targetGain < currentGain) {
                    currentGain = targetGain;
                    holdCounter = holdSamples;
                } else if (holdCounter > 0) {
                    --holdCounter;
                    // Keep current gain during hold
                } else {
                    // Smooth gain increase
                    float alpha = 0.001f; // Smoothing factor
                    currentGain = alpha * targetGain + (1.0f - alpha) * currentGain;
                }
            } else {
                currentGain = 1.0f;
            }
            
            gainReduction[i] = currentGain;
            
            // Ghost mode: allow quiet snare hits (ghost notes) to pass through
            float finalGain = currentGain;
            if (params.ghostMode) {
                float envelopeDB = linearTodB(envelope);
                // If signal is between ghost threshold and main threshold, preserve it
                if (envelopeDB > params.ghostThreshold && envelopeDB < params.threshold) {
                    finalGain = 1.0f; // Let ghost notes through
                }
            }
            
            // Apply gain
            outputCh[i] = inputCh[i] * finalGain;
        }
    }
    
    // Apply spectral filtering if enabled
    if (params.enableAdaptiveFloorDebleed) {
        std::cout << "Applying adaptive floor debleed..." << std::endl;
        applyAdaptiveFloorDebleed(outputBuffer);
    }

    applySpectralFiltering(outputBuffer);
    
    // Apply reference-based subtraction if available
    if (params.useKickReference && hasKickReference()) {
        std::cout << "Applying kick reference subtraction..." << std::endl;
        applyReferenceSubtraction(outputBuffer, kickReferenceBuffer, params.kickSubtractionAmount, "Kick");
    }
    
    if (params.useOverheadReference && hasOverheadReference()) {
        std::cout << "Applying overhead reference subtraction..." << std::endl;
        applyReferenceSubtraction(outputBuffer, overheadReferenceBuffer, params.overheadSubtractionAmount, "Overhead");
    }

    if (params.enableAIAssistDebleed) {
        bool usedExternal = false;
        if (params.useExternalDemucsAI) {
            usedExternal = applyExternalDemucsDebleed(outputBuffer);
        }
        if (!usedExternal) {
            std::cout << "Applying AI-assisted debleed mask..." << std::endl;
            applyAIAssistedDebleed(outputBuffer);
        }
    }
    
    std::cout << "\n========================================" << std::endl;
    std::cout << "Processing Complete!" << std::endl;
    std::cout << "========================================" << std::endl;
    std::cout << "Your audio has been processed with:" << std::endl;
    std::cout << "  - Threshold: " << params.threshold << " dB" << std::endl;
    std::cout << "  - Debleed Amount: " << (params.debleedAmount * 100.0f) << "%" << std::endl;
    if (params.ghostMode) {
        std::cout << "  - Ghost Mode: ON (preserving quiet hits)" << std::endl;
    }
    if (params.suppressCymbals) {
        std::cout << "  - Cymbal Suppression: ON" << std::endl;
    }
    if (params.suppressKick) {
        std::cout << "  - Kick Suppression: ON" << std::endl;
    }
    if (params.useKickReference) {
        std::cout << "  - Kick Reference Subtraction: ON" << std::endl;
    }
    if (params.useOverheadReference) {
        std::cout << "  - Overhead Reference Subtraction: ON" << std::endl;
    }
    if (params.enableAdaptiveFloorDebleed) {
        std::cout << "  - Adaptive Floor Debleed: ON" << std::endl;
    }
    if (params.enableAIAssistDebleed) {
        std::cout << "  - AI-Assisted Debleed: ON (strength " << (params.aiAssistStrength * 100.0f) << "%)";
        if (params.useExternalDemucsAI) {
            std::cout << " [External Demucs preferred]";
        }
        std::cout << std::endl;
    }
    std::cout << "\nReady to export! Select option 7." << std::endl;
    std::cout << "========================================\n" << std::endl;
}

bool DeBleedProcessor::applyExternalDemucsDebleed(AudioBuffer& buffer) {
    namespace fs = std::filesystem;

    if (loadedFilePath.empty()) {
        std::cout << "External Demucs AI skipped: no source file path available." << std::endl;
        return false;
    }

    const float strength = std::clamp(params.aiAssistStrength, 0.0f, 1.0f);
    if (strength <= 0.0f) {
        return false;
    }

    const fs::path inputPath(loadedFilePath);
    if (!fs::exists(inputPath)) {
        std::cout << "External Demucs AI skipped: source file does not exist on disk." << std::endl;
        return false;
    }

    const fs::path tempRoot = fs::temp_directory_path() / "debleed_demucs";
    const fs::path outRoot = tempRoot / "out";
    std::error_code ec;
    fs::remove_all(tempRoot, ec);
    fs::create_directories(outRoot, ec);

    const std::string model = params.demucsModel.empty() ? "htdemucs" : params.demucsModel;

    std::vector<std::string> pythonCandidates;
    {
        const fs::path venvPy = fs::current_path() / ".venv" / "Scripts" / "python.exe";
        if (fs::exists(venvPy)) {
            pythonCandidates.push_back("\"" + venvPy.string() + "\"");
        }
    }
    pythonCandidates.push_back("python");

    std::cout << "Trying external Demucs AI bridge..." << std::endl;
    int rc = -1;
    for (const auto& py : pythonCandidates) {
        const std::string command =
            py + " -m demucs --two-stems=drums -n " + model +
            " --out \"" + outRoot.string() + "\" \"" + inputPath.string() + "\" >nul 2>nul";
        rc = std::system(command.c_str());
        if (rc == 0) {
            break;
        }
    }

    if (rc != 0) {
        std::cout << "External Demucs AI unavailable or failed (falling back)." << std::endl;
        fs::remove_all(tempRoot, ec);
        return false;
    }

    fs::path drumsStem;
    for (const auto& entry : fs::recursive_directory_iterator(outRoot, ec)) {
        if (!entry.is_regular_file()) {
            continue;
        }
        if (entry.path().filename().string() == "drums.wav") {
            drumsStem = entry.path();
            break;
        }
    }

    if (drumsStem.empty() || !fs::exists(drumsStem)) {
        std::cout << "External Demucs AI produced no drums stem (falling back)." << std::endl;
        fs::remove_all(tempRoot, ec);
        return false;
    }

    WavFile stemFile;
    if (!stemFile.load(drumsStem.string())) {
        std::cout << "External Demucs AI stem could not be loaded (falling back)." << std::endl;
        fs::remove_all(tempRoot, ec);
        return false;
    }

    const AudioBuffer stem = stemFile.getAudioBuffer();
    const int channelsToBlend = std::min(buffer.numChannels, stem.numChannels);
    for (int ch = 0; ch < channelsToBlend; ++ch) {
        auto& target = buffer.channels[ch];
        const auto& ai = stem.channels[ch];
        const size_t n = std::min(target.size(), ai.size());
        for (size_t i = 0; i < n; ++i) {
            target[i] = (1.0f - strength) * target[i] + strength * ai[i];
        }
    }

    std::cout << "External Demucs AI applied successfully." << std::endl;
    fs::remove_all(tempRoot, ec);
    return true;
}

void DeBleedProcessor::applyAdaptiveFloorDebleed(AudioBuffer& buffer) {
    const float strength = std::clamp(params.adaptiveFloorStrength, 0.0f, 1.0f);
    const float floorUpdate = 0.0025f;
    const float gainSmooth = 0.02f;

    for (int ch = 0; ch < buffer.numChannels; ++ch) {
        auto& channel = buffer.channels[ch];

        float noiseFloor = 0.0f;
        float smoothedGain = 1.0f;

        for (size_t i = 0; i < channel.size(); ++i) {
            const float input = channel[i];
            const float level = std::abs(input);

            if (noiseFloor <= 0.0f) {
                noiseFloor = level;
            } else {
                const float target = std::min(level, noiseFloor * 2.5f);
                noiseFloor = (1.0f - floorUpdate) * noiseFloor + floorUpdate * target;
            }

            const float knee = std::max(noiseFloor * 2.2f, 0.0002f);
            float targetGain = 1.0f;

            if (level < knee) {
                const float normalized = std::clamp(level / knee, 0.0f, 1.0f);
                targetGain = 1.0f - strength * (1.0f - normalized);
                targetGain = std::max(targetGain, 0.15f);
            }

            smoothedGain = (1.0f - gainSmooth) * smoothedGain + gainSmooth * targetGain;
            channel[i] = input * smoothedGain;
        }
    }
}

void DeBleedProcessor::applyAIAssistedDebleed(AudioBuffer& buffer) {
    const float strength = std::clamp(params.aiAssistStrength, 0.0f, 1.0f);

    float wEnergy = 0.5f;
    float wTransient = 0.35f;
    float wTonal = 0.15f;

    if (params.drumType == DrumType::KICK) {
        wEnergy = 0.65f;
        wTransient = 0.2f;
        wTonal = 0.15f;
    } else if (params.drumType == DrumType::TOMS) {
        wEnergy = 0.55f;
        wTransient = 0.3f;
        wTonal = 0.15f;
    }

    for (int ch = 0; ch < buffer.numChannels; ++ch) {
        auto& channel = buffer.channels[ch];
        if (channel.empty()) {
            continue;
        }

        float envelope = 0.0f;
        float prevEnvelope = 0.0f;
        float lowpass = 0.0f;
        float lowRef = 0.0f;
        float maskSmooth = 1.0f;
        const float envAttack = 0.2f;
        const float envRelease = 0.01f;
        const float maskSmoothing = 0.04f;

        for (size_t i = 0; i < channel.size(); ++i) {
            const float x = channel[i];
            const float absX = std::abs(x);

            // Envelope and transient feature
            const float envCoeff = (absX > envelope) ? envAttack : envRelease;
            envelope = (1.0f - envCoeff) * envelope + envCoeff * absX;
            const float transient = std::max(0.0f, envelope - prevEnvelope);
            prevEnvelope = envelope;

            // Simple low/high decomposition for tonal feature proxy
            lowpass = 0.98f * lowpass + 0.02f * x;
            const float high = std::abs(x - lowpass);
            const float low = std::abs(lowpass);

            // Running floor estimate
            if (lowRef <= 0.0f) {
                lowRef = envelope;
            } else {
                const float floorTarget = std::min(envelope, lowRef * 2.2f);
                lowRef = 0.997f * lowRef + 0.003f * floorTarget;
            }

            const float energyFeature = std::clamp((envelope - lowRef) / (lowRef * 3.0f + 1e-6f), 0.0f, 1.0f);
            const float transientFeature = std::clamp(transient / (envelope + 1e-6f), 0.0f, 1.0f);
            float tonalFeature = std::clamp(high / (high + low + 1e-6f), 0.0f, 1.0f);
            if (params.drumType == DrumType::KICK) {
                tonalFeature = 1.0f - tonalFeature;
            }

            // Lightweight AI-style confidence score
            const float confidence = std::clamp(
                wEnergy * energyFeature + wTransient * transientFeature + wTonal * tonalFeature,
                0.0f,
                1.0f
            );

            const float targetMask = (1.0f - strength) + strength * confidence;
            maskSmooth = (1.0f - maskSmoothing) * maskSmooth + maskSmoothing * targetMask;
            channel[i] = x * maskSmooth;
        }
    }
}

void DeBleedProcessor::applySpectralFiltering(AudioBuffer& buffer) {
    if (!params.suppressCymbals && !params.suppressKick) {
        return;  // No filtering needed
    }
    
    const float sampleRate = static_cast<float>(buffer.sampleRate);
    
    // Simple one-pole filters (can be extended to better filters)
    for (int ch = 0; ch < buffer.numChannels; ++ch) {
        auto& channel = buffer.channels[ch];
        
        // High-pass filter to remove kick (suppress low frequencies)
        if (params.suppressKick) {
            float cutoff = params.kickCutoff;
            float RC = 1.0f / (2.0f * 3.14159f * cutoff);
            float dt = 1.0f / sampleRate;
            float alpha = RC / (RC + dt);
            
            float prevInput = 0.0f;
            float prevOutput = 0.0f;
            
            for (size_t i = 0; i < channel.size(); ++i) {
                float output = alpha * (prevOutput + channel[i] - prevInput);
                prevInput = channel[i];
                prevOutput = output;
                channel[i] = output;
            }
        }
        
        // Low-pass filter to remove cymbals (suppress high frequencies)
        if (params.suppressCymbals) {
            float cutoff = params.cymbalCutoff;
            float RC = 1.0f / (2.0f * 3.14159f * cutoff);
            float dt = 1.0f / sampleRate;
            float alpha = dt / (RC + dt);
            
            float prevOutput = 0.0f;
            
            for (size_t i = 0; i < channel.size(); ++i) {
                float output = prevOutput + alpha * (channel[i] - prevOutput);
                prevOutput = output;
                channel[i] = output;
            }
        }
    }
}

void DeBleedProcessor::applyReferenceSubtraction(AudioBuffer& target, const AudioBuffer& reference, float amount, const std::string& label) {
    // High-quality per-sample correlation with smoothing to prevent artifacts
    const int correlationWindow = 2048;
    const int smoothWindow = 256;  // Smoothing window for artifact prevention
    
    for (int ch = 0; ch < std::min(target.numChannels, reference.numChannels); ++ch) {
        auto& targetCh = target.channels[ch];
        const auto& refCh = reference.channels[ch];
        
        size_t minSize = std::min(targetCh.size(), refCh.size());
        size_t lastReportedPercent = 0;
        
        // Pre-compute correlation at every sample for maximum quality
        std::vector<float> rawCorrelation(minSize, 0.0f);
        
        for (size_t i = 0; i < minSize; ++i) {
            // Report progress every 10%
            size_t currentPercent = (i * 100) / minSize;
            if (currentPercent >= lastReportedPercent + 10) {
                std::cout << "\r  " << label << " subtraction: " << currentPercent << "% complete" << std::flush;
                lastReportedPercent = currentPercent;
            }
            
            // Compute local correlation in window around current sample
            int windowStart = std::max(0, static_cast<int>(i) - correlationWindow / 2);
            int windowEnd = std::min(static_cast<int>(minSize), static_cast<int>(i) + correlationWindow / 2);
            
            float targetEnergy = 0.0f;
            float refEnergy = 0.0f;
            float correlation = 0.0f;
            
            for (int w = windowStart; w < windowEnd; ++w) {
                targetEnergy += targetCh[w] * targetCh[w];
                refEnergy += refCh[w] * refCh[w];
                correlation += targetCh[w] * refCh[w];
            }
            
            float denom = std::sqrt(targetEnergy * refEnergy);
            float corrCoeff = (denom > 0.0001f) ? (correlation / denom) : 0.0f;
            corrCoeff = std::max(0.0f, corrCoeff);
            
            const float correlationThreshold = 0.3f;
            if (corrCoeff > correlationThreshold) {
                rawCorrelation[i] = (corrCoeff - correlationThreshold) / (1.0f - correlationThreshold);
            }
        }
        
        // Apply smoothing to prevent artifacts
        std::vector<float> smoothedCorrelation(minSize, 0.0f);
        for (size_t i = 0; i < minSize; ++i) {
            float sum = 0.0f;
            int count = 0;
            
            int smoothStart = std::max(0, static_cast<int>(i) - smoothWindow / 2);
            int smoothEnd = std::min(static_cast<int>(minSize), static_cast<int>(i) + smoothWindow / 2);
            
            for (int w = smoothStart; w < smoothEnd; ++w) {
                sum += rawCorrelation[w];
                count++;
            }
            
            smoothedCorrelation[i] = (count > 0) ? (sum / count) : 0.0f;
        }
        
        // Apply subtraction with smoothed correlation
        for (size_t i = 0; i < minSize; ++i) {
            float subtractGain = amount * smoothedCorrelation[i] * 0.5f; // 0.5 safety factor
            targetCh[i] = targetCh[i] - (refCh[i] * subtractGain);
        }
        
        std::cout << "\r  " << label << " subtraction: 100% complete" << std::endl;
    }
}
