#ifndef AUDIO_PLAYER_H
#define AUDIO_PLAYER_H

#include "DeBleedProcessor.h"
#include <vector>
#include <atomic>
#include <thread>
#include <mutex>

// Simple audio player using platform-specific APIs
class AudioPlayer {
private:
    AudioBuffer audioBuffer;
    std::atomic<bool> isPlaying;
    std::atomic<int> playPosition;
    std::thread playbackThread;
    std::mutex bufferMutex;
    
    bool initialized;
    
#ifdef _WIN32
    void* waveOut; // HWAVEOUT handle
#endif
    
public:
    AudioPlayer();
    ~AudioPlayer();
    
    void loadAudio(const AudioBuffer& buffer);
    void play();
    void stop();
    void pause();
    bool getIsPlaying() const { return isPlaying; }
    
private:
    void playbackLoop();
    bool initializeAudio();
    void cleanupAudio();
    
#ifdef _WIN32
    void playbackWindows();
#endif
    void playbackCrossPlatform();
};

#endif // AUDIO_PLAYER_H
