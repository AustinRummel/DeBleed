#include "DeBleedGUI.h"
#include <iostream>
#include <limits>
#include <iomanip>
#include <sstream>
#include <filesystem>
#include <thread>
#include <mutex>
#include <vector>
#include <atomic>

#ifdef _WIN32
#include <conio.h>
#include <windows.h>
#else
#include <termios.h>
#include <unistd.h>
#endif

DeBleedGUI::DeBleedGUI() 
        : fileLoaded(false), isPlaying(false), isProcessed(false), tomCount(0), selectedDrumType(DrumType::SNARE),
            debleedKnob(0.5f), rangeDB(-60.0f), releaseKnob(0.1f), holdKnob(0.0f), lookaheadKnob(0.5f),
            thresholdSlider(-20.0f), ghostButton(false), bypassButton(false),
            suppressCymbalsButton(false), suppressKickButton(false) {
}

DeBleedGUI::~DeBleedGUI() {
    audioPlayer.stop();
}

void DeBleedGUI::clearScreen() {
#ifdef _WIN32
    system("cls");
#else
    system("clear");
#endif
}

void DeBleedGUI::waitForEnter() {
    std::cout << "\nPress Enter to continue...";
    std::cin.get();
}

std::string stripQuotes(const std::string& str) {
    std::string result = str;
    // Remove leading and trailing whitespace
    size_t start = result.find_first_not_of(" \t\r\n");
    size_t end = result.find_last_not_of(" \t\r\n");
    if (start != std::string::npos && end != std::string::npos) {
        result = result.substr(start, end - start + 1);
    }
    // Remove quotes
    if (!result.empty() && result.front() == '"' && result.back() == '"') {
        result = result.substr(1, result.length() - 2);
    }
    return result;
}

int DeBleedGUI::run() {
    bool running = true;
    
    while (running) {
        clearScreen();
        displayMainMenu();
        
        int choice;
        std::cout << "\nEnter your choice: ";
        std::cin >> choice;
        
        if (std::cin.fail()) {
            if (std::cin.eof()) {
                std::cout << "\nInput ended. Exiting DeBleed." << std::endl;
                running = false;
                break;
            }
            std::cin.clear();
            std::cin.ignore(std::numeric_limits<std::streamsize>::max(), '\n');
            std::cout << "Invalid input. Please try again." << std::endl;
            waitForEnter();
            continue;
        }
        
        // Clear any remaining input after reading the choice
        std::cin.ignore(std::numeric_limits<std::streamsize>::max(), '\n');
        
        switch (choice) {
            case 1:
                handleLoadFile();
                break;
            case 2:
                handleLoadKickReference();
                break;
            case 3:
                handleLoadOverheadReference();
                break;
            case 4:
                if (fileLoaded) handleAnalyze();
                else {
                    std::cout << "Please load a file first!" << std::endl;
                    waitForEnter();
                }
                break;
            case 5:
                if (fileLoaded) handleAdjustParameters();
                else {
                    std::cout << "Please load a file first!" << std::endl;
                    waitForEnter();
                }
                break;
            case 6:
                if (fileLoaded) handleProcess();
                else {
                    std::cout << "Please load a file first!" << std::endl;
                    waitForEnter();
                }
                break;
            case 7:
                if (fileLoaded) handleExport();
                else {
                    std::cout << "Please load a file first!" << std::endl;
                    waitForEnter();
                }
                break;
            case 8:
                handleBatchProcess();
                break;
            case 0:
                running = false;
                std::cout << "Exiting DeBleed. Goodbye!" << std::endl;
                break;
            default:
                std::cout << "Invalid choice. Please try again." << std::endl;
                waitForEnter();
        }
    }
    
    return 0;
}

void DeBleedGUI::displayMainMenu() {
    std::cout << "\n";
    std::cout << "========================================" << std::endl;
    std::cout << "    DeBleed - Drum Bleed Remover       " << std::endl;
    std::cout << "========================================" << std::endl;
    std::cout << std::endl;
    
    if (fileLoaded) {
        std::cout << "[*] File: " << currentFilePath << std::endl;
        std::string status = isProcessed ? "Processed & Ready to Export" :
                            (processor.getParameters().autoCalculated ? "Analyzed & Ready" : "Loaded (not analyzed)");
        std::cout << "[+] Status: " << status << std::endl;
        std::cout << std::endl;
    } else {
        std::cout << "[!] No file loaded" << std::endl;
        std::cout << std::endl;
    }
    
    displayParameters();
    
    std::cout << "\n========================================" << std::endl;
    std::cout << "  1. Load Snare WAV File (Main)" << std::endl;
    std::cout << "  2. Load Kick Reference (Optional)" << std::endl;
    std::cout << "  3. Load Overhead Reference (Optional)" << std::endl;
    std::cout << "  4. Analyze Audio (Auto-set Parameters)" << (fileLoaded ? "" : " [Need file]") << std::endl;
    std::cout << "  5. Adjust Parameters" << (fileLoaded ? "" : " [Need file]") << std::endl;
    std::cout << "  6. Process Audio" << (fileLoaded ? "" : " [Need file]") << std::endl;
    std::cout << "  7. Export Processed Audio" << (fileLoaded ? "" : " [Need file]") << std::endl;
    std::cout << "  ----------------------------------------" << std::endl;
    std::cout << "  8. BATCH PROCESS (Auto everything!)" << std::endl;
    std::cout << "  0. Exit" << std::endl;
    std::cout << "========================================" << std::endl;
}

