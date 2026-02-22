#include "AudioPlayer.h"
#include <iostream>
#include <algorithm>
#include <cstring>

#ifdef _WIN32
#include <windows.h>
#include <mmsystem.h>
#pragma comment(lib, "winmm.lib")
#endif

AudioPlayer::AudioPlayer() 
    : isPlaying(false), playPosition(0), initialized(false), waveOut(nullptr) {
}

AudioPlayer::~AudioPlayer() {
    stop();
    cleanupAudio();
}

void AudioPlayer::loadAudio(const AudioBuffer& buffer) {
    std::lock_guard<std::mutex> lock(bufferMutex);
    audioBuffer = buffer;
    playPosition = 0;
    std::cout << "Audio loaded into player" << std::endl;
}

void AudioPlayer::play() {
    if (isPlaying) {
        return;
    }
    
    if (audioBuffer.numSamples == 0) {
        std::cout << "No audio loaded" << std::endl;
        return;
    }
    
    if (!initialized) {
        if (!initializeAudio()) {
            std::cout << "Failed to initialize audio" << std::endl;
            return;
        }
    }
    
    playPosition = 0;
    isPlaying = true;
    
    // Start playback thread
    if (playbackThread.joinable()) {
        playbackThread.join();
    }
    
    playbackThread = std::thread(&AudioPlayer::playbackLoop, this);
}

void AudioPlayer::stop() {
    if (!isPlaying) {
        return;
    }
    
    isPlaying = false;
    
    if (playbackThread.joinable()) {
        playbackThread.join();
    }
    
    playPosition = 0;
    std::cout << "Playback stopped" << std::endl;
}

void AudioPlayer::pause() {
    isPlaying = false;
    if (playbackThread.joinable()) {
        playbackThread.join();
    }
}

bool AudioPlayer::initializeAudio() {
#ifdef _WIN32
    WAVEFORMATEX wfx;
    wfx.wFormatTag = WAVE_FORMAT_PCM;
    wfx.nChannels = audioBuffer.numChannels;
    wfx.nSamplesPerSec = audioBuffer.sampleRate;
    wfx.wBitsPerSample = 16;
    wfx.nBlockAlign = wfx.nChannels * wfx.wBitsPerSample / 8;
    wfx.nAvgBytesPerSec = wfx.nSamplesPerSec * wfx.nBlockAlign;
    wfx.cbSize = 0;
    
    MMRESULT result = waveOutOpen((LPHWAVEOUT)&waveOut, WAVE_MAPPER, &wfx, 
                                  0, 0, CALLBACK_NULL);
    
    if (result != MMSYSERR_NOERROR) {
        std::cerr << "Failed to open wave output device" << std::endl;
        return false;
    }
    
    initialized = true;
    return true;
#else
    // For cross-platform, we'll use a simple implementation
    // In a real application, you'd use PortAudio, SDL, or similar
    std::cout << "Audio playback not fully implemented on this platform" << std::endl;
    std::cout << "(Would require PortAudio or similar library)" << std::endl;
    initialized = true;
    return true;
#endif
}

void AudioPlayer::cleanupAudio() {
#ifdef _WIN32
    if (waveOut) {
        waveOutClose((HWAVEOUT)waveOut);
        waveOut = nullptr;
    }
#endif
    initialized = false;
}

void AudioPlayer::playbackLoop() {
#ifdef _WIN32
    playbackWindows();
#else
    playbackCrossPlatform();
#endif
}

#ifdef _WIN32
void AudioPlayer::playbackWindows() {
    const int bufferSize = 4096;
    const int numBuffers = 3;
    
    std::vector<WAVEHDR> waveHeaders(numBuffers);
    std::vector<std::vector<int16_t>> buffers(numBuffers);
    
    for (int i = 0; i < numBuffers; ++i) {
        buffers[i].resize(bufferSize * audioBuffer.numChannels);
        
        waveHeaders[i].lpData = reinterpret_cast<LPSTR>(buffers[i].data());
        waveHeaders[i].dwBufferLength = bufferSize * audioBuffer.numChannels * sizeof(int16_t);
        waveHeaders[i].dwFlags = 0;
        waveHeaders[i].dwLoops = 0;
        
        waveOutPrepareHeader((HWAVEOUT)waveOut, &waveHeaders[i], sizeof(WAVEHDR));
    }
    
    int currentBuffer = 0;
    
    while (isPlaying && playPosition < audioBuffer.numSamples) {
        WAVEHDR& header = waveHeaders[currentBuffer];
        
        // Wait for buffer to be free
        while ((header.dwFlags & WHDR_DONE) == 0 && isPlaying) {
            Sleep(10);
        }
        
        if (!isPlaying) break;
        
        // Fill buffer
        std::lock_guard<std::mutex> lock(bufferMutex);
        
        int samplesToWrite = std::min(bufferSize, 
                                      audioBuffer.numSamples - playPosition.load());
        
        for (int i = 0; i < samplesToWrite; ++i) {
            for (int ch = 0; ch < audioBuffer.numChannels; ++ch) {
                float sample = audioBuffer.channels[ch][playPosition + i];
                sample = std::max(-1.0f, std::min(1.0f, sample));
                buffers[currentBuffer][i * audioBuffer.numChannels + ch] = 
                    static_cast<int16_t>(sample * 32767.0f);
            }
        }
        
        header.dwBufferLength = samplesToWrite * audioBuffer.numChannels * sizeof(int16_t);
        
        // Write buffer
        waveOutWrite((HWAVEOUT)waveOut, &header, sizeof(WAVEHDR));
        
        playPosition += samplesToWrite;
        currentBuffer = (currentBuffer + 1) % numBuffers;
    }
    
    // Wait for all buffers to finish
    for (int i = 0; i < numBuffers; ++i) {
        while ((waveHeaders[i].dwFlags & WHDR_DONE) == 0) {
            Sleep(10);
        }
        waveOutUnprepareHeader((HWAVEOUT)waveOut, &waveHeaders[i], sizeof(WAVEHDR));
    }
    
    isPlaying = false;
    std::cout << "Playback finished" << std::endl;
}
#endif

void AudioPlayer::playbackCrossPlatform() {
    // Simple cross-platform implementation (simulation)
    std::cout << "Playing audio..." << std::endl;
    
    float duration = static_cast<float>(audioBuffer.numSamples) / audioBuffer.sampleRate;
    std::cout << "Duration: " << duration << " seconds" << std::endl;
    
    // Simulate playback
    int updateRate = 10; // Update 10 times per second
    int totalUpdates = static_cast<int>(duration * updateRate);
    
    for (int i = 0; i < totalUpdates && isPlaying; ++i) {
        playPosition = (i * audioBuffer.numSamples) / totalUpdates;
        
        std::this_thread::sleep_for(std::chrono::milliseconds(1000 / updateRate));
        
        if (i % updateRate == 0) {
            std::cout << "Playing: " << (i / updateRate) << "s / " 
                      << static_cast<int>(duration) << "s" << std::endl;
        }
    }
    
    isPlaying = false;
    std::cout << "Playback finished" << std::endl;
}
