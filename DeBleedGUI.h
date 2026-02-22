#ifndef DEBLEED_GUI_H
#define DEBLEED_GUI_H

#include "DeBleedProcessor.h"
#include "AudioPlayer.h"
#include <string>
#include <memory>
#include <vector>

// Simple cross-platform GUI interface
class DeBleedGUI {
private:
    struct TrackAssignment {
        std::string filePath;
        std::string trackLabel;
        bool shouldDebleed;
        bool analyzed;
        DeBleedParameters params;
    };

    struct ProcessingTypes {
        bool dynamicDebleed = true;
        bool spectralFiltering = true;
        bool referenceSubtraction = true;
        bool aiAssistDebleed = true;
        bool adaptiveFloorDebleed = false;
        bool externalDemucsAI = false;
    };

    DeBleedProcessor processor;
    AudioPlayer audioPlayer;
    
    std::string currentFilePath;
    bool fileLoaded;
    bool isPlaying;
    bool isProcessed;
    
    // Batch processing GUI session
    std::vector<TrackAssignment> sessionTracks;
    ProcessingTypes sessionProcessingTypes;
    std::string outputFolder;
    int tomCount;
    
    // UI State
    DrumType selectedDrumType;
    float debleedKnob;
    float rangeDB;
    float releaseKnob;
    float holdKnob;
    float lookaheadKnob;
    float thresholdSlider;
    bool ghostButton;
    bool bypassButton;
    bool suppressCymbalsButton;
    bool suppressKickButton;
    
public:
    DeBleedGUI();
    ~DeBleedGUI();
    
    int run();
    
private:
    void displayMainMenu();
    void handleLoadFile();
    void handleLoadKickReference();
    void handleLoadOverheadReference();
    void handleAnalyze();
    void handleProcess();
    void handlePlayback();
    void handleExport();
    void handleAdjustParameters();
    void handleBatchProcess();
    void displayParameters();
    
    void updateProcessorParameters();
    void syncParametersFromProcessor();
    
    std::string getFilePathFromUser(const std::string& prompt);
    float getFloatInput(const std::string& prompt, float min, float max, float current);
    int getIntInput(const std::string& prompt, int min, int max, int current);
    bool getYesNo(const std::string& prompt);
    std::string createProgressBar(float value, int width);

    void configureTrackSession();
    void configureProcessingTypes();
    void listSessionTracks() const;
    std::vector<std::string> buildTrackTypeChoices() const;
    int findTrackByLabel(const std::string& label) const;
    bool canUseTrackLabel(const std::string& label) const;
    DeBleedParameters buildDefaultParamsForLabel(const std::string& label) const;
    void applySessionProcessingToggles(DeBleedParameters& params) const;
    void analyzeSessionTracks();
    void tweakAnalyzedTrackParameters();
    void processSessionTracks();
    
    void clearScreen();
    void waitForEnter();
};

#endif // DEBLEED_GUI_H