void DeBleedGUI::displayParameters() {
    std::cout << "+------ Current Settings ----------------+" << std::endl;
    
    // Drum type
    std::cout << "| Drum Type: " << std::setw(27) << std::left
              << (selectedDrumType == DrumType::SNARE ? "SNARE" :
                 selectedDrumType == DrumType::KICK ? "KICK" : "TOMS") 
              << "|" << std::endl;
    
    // Debleed with progress bar
    std::cout << "| Debleed:   " << createProgressBar(debleedKnob, 20) 
              << " " << std::fixed << std::setprecision(0) << (debleedKnob * 100.0f) << "%  |" << std::endl;
    
    // Range
    std::cout << "| Range:     " << std::fixed << std::setprecision(1) << std::setw(7) << std::right
              << rangeDB << " dB" << std::setw(18) << " " << "|" << std::endl;
    
    // Release with progress bar
    std::cout << "| Release:   " << createProgressBar(releaseKnob, 20)
              << " " << std::fixed << std::setprecision(0) << (releaseKnob * 100.0f) << "%  |" << std::endl;
    
    // Hold with progress bar
    std::cout << "| Hold:      " << createProgressBar(holdKnob, 20)
              << " " << std::fixed << std::setprecision(0) << (holdKnob * 100.0f) << "%  |" << std::endl;
    
    // Lookahead with progress bar
    std::cout << "| Lookahead: " << createProgressBar(lookaheadKnob, 20)
              << " " << std::fixed << std::setprecision(0) << (lookaheadKnob * 100.0f) << "%  |" << std::endl;
    
    // Threshold
    std::cout << "| Threshold: " << std::fixed << std::setprecision(1) << std::setw(7) << std::right
              << thresholdSlider << " dB" << std::setw(18) << " " << "|" << std::endl;
    
    // Toggles
    std::cout << "| Ghost Mode: " << std::setw(26) << std::left << (ghostButton ? "[ON]" : "[OFF]") << "|" << std::endl;
    std::cout << "|   (Preserves quiet snare ghost notes)   |" << std::endl;
    std::cout << "| Bypass:     " << std::setw(26) << std::left << (bypassButton ? "[ON]" : "[OFF]") << "|" << std::endl;
    std::cout << "| Cymbal Suppression: " << std::setw(17) << std::left << (suppressCymbalsButton ? "[ON]" : "[OFF]") << "|" << std::endl;
    std::cout << "| Kick Suppression:   " << std::setw(17) << std::left << (suppressKickButton ? "[ON]" : "[OFF]") << "|" << std::endl;
    
    std::cout << "+----------------------------------------+" << std::endl;
}

void DeBleedGUI::handleLoadFile() {
    std::cout << "\n=== Load WAV File ===" << std::endl;
    std::cout << "Supported formats: 16-bit, 24-bit PCM, 32-bit Float" << std::endl;
    std::cout << std::endl;
    
    std::string filepath = getFilePathFromUser("Enter WAV file path");
    
    std::cout << "\n[*] Loading..." << std::endl;
    
    try {
        processor.loadAudioFile(filepath);
        currentFilePath = filepath;
        fileLoaded = true;
        isProcessed = false;
        
        // Initialize audio player
        audioPlayer.loadAudio(processor.getOutputBuffer());
        
        // Get file info
        const auto& buffer = processor.getInputBuffer();
        float duration = static_cast<float>(buffer.numSamples) / buffer.sampleRate;
        
        std::cout << "\n[+] File loaded successfully!" << std::endl;
        std::cout << "  - Channels: " << buffer.numChannels << std::endl;
        std::cout << "  - Sample Rate: " << buffer.sampleRate << " Hz" << std::endl;
        std::cout << "  - Duration: " << std::fixed << std::setprecision(2) << duration << " seconds" << std::endl;
        std::cout << "\nTIP: Use 'Analyze Audio' to auto-detect optimal settings" << std::endl;
    } catch (const std::exception& e) {
        std::cout << "\n[X] Error loading file: " << e.what() << std::endl;
        fileLoaded = false;
    }
    
    waitForEnter();
}

void DeBleedGUI::handleLoadKickReference() {
    std::cout << "\n=== Load Kick Reference Track ===" << std::endl;
    std::cout << "This will be used to remove kick bleed from the snare" << std::endl;
    std::cout << std::endl;
    
    std::string filepath = getFilePathFromUser("Enter kick WAV file path");
    
    std::cout << "\n[*] Loading kick reference..." << std::endl;
    
    try {
        processor.loadKickReference(filepath);
        std::cout << "\n[+] Kick reference loaded successfully!" << std::endl;
        std::cout << "\nTIP: Enable 'Use Kick Reference' in Adjust Parameters (option 5)" << std::endl;
    } catch (const std::exception& e) {
        std::cout << "\n[X] Error loading kick reference: " << e.what() << std::endl;
    }
    
    waitForEnter();
}

void DeBleedGUI::handleLoadOverheadReference() {
    std::cout << "\n=== Load Overhead Reference Track ===" << std::endl;
    std::cout << "This will be used to remove cymbal bleed from the snare" << std::endl;
    std::cout << std::endl;
    
    std::string filepath = getFilePathFromUser("Enter overhead WAV file path");
    
    std::cout << "\n[*] Loading overhead reference..." << std::endl;
    
    try {
        processor.loadOverheadReference(filepath);
        std::cout << "\n[+] Overhead reference loaded successfully!" << std::endl;
        std::cout << "\nTIP: Enable 'Use Overhead Reference' in Adjust Parameters (option 5)" << std::endl;
    } catch (const std::exception& e) {
        std::cout << "\n[X] Error loading overhead reference: " << e.what() << std::endl;
    }
    
    waitForEnter();
}

void DeBleedGUI::handleAnalyze() {
    std::cout << "\n=== Analyze Audio ===" << std::endl;
    
    // First set the drum type
    std::cout << "\nSelect drum type:" << std::endl;
    std::cout << "  1. Snare" << std::endl;
    std::cout << "  2. Kick" << std::endl;
    std::cout << "  3. Toms" << std::endl;
    
    int drumChoice = getIntInput("Choice", 1, 3, 1);
    
    switch (drumChoice) {
        case 1: selectedDrumType = DrumType::SNARE; break;
        case 2: selectedDrumType = DrumType::KICK; break;
        case 3: selectedDrumType = DrumType::TOMS; break;
    }
    
    updateProcessorParameters();
    
    std::cout << "\n[*] Analyzing audio..." << std::endl;
    std::cout << "   - Detecting transients" << std::endl;
    std::cout << "   - Calculating RMS levels" << std::endl;
    std::cout << "   - Setting optimal parameters" << std::endl;
    
    try {
        processor.analyzeAudio();
        
        // Sync parameters back from processor
        syncParametersFromProcessor();
        
        std::cout << "\n[+] Analysis complete!" << std::endl;
        std::cout << "  Parameters have been automatically optimized for your drum type." << std::endl;
        std::cout << "\nTIP: You can fine-tune parameters in 'Adjust Parameters'" << std::endl;
    } catch (const std::exception& e) {
        std::cout << "\n[X] Error during analysis: " << e.what() << std::endl;
    }
    
    waitForEnter();
}

void DeBleedGUI::handleAdjustParameters() {
    bool adjusting = true;
    
    while (adjusting) {
        clearScreen();
        std::cout << "=== Adjust Parameters ===" << std::endl;
        displayParameters();
        
        std::cout << "\n1. Change Drum Type" << std::endl;
        std::cout << "2. Adjust Debleed Amount" << std::endl;
        std::cout << "3. Adjust Range (dB)" << std::endl;
        std::cout << "4. Adjust Release" << std::endl;
        std::cout << "5. Adjust Hold" << std::endl;
        std::cout << "  6. Adjust Lookahead" << std::endl;
        std::cout << "  7. Adjust Threshold" << std::endl;
        std::cout << "  8. Toggle Ghost Mode" << std::endl;
        std::cout << "  9. Toggle Bypass" << std::endl;
        std::cout << " 10. Toggle Cymbal Suppression (removes hi-hat/cymbal bleed)" << std::endl;
        std::cout << " 11. Toggle Kick Suppression (removes low-end bleed)" << std::endl;
        std::cout << " 12. Toggle Use Kick Reference" << std::endl;
        std::cout << " 13. Toggle Use Overhead Reference" << std::endl;
        std::cout << "  0. Back to Main Menu" << std::endl;
        
        int choice = getIntInput("\nChoice", 0, 13, 0);
        
        switch (choice) {
            case 1: {
                std::cout << "1. Snare  2. Kick  3. Toms" << std::endl;
                int drumChoice = getIntInput("Select", 1, 3, 1);
                selectedDrumType = static_cast<DrumType>(drumChoice - 1);
                break;
            }
            case 2:
                debleedKnob = getFloatInput("Debleed (0.0-1.0)", 0.0f, 1.0f, debleedKnob);
                break;
            case 3:
                rangeDB = getFloatInput("Range (-80 to 0 dB)", -80.0f, 0.0f, rangeDB);
                break;
            case 4:
                releaseKnob = getFloatInput("Release (0.0-1.0)", 0.0f, 1.0f, releaseKnob);
                break;
            case 5:
                holdKnob = getFloatInput("Hold (0.0-1.0)", 0.0f, 1.0f, holdKnob);
                break;
            case 6:
                lookaheadKnob = getFloatInput("Lookahead (0.0-1.0)", 0.0f, 1.0f, lookaheadKnob);
                break;
            case 7:
                thresholdSlider = getFloatInput("Threshold (-60 to 0 dB)", -60.0f, 0.0f, thresholdSlider);
                break;
            case 8:
                ghostButton = !ghostButton;
                std::cout << "Ghost Mode: " << (ghostButton ? "ON" : "OFF") << std::endl;
                std::cout << "(Preserves quiet snare hits/ghost notes)" << std::endl;
                waitForEnter();
                break;
            case 9:
                bypassButton = !bypassButton;
                std::cout << "Bypass: " << (bypassButton ? "ON" : "OFF") << std::endl;
                waitForEnter();
                break;
            case 10:
                suppressCymbalsButton = !suppressCymbalsButton;
                std::cout << "Cymbal Suppression: " << (suppressCymbalsButton ? "ON" : "OFF") << std::endl;
                std::cout << "(High-pass filter removes hi-hat and cymbal bleed)" << std::endl;
                waitForEnter();
                break;
            case 11:
                suppressKickButton = !suppressKickButton;
                std::cout << "Kick Suppression: " << (suppressKickButton ? "ON" : "OFF") << std::endl;
                std::cout << "(Low-pass filter removes kick drum bleed)" << std::endl;
                waitForEnter();
                break;
            case 12:
                if (!processor.hasKickReference()) {
                    std::cout << "No kick reference loaded! Load one first (option 2 from main menu)." << std::endl;
                } else {
                    auto& params = processor.getParameters();
                    params.useKickReference = !params.useKickReference;
                    std::cout << "Use Kick Reference: " << (params.useKickReference ? "ON" : "OFF") << std::endl;
                }
                waitForEnter();
                break;
            case 13:
                if (!processor.hasOverheadReference()) {
                    std::cout << "No overhead reference loaded! Load one first (option 3 from main menu)." << std::endl;
                } else {
                    auto& params = processor.getParameters();
                    params.useOverheadReference = !params.useOverheadReference;
                    std::cout << "Use Overhead Reference: " << (params.useOverheadReference ? "ON" : "OFF") << std::endl;
                }
                waitForEnter();
                break;
            case 0:
                adjusting = false;
                break;
        }
        
        updateProcessorParameters();
    }
}

void DeBleedGUI::handleProcess() {
    std::cout << "\n=== Process Audio ===" << std::endl;
    
    updateProcessorParameters();
    
    std::cout << "Processing with:" << std::endl;
    std::cout << "  - Debleed: " << (debleedKnob * 100.0f) << "%" << std::endl;
    std::cout << "  - Threshold: " << thresholdSlider << " dB" << std::endl;
    std::cout << "  - Range: " << rangeDB << " dB" << std::endl;
    std::cout << std::endl;
    
    try {
        processor.processAudio();
        
        // Update audio player with processed audio
        audioPlayer.loadAudio(processor.getOutputBuffer());
        isProcessed = true;
        
        std::cout << "\n[+] Processing complete!" << std::endl;
        std::cout << "    You can now Play (option 5) or Export (option 6)" << std::endl;
    } catch (const std::exception& e) {
        std::cout << "[X] Error during processing: " << e.what() << std::endl;
    }
    
    waitForEnter();
}

void DeBleedGUI::handlePlayback() {
    std::cout << "\n=== Audio Playback ===" << std::endl;
    
    if (!isProcessed) {
        std::cout << "[!] No processed audio to play. Process audio first (option 4)." << std::endl;
        waitForEnter();
        return;
    }
    
    if (isPlaying) {
        audioPlayer.stop();
        isPlaying = false;
        std::cout << "[*] Playback stopped." << std::endl;
    } else {
        std::cout << "[*] Starting playback..." << std::endl;
        std::cout << "    NOTE: Playback may not work on all systems." << std::endl;
        std::cout << "    If you don't hear anything, export and play in your DAW." << std::endl;
        audioPlayer.play();
        isPlaying = true;
        std::cout << "Playing... (will stop automatically at end)" << std::endl;
        std::cout << "Choose 'Play/Stop' again to stop playback." << std::endl;
    }
    
    waitForEnter();
}

void DeBleedGUI::handleExport() {
    std::cout << "\n=== Export Processed Audio ===" << std::endl;
    std::string filepath = getFilePathFromUser("Enter output WAV file path");
    
    try {
        processor.saveAudioFile(filepath);
        std::cout << "\nFile exported successfully!" << std::endl;
    } catch (const std::exception& e) {
        std::cout << "Error exporting file: " << e.what() << std::endl;
    }
    
    waitForEnter();
}

void DeBleedGUI::updateProcessorParameters() {
    auto& params = processor.getParameters();
    params.drumType = selectedDrumType;
    params.debleedAmount = debleedKnob;
    params.rangeDB = rangeDB;
    params.release = releaseKnob;
    params.hold = holdKnob;
    params.lookahead = lookaheadKnob;
    params.threshold = thresholdSlider;
    params.ghostMode = ghostButton;
    params.bypass = bypassButton;
    params.suppressCymbals = suppressCymbalsButton;
    params.suppressKick = suppressKickButton;
}

void DeBleedGUI::syncParametersFromProcessor() {
    const auto& params = processor.getParameters();
    selectedDrumType = params.drumType;
    debleedKnob = params.debleedAmount;
    rangeDB = params.rangeDB;
    releaseKnob = params.release;
    holdKnob = params.hold;
    thresholdSlider = params.threshold;
    ghostButton = params.ghostMode;
    bypassButton = params.bypass;
}

std::string DeBleedGUI::getFilePathFromUser(const std::string& prompt) {
    std::cout << prompt << ": ";
    std::string path;
    std::getline(std::cin, path);
    
    // Remove quotes if present
    if (!path.empty() && path.front() == '"' && path.back() == '"') {
        path = path.substr(1, path.length() - 2);
    }
    
    return path;
}

float DeBleedGUI::getFloatInput(const std::string& prompt, float min, float max, float current) {
    float value;
    std::cout << prompt << " [" << min << " to " << max << "] (current: " << current << "): ";
    std::cin >> value;
    
    if (std::cin.fail()) {
        std::cin.clear();
        std::cin.ignore(std::numeric_limits<std::streamsize>::max(), '\n');
        return current;
    }
    
    std::cin.ignore(std::numeric_limits<std::streamsize>::max(), '\n');
    
    return std::max(min, std::min(max, value));
}

int DeBleedGUI::getIntInput(const std::string& prompt, int min, int max, int current) {
    int value;
    std::cout << prompt << " [" << min << " to " << max << "] (current: " << current << "): ";
    std::cin >> value;
    
    if (std::cin.fail()) {
        std::cin.clear();
        std::cin.ignore(std::numeric_limits<std::streamsize>::max(), '\n');
        return current;
    }
    
    std::cin.ignore(std::numeric_limits<std::streamsize>::max(), '\n');
    
    return std::max(min, std::min(max, value));
}

bool DeBleedGUI::getYesNo(const std::string& prompt) {
    std::cout << prompt << " (y/n): ";
    char response;
    std::cin >> response;
    std::cin.ignore(std::numeric_limits<std::streamsize>::max(), '\n');
    return (response == 'y' || response == 'Y');
}

std::string DeBleedGUI::createProgressBar(float value, int width) {
    int filled = static_cast<int>(value * width);
    std::string bar = "[";
    for (int i = 0; i < width; ++i) {
        if (i < filled) {
            bar += "=";  // Filled
        } else {
            bar += "-";  // Empty
        }
    }
    bar += "]";
    return bar;
}

void DeBleedGUI::handleBatchProcess() {
    bool inSession = true;

    while (inSession) {
        clearScreen();
        std::cout << "\n======================================" << std::endl;
        std::cout << "  MULTI-TRACK DEBLEED SESSION" << std::endl;
        std::cout << "======================================\n" << std::endl;

        std::cout << "Output folder: " << (outputFolder.empty() ? "(not set)" : outputFolder) << std::endl;
        std::cout << "Toms configured: " << tomCount << std::endl;
        std::cout << "Processing types: "
                  << "Dynamic=" << (sessionProcessingTypes.dynamicDebleed ? "ON" : "OFF")
                  << ", Spectral=" << (sessionProcessingTypes.spectralFiltering ? "ON" : "OFF")
                  << ", Reference=" << (sessionProcessingTypes.referenceSubtraction ? "ON" : "OFF")
                  << ", AI=" << (sessionProcessingTypes.aiAssistDebleed ? "ON" : "OFF")
                  << ", AdaptiveFloor=" << (sessionProcessingTypes.adaptiveFloorDebleed ? "ON" : "OFF")
                  << ", ExternalDemucs=" << (sessionProcessingTypes.externalDemucsAI ? "ON" : "OFF")
                  << std::endl;

        listSessionTracks();

        std::cout << "\n1. Configure Track List" << std::endl;
        std::cout << "2. Analyze Tracks (Auto Set Parameters)" << std::endl;
        std::cout << "3. Tweak Track Parameters" << std::endl;
        std::cout << "4. Set Output Directory" << std::endl;
        std::cout << "5. Configure Debleed Processing Types" << std::endl;
        std::cout << "6. Start Processing" << std::endl;
        std::cout << "0. Back to Main Menu" << std::endl;

        int choice = getIntInput("Choice", 0, 6, 0);

        switch (choice) {
            case 1:
                configureTrackSession();
                break;
            case 2:
                analyzeSessionTracks();
                break;
            case 3:
                tweakAnalyzedTrackParameters();
                break;
            case 4:
                outputFolder = stripQuotes(getFilePathFromUser("Enter output directory"));
                break;
            case 5:
                configureProcessingTypes();
                break;
            case 6:
                processSessionTracks();
                break;
            case 0:
                inSession = false;
                break;
        }
    }
}

std::vector<std::string> DeBleedGUI::buildTrackTypeChoices() const {
    std::vector<std::string> labels {
        "Snare",
        "Kick",
        "Hi-Hat",
        "Room L",
        "Room R",
        "Overhead L",
        "Overhead R"
    };

    for (int i = 1; i <= tomCount; ++i) {
        labels.push_back("Tom " + std::to_string(i));
    }

    return labels;
}

int DeBleedGUI::findTrackByLabel(const std::string& label) const {
    for (size_t i = 0; i < sessionTracks.size(); ++i) {
        if (sessionTracks[i].trackLabel == label) {
            return static_cast<int>(i);
        }
    }
    return -1;
}

bool DeBleedGUI::canUseTrackLabel(const std::string& label) const {
    return findTrackByLabel(label) < 0;
}

void DeBleedGUI::listSessionTracks() const {
    std::cout << "\n---------------- Track Window ----------------" << std::endl;
    if (sessionTracks.empty()) {
        std::cout << "(No tracks uploaded)" << std::endl;
        std::cout << "----------------------------------------------" << std::endl;
        return;
    }

    for (size_t i = 0; i < sessionTracks.size(); ++i) {
        const auto& track = sessionTracks[i];
        std::cout << std::setw(2) << (i + 1) << ". "
                  << "[" << (track.shouldDebleed ? 'x' : ' ') << "] "
                  << std::left << std::setw(12) << track.trackLabel
                  << " | " << (track.analyzed ? "Analyzed" : "Not analyzed")
                  << " | " << track.filePath
                  << std::endl;
    }

    std::cout << "----------------------------------------------" << std::endl;
    std::cout << "[x]=Debleed enabled, [ ]=Passthrough" << std::endl;
}

void DeBleedGUI::configureTrackSession() {
    bool editing = true;

    while (editing) {
        clearScreen();
        std::cout << "=== Configure Track Upload Window ===" << std::endl;
        std::cout << "Toms set to: " << tomCount << std::endl;
        listSessionTracks();

        std::cout << "\n1. Upload/Add Track File" << std::endl;
        std::cout << "2. Remove Track" << std::endl;
        std::cout << "3. Change Track Type (dropdown)" << std::endl;
        std::cout << "4. Toggle Debleed Checkbox" << std::endl;
        std::cout << "5. Set Number of Toms" << std::endl;
        std::cout << "6. Set Output Directory" << std::endl;
        std::cout << "0. Done" << std::endl;

        int choice = getIntInput("Choice", 0, 6, 0);

        if (choice == 0) {
            editing = false;
            continue;
        }

        if (choice == 1) {
            std::string filePath = stripQuotes(getFilePathFromUser("Enter track WAV file path"));
            if (filePath.empty()) {
                std::cout << "File path cannot be empty." << std::endl;
                waitForEnter();
                continue;
            }

            auto labels = buildTrackTypeChoices();
            std::cout << "\nSelect track type:" << std::endl;
            for (size_t i = 0; i < labels.size(); ++i) {
                std::cout << "  " << (i + 1) << ". " << labels[i] << std::endl;
            }

            int labelChoice = getIntInput("Type", 1, static_cast<int>(labels.size()), 1);
            std::string selectedLabel = labels[static_cast<size_t>(labelChoice - 1)];

            if (!canUseTrackLabel(selectedLabel)) {
                std::cout << "That track type is already assigned. Each type can only be used once." << std::endl;
                waitForEnter();
                continue;
            }

            const bool isOverhead = selectedLabel.rfind("Overhead", 0) == 0;
            const bool isRoom = selectedLabel.rfind("Room", 0) == 0;

            TrackAssignment assignment;
            assignment.filePath = filePath;
            assignment.trackLabel = selectedLabel;
            assignment.shouldDebleed = !(isOverhead || isRoom);
            assignment.analyzed = false;
            assignment.params = buildDefaultParamsForLabel(selectedLabel);

            sessionTracks.push_back(assignment);
            continue;
        }

        if (sessionTracks.empty()) {
            std::cout << "No tracks uploaded yet." << std::endl;
            waitForEnter();
            continue;
        }

        int trackIndex = getIntInput("Track #", 1, static_cast<int>(sessionTracks.size()), 1) - 1;
        auto& track = sessionTracks[static_cast<size_t>(trackIndex)];

        switch (choice) {
            case 2:
                sessionTracks.erase(sessionTracks.begin() + trackIndex);
                break;
            case 3: {
                auto labels = buildTrackTypeChoices();
                std::cout << "\nSelect new track type:" << std::endl;
                for (size_t i = 0; i < labels.size(); ++i) {
                    std::cout << "  " << (i + 1) << ". " << labels[i] << std::endl;
                }

                int newChoice = getIntInput("Type", 1, static_cast<int>(labels.size()), 1);
                std::string newLabel = labels[static_cast<size_t>(newChoice - 1)];

                if (newLabel != track.trackLabel && !canUseTrackLabel(newLabel)) {
                    std::cout << "That type is already assigned." << std::endl;
                    waitForEnter();
                    break;
                }

                track.trackLabel = newLabel;
                track.params = buildDefaultParamsForLabel(newLabel);
                track.analyzed = false;
                if (newLabel.rfind("Overhead", 0) == 0 || newLabel.rfind("Room", 0) == 0) {
                    track.shouldDebleed = false;
                }
                break;
            }
            case 4:
                track.shouldDebleed = !track.shouldDebleed;
                break;
            case 5: {
                int newTomCount = getIntInput("How many toms are you using?", 0, 10, tomCount);
                tomCount = newTomCount;
                const int previousTrackCount = static_cast<int>(sessionTracks.size());
                sessionTracks.erase(
                    std::remove_if(sessionTracks.begin(), sessionTracks.end(), [&](const TrackAssignment& t) {
                        if (t.trackLabel.rfind("Tom ", 0) != 0) {
                            return false;
                        }
                        int tomNumber = 0;
                        try {
                            tomNumber = std::stoi(t.trackLabel.substr(4));
                        } catch (...) {
                            return true;
                        }
                        return tomNumber > tomCount;
                    }),
                    sessionTracks.end()
                );
                if (static_cast<int>(sessionTracks.size()) != previousTrackCount) {
                    std::cout << "Removed tom assignments above Tom " << tomCount << "." << std::endl;
                    waitForEnter();
                }
                break;
            }
            case 6:
                outputFolder = stripQuotes(getFilePathFromUser("Enter output directory"));
                break;
        }
    }
}

DeBleedParameters DeBleedGUI::buildDefaultParamsForLabel(const std::string& label) const {
    DeBleedParameters params;

    if (label == "Kick") {
        params.drumType = DrumType::KICK;
        params.enableAIAssistDebleed = true;
        params.useExternalDemucsAI = false;
        params.demucsModel = "htdemucs";
        params.aiAssistStrength = 0.50f;
        params.enableAdaptiveFloorDebleed = true;
        params.adaptiveFloorStrength = 0.35f;
        params.debleedAmount = 0.35f;
        params.release = 0.08f;
        params.hold = 0.03f;
        params.rangeDB = -45.0f;
        params.threshold = -18.0f;
        params.ghostMode = false;
        params.suppressCymbals = true;
        params.suppressKick = false;
    } else if (label.rfind("Tom ", 0) == 0) {
        params.drumType = DrumType::TOMS;
        params.enableAIAssistDebleed = true;
        params.useExternalDemucsAI = false;
        params.demucsModel = "htdemucs";
        params.aiAssistStrength = 0.52f;
        params.enableAdaptiveFloorDebleed = true;
        params.adaptiveFloorStrength = 0.4f;
        params.debleedAmount = 0.45f;
        params.release = 0.12f;
        params.hold = 0.05f;
        params.rangeDB = -50.0f;
        params.threshold = -20.0f;
        params.ghostMode = false;
        params.suppressCymbals = true;
        params.suppressKick = false;
    } else {
        params.drumType = DrumType::SNARE;
        params.enableAIAssistDebleed = true;
        params.useExternalDemucsAI = false;
        params.demucsModel = "htdemucs";
        params.aiAssistStrength = 0.58f;
        params.enableAdaptiveFloorDebleed = true;
        params.adaptiveFloorStrength = 0.45f;
        params.debleedAmount = 0.55f;
        params.release = 0.12f;
        params.hold = 0.04f;
        params.rangeDB = -52.0f;
        params.threshold = -22.0f;
        params.ghostMode = (label == "Snare");
        params.suppressCymbals = true;
        params.suppressKick = false;
    }

    if (label.rfind("Overhead", 0) == 0 || label.rfind("Room", 0) == 0) {
        params.enableDynamicDebleed = false;
        params.enableAIAssistDebleed = false;
        params.useExternalDemucsAI = false;
        params.enableAdaptiveFloorDebleed = false;
        params.suppressCymbals = false;
        params.suppressKick = false;
        params.useKickReference = false;
        params.useOverheadReference = false;
    }

    return params;
}

void DeBleedGUI::applySessionProcessingToggles(DeBleedParameters& params) const {
    params.enableDynamicDebleed = sessionProcessingTypes.dynamicDebleed;
    params.enableAIAssistDebleed = sessionProcessingTypes.aiAssistDebleed;
    params.useExternalDemucsAI = sessionProcessingTypes.externalDemucsAI;
    params.demucsModel = "htdemucs";
    params.enableAdaptiveFloorDebleed = sessionProcessingTypes.adaptiveFloorDebleed;

    if (!sessionProcessingTypes.spectralFiltering) {
        params.suppressCymbals = false;
        params.suppressKick = false;
    }

    if (!sessionProcessingTypes.referenceSubtraction) {
        params.useKickReference = false;
        params.useOverheadReference = false;
    }
}

void DeBleedGUI::configureProcessingTypes() {
    bool editing = true;
    while (editing) {
        clearScreen();
        std::cout << "=== Debleed Processing Type Toggles ===" << std::endl;
        std::cout << "1. Dynamic Debleed (gate/envelope): " << (sessionProcessingTypes.dynamicDebleed ? "ON" : "OFF") << std::endl;
        std::cout << "2. Spectral Filtering: " << (sessionProcessingTypes.spectralFiltering ? "ON" : "OFF") << std::endl;
        std::cout << "3. Reference Subtraction: " << (sessionProcessingTypes.referenceSubtraction ? "ON" : "OFF") << std::endl;
        std::cout << "4. AI-Assisted Debleed Mask: " << (sessionProcessingTypes.aiAssistDebleed ? "ON" : "OFF") << std::endl;
        std::cout << "5. Adaptive Floor Debleed: " << (sessionProcessingTypes.adaptiveFloorDebleed ? "ON" : "OFF") << std::endl;
        std::cout << "6. External Demucs AI Bridge (optional): " << (sessionProcessingTypes.externalDemucsAI ? "ON" : "OFF") << std::endl;
        std::cout << "0. Done" << std::endl;

        int choice = getIntInput("Choice", 0, 6, 0);
        switch (choice) {
            case 1:
                sessionProcessingTypes.dynamicDebleed = !sessionProcessingTypes.dynamicDebleed;
                break;
            case 2:
                sessionProcessingTypes.spectralFiltering = !sessionProcessingTypes.spectralFiltering;
                break;
            case 3:
                sessionProcessingTypes.referenceSubtraction = !sessionProcessingTypes.referenceSubtraction;
                break;
            case 4:
                sessionProcessingTypes.aiAssistDebleed = !sessionProcessingTypes.aiAssistDebleed;
                break;
            case 5:
                sessionProcessingTypes.adaptiveFloorDebleed = !sessionProcessingTypes.adaptiveFloorDebleed;
                break;
            case 6:
                sessionProcessingTypes.externalDemucsAI = !sessionProcessingTypes.externalDemucsAI;
                break;
            case 0:
                editing = false;
                break;
        }
    }
}

void DeBleedGUI::analyzeSessionTracks() {
    if (sessionTracks.empty()) {
        std::cout << "No tracks uploaded yet." << std::endl;
        waitForEnter();
        return;
    }

    int tracksToAnalyze = 0;
    for (const auto& track : sessionTracks) {
        if (track.shouldDebleed) {
            tracksToAnalyze++;
        }
    }

    if (tracksToAnalyze == 0) {
        std::cout << "No tracks are checked for debleed. Enable at least one checkbox." << std::endl;
        waitForEnter();
        return;
    }

    const int kickIndex = findTrackByLabel("Kick");
    const int overheadLIndex = findTrackByLabel("Overhead L");
    const int overheadRIndex = findTrackByLabel("Overhead R");

    std::string kickPath = (kickIndex >= 0) ? sessionTracks[static_cast<size_t>(kickIndex)].filePath : "";
    std::string overheadPath;
    if (overheadLIndex >= 0) {
        overheadPath = sessionTracks[static_cast<size_t>(overheadLIndex)].filePath;
    } else if (overheadRIndex >= 0) {
        overheadPath = sessionTracks[static_cast<size_t>(overheadRIndex)].filePath;
    }

    std::mutex trackMutex;
    std::mutex outputMutex;
    std::atomic<int> analyzedCount(0);
    std::vector<std::thread> threads;

    auto renderProgress = [&]() {
        int done = analyzedCount.load();
        float normalized = static_cast<float>(done) / static_cast<float>(tracksToAnalyze);
        std::lock_guard<std::mutex> lock(outputMutex);
        std::cout << "\rAnalyzing: " << createProgressBar(normalized, 40)
                  << " " << done << "/" << tracksToAnalyze
                  << " (" << static_cast<int>(normalized * 100.0f) << "%)" << std::flush;
    };

    std::cout << "\nStarting multi-track analysis..." << std::endl;

    for (size_t i = 0; i < sessionTracks.size(); ++i) {
        if (!sessionTracks[i].shouldDebleed) {
            continue;
        }

        threads.emplace_back([&, i]() {
            try {
                const TrackAssignment localTrack = sessionTracks[i];

                DeBleedProcessor localProcessor;
                localProcessor.loadAudioFile(localTrack.filePath);

                DeBleedParameters params = buildDefaultParamsForLabel(localTrack.trackLabel);
                localProcessor.setParameters(params);

                if (!kickPath.empty() && localTrack.trackLabel != "Kick") {
                    try { localProcessor.loadKickReference(kickPath); } catch (...) {}
                }

                if (!overheadPath.empty() && localTrack.trackLabel.rfind("Overhead", 0) != 0) {
                    try { localProcessor.loadOverheadReference(overheadPath); } catch (...) {}
                }

                localProcessor.analyzeAudio();
                params = localProcessor.getParameters();

                if (!kickPath.empty() && localTrack.trackLabel != "Kick") {
                    params.useKickReference = true;
                }

                if (!overheadPath.empty() && localTrack.trackLabel.rfind("Overhead", 0) != 0) {
                    params.useOverheadReference = true;
                }

                applySessionProcessingToggles(params);

                {
                    std::lock_guard<std::mutex> lock(trackMutex);
                    sessionTracks[i].params = params;
                    sessionTracks[i].analyzed = true;
                }
            } catch (const std::exception& e) {
                std::lock_guard<std::mutex> lock(outputMutex);
                std::cout << "\nAnalysis failed for " << sessionTracks[i].trackLabel << ": " << e.what() << std::endl;
            }

            ++analyzedCount;
            renderProgress();
        });
    }

    for (auto& thread : threads) {
        thread.join();
    }

    std::cout << "\n\nAnalysis complete. Auto parameters are ready; use tweak if needed." << std::endl;
    waitForEnter();
}

void DeBleedGUI::tweakAnalyzedTrackParameters() {
    if (sessionTracks.empty()) {
        std::cout << "No tracks uploaded yet." << std::endl;
        waitForEnter();
        return;
    }

    bool editing = true;
    while (editing) {
        clearScreen();
        std::cout << "=== Tweak Auto Parameters ===" << std::endl;
        listSessionTracks();

        std::cout << "\nSelect track # to edit (0 to exit): ";
        int selected = 0;
        std::cin >> selected;

        if (std::cin.fail()) {
            if (std::cin.eof()) {
                editing = false;
                break;
            }
            std::cin.clear();
            std::cin.ignore(std::numeric_limits<std::streamsize>::max(), '\n');
            continue;
        }
        std::cin.ignore(std::numeric_limits<std::streamsize>::max(), '\n');

        if (selected == 0) {
            editing = false;
            continue;
        }

        if (selected < 1 || selected > static_cast<int>(sessionTracks.size())) {
            continue;
        }

        auto& track = sessionTracks[static_cast<size_t>(selected - 1)];
        if (!track.shouldDebleed) {
            std::cout << "This track is unchecked (passthrough). Enable debleed first to tweak." << std::endl;
            waitForEnter();
            continue;
        }

        bool trackEditing = true;
        while (trackEditing) {
            clearScreen();
            std::cout << "Editing: " << track.trackLabel << std::endl;
            std::cout << "1. Debleed Amount: " << track.params.debleedAmount << std::endl;
            std::cout << "2. Threshold (dB): " << track.params.threshold << std::endl;
            std::cout << "3. Range (dB): " << track.params.rangeDB << std::endl;
            std::cout << "4. Release: " << track.params.release << std::endl;
            std::cout << "5. Hold: " << track.params.hold << std::endl;
            std::cout << "6. Lookahead: " << track.params.lookahead << std::endl;
            std::cout << "7. Ghost Mode: " << (track.params.ghostMode ? "ON" : "OFF") << std::endl;
            std::cout << "8. Suppress Cymbals: " << (track.params.suppressCymbals ? "ON" : "OFF") << std::endl;
            std::cout << "9. Suppress Kick: " << (track.params.suppressKick ? "ON" : "OFF") << std::endl;
            std::cout << "10. Use Kick Reference: " << (track.params.useKickReference ? "ON" : "OFF") << std::endl;
            std::cout << "11. Use Overhead Reference: " << (track.params.useOverheadReference ? "ON" : "OFF") << std::endl;
            std::cout << "12. Dynamic Debleed: " << (track.params.enableDynamicDebleed ? "ON" : "OFF") << std::endl;
            std::cout << "13. AI-Assisted Debleed: " << (track.params.enableAIAssistDebleed ? "ON" : "OFF") << std::endl;
            std::cout << "14. AI Strength: " << track.params.aiAssistStrength << std::endl;
            std::cout << "15. Adaptive Floor Debleed: " << (track.params.enableAdaptiveFloorDebleed ? "ON" : "OFF") << std::endl;
            std::cout << "16. Adaptive Floor Strength: " << track.params.adaptiveFloorStrength << std::endl;
            std::cout << "17. External Demucs AI (if installed): " << (track.params.useExternalDemucsAI ? "ON" : "OFF") << std::endl;
            std::cout << "0. Back" << std::endl;

            int choice = getIntInput("Choice", 0, 17, 0);
            switch (choice) {
                case 1:
                    track.params.debleedAmount = getFloatInput("Debleed (0.0-1.0)", 0.0f, 1.0f, track.params.debleedAmount);
                    break;
                case 2:
                    track.params.threshold = getFloatInput("Threshold (-60 to 0 dB)", -60.0f, 0.0f, track.params.threshold);
                    break;
                case 3:
                    track.params.rangeDB = getFloatInput("Range (-80 to 0 dB)", -80.0f, 0.0f, track.params.rangeDB);
                    break;
                case 4:
                    track.params.release = getFloatInput("Release (0.0-1.0)", 0.0f, 1.0f, track.params.release);
                    break;
                case 5:
                    track.params.hold = getFloatInput("Hold (0.0-1.0)", 0.0f, 1.0f, track.params.hold);
                    break;
                case 6:
                    track.params.lookahead = getFloatInput("Lookahead (0.0-1.0)", 0.0f, 1.0f, track.params.lookahead);
                    break;
                case 7:
                    track.params.ghostMode = !track.params.ghostMode;
                    break;
                case 8:
                    track.params.suppressCymbals = !track.params.suppressCymbals;
                    break;
                case 9:
                    track.params.suppressKick = !track.params.suppressKick;
                    break;
                case 10:
                    track.params.useKickReference = !track.params.useKickReference;
                    break;
                case 11:
                    track.params.useOverheadReference = !track.params.useOverheadReference;
                    break;
                case 12:
                    track.params.enableDynamicDebleed = !track.params.enableDynamicDebleed;
                    break;
                case 13:
                    track.params.enableAIAssistDebleed = !track.params.enableAIAssistDebleed;
                    break;
                case 14:
                    track.params.aiAssistStrength = getFloatInput("AI Strength (0.0-1.0)", 0.0f, 1.0f, track.params.aiAssistStrength);
                    break;
                case 15:
                    track.params.enableAdaptiveFloorDebleed = !track.params.enableAdaptiveFloorDebleed;
                    break;
                case 16:
                    track.params.adaptiveFloorStrength = getFloatInput("Adaptive Floor Strength (0.0-1.0)", 0.0f, 1.0f, track.params.adaptiveFloorStrength);
                    break;
                case 17:
                    track.params.useExternalDemucsAI = !track.params.useExternalDemucsAI;
                    break;
                case 0:
                    trackEditing = false;
                    break;
            }
            track.analyzed = true;
        }
    }
}

void DeBleedGUI::processSessionTracks() {
    namespace fs = std::filesystem;

    if (sessionTracks.empty()) {
        std::cout << "No tracks uploaded yet." << std::endl;
        waitForEnter();
        return;
    }

    if (outputFolder.empty()) {
        outputFolder = stripQuotes(getFilePathFromUser("Enter output directory"));
    }

    if (outputFolder.empty()) {
        std::cout << "Output directory is required." << std::endl;
        waitForEnter();
        return;
    }

    fs::create_directories(outputFolder);

    bool needsAnalyze = false;
    for (const auto& track : sessionTracks) {
        if (track.shouldDebleed && !track.analyzed) {
            needsAnalyze = true;
            break;
        }
    }

    if (needsAnalyze) {
        std::cout << "Some tracks are not analyzed yet. Running analysis first..." << std::endl;
        analyzeSessionTracks();
    }

    const int kickIndex = findTrackByLabel("Kick");
    const int overheadLIndex = findTrackByLabel("Overhead L");
    const int overheadRIndex = findTrackByLabel("Overhead R");

    std::string kickPath = (kickIndex >= 0) ? sessionTracks[static_cast<size_t>(kickIndex)].filePath : "";
    std::string overheadPath;
    if (overheadLIndex >= 0) {
        overheadPath = sessionTracks[static_cast<size_t>(overheadLIndex)].filePath;
    } else if (overheadRIndex >= 0) {
        overheadPath = sessionTracks[static_cast<size_t>(overheadRIndex)].filePath;
    }

    std::atomic<int> processedCount(0);
    std::mutex outputMutex;
    std::vector<std::thread> threads;
    const int totalTracks = static_cast<int>(sessionTracks.size());

    auto renderProgress = [&]() {
        int done = processedCount.load();
        float normalized = static_cast<float>(done) / static_cast<float>(totalTracks);
        std::lock_guard<std::mutex> lock(outputMutex);
        std::cout << "\rProcessing: " << createProgressBar(normalized, 40)
                  << " " << done << "/" << totalTracks
                  << " (" << static_cast<int>(normalized * 100.0f) << "%)" << std::flush;
    };

    std::cout << "\nStarting parallel processing..." << std::endl;

    for (size_t i = 0; i < sessionTracks.size(); ++i) {
        threads.emplace_back([&, i]() {
            const TrackAssignment track = sessionTracks[i];
            try {
                DeBleedProcessor localProcessor;
                localProcessor.loadAudioFile(track.filePath);

                DeBleedParameters params = track.analyzed ? track.params : buildDefaultParamsForLabel(track.trackLabel);

                if (!track.shouldDebleed) {
                    params.bypass = true;
                }

                applySessionProcessingToggles(params);

                if (params.useKickReference && !kickPath.empty() && track.trackLabel != "Kick") {
                    try { localProcessor.loadKickReference(kickPath); } catch (...) {}
                }

                if (params.useOverheadReference && !overheadPath.empty() && track.trackLabel.rfind("Overhead", 0) != 0) {
                    try { localProcessor.loadOverheadReference(overheadPath); } catch (...) {}
                }

                localProcessor.setParameters(params);
                localProcessor.processAudio();

                fs::path inputPath(track.filePath);
                std::string suffix = track.shouldDebleed ? "_debleeded.wav" : "_passthrough.wav";
                fs::path outputPath = fs::path(outputFolder) / (inputPath.stem().string() + suffix);
                localProcessor.saveAudioFile(outputPath.string());
            } catch (const std::exception& e) {
                std::lock_guard<std::mutex> lock(outputMutex);
                std::cout << "\nFailed to process " << track.trackLabel << ": " << e.what() << std::endl;
            }

            ++processedCount;
            renderProgress();
        });
    }

    for (auto& thread : threads) {
        thread.join();
    }

    std::cout << "\n\nProcessing complete. Output written to: " << outputFolder << std::endl;
    waitForEnter();
}

