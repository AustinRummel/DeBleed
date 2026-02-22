#pragma once

#ifndef JUCE_MODAL_LOOPS_PERMITTED
#define JUCE_MODAL_LOOPS_PERMITTED 1
#endif

#include <juce_gui_extra/juce_gui_extra.h>
#include "DeBleedProcessor.h"
#include <vector>
#include <memory>
#include <atomic>
#include <mutex>

class DeBleedMainComponent : public juce::Component,
                             public juce::FileDragAndDropTarget,
                             private juce::Timer {
public:
    DeBleedMainComponent();
    ~DeBleedMainComponent() override;

    void paint(juce::Graphics& g) override;
    void resized() override;

    bool isInterestedInFileDrag(const juce::StringArray& files) override;
    void filesDropped(const juce::StringArray& files, int x, int y) override;

private:
    struct MasterTweakControl {
        juce::Label label;
        juce::TextEditor valueEditor;
        juce::Slider slider;
        float minValue = 0.0f;
        float maxValue = 1.0f;
        float defaultValue = 0.5f;
    };

    struct TrackEntry {
        juce::String filePath;
        juce::String trackType;
        bool shouldDebleed = true;
        bool analyzed = false;
        DeBleedParameters params;
    };

    class TrackRowComponent : public juce::Component {
    public:
        TrackRowComponent(int rowIndex,
                          std::function<void(int)> onRemove,
                          std::function<void(int)> onTweak,
                          std::function<void(int, const juce::String&)> onTypeChange,
                          std::function<void(int, bool)> onDebleedChange);

        void resized() override;
        void setFilePath(const juce::String& path);
        void setTrackTypeChoices(const juce::StringArray& choices, const juce::String& selected);
        void setDebleed(bool shouldDebleed);

    private:
        int index;
        juce::Label fileLabel;
        juce::ComboBox typeCombo;
        juce::ToggleButton debleedToggle;
        juce::TextButton tweakButton;
        juce::TextButton removeButton;
    };

    juce::Label titleLabel;

    juce::TextButton addTrackButton;
    juce::TextButton clearTracksButton;
    juce::TextButton chooseOutputButton;
    juce::TextButton analyzeButton;
    juce::TextButton processButton;

    juce::ToggleButton dynamicToggle;
    juce::ToggleButton spectralToggle;
    juce::ToggleButton referenceToggle;
    juce::ToggleButton aiToggle;
    juce::ToggleButton adaptiveToggle;
    juce::ToggleButton externalDemucsToggle;

    juce::Label tomCountLabel;
    juce::TextEditor tomCountEditor;

    juce::Label outputLabel;
    juce::Label dropHintLabel;
    juce::Label masterTweakLabel;

    double analyzeProgressValue = 0.0;
    double processProgressValue = 0.0;
    bool analyzeVisible = false;
    bool processVisible = false;
    juce::ProgressBar analyzeProgressBar;
    juce::ProgressBar processProgressBar;

    juce::Label statusLabel;

    juce::Viewport rowsViewport;
    juce::Component rowsContainer;

    std::vector<TrackEntry> tracks;
    std::vector<std::unique_ptr<TrackRowComponent>> rowComponents;
    std::vector<std::unique_ptr<MasterTweakControl>> masterTweakControls;

    std::atomic<bool> workerRunning { false };
    std::mutex trackMutex;

    juce::String outputDirectory;

    void timerCallback() override;

    int getTomCount() const;
    juce::StringArray buildTrackTypeChoices() const;
    void refreshRowsUI();
    void initialiseMasterTweaks();
    void applyMasterTweaks(DeBleedParameters& params) const;
    float applyCenteredMaster(float baseValue, float minValue, float maxValue, float centeredValue) const;

    void addTrackFile();
    void addTrackFiles(const juce::Array<juce::File>& files);
    void clearTracks();
    void chooseOutputDirectory();

    void onTrackTypeChanged(int rowIndex, const juce::String& newType);
    void onTrackDebleedChanged(int rowIndex, bool enabled);
    void removeTrackRow(int rowIndex);
    void tweakTrackAtRow(int rowIndex);

    DeBleedParameters buildDefaultParamsForType(const juce::String& type) const;
    void applyGlobalMethodToggles(DeBleedParameters& params) const;
    bool hasDuplicateTrackTypes() const;

    void runAnalyzeAll();
    void runProcessAll();
    void autoSelectMethodTogglesForBestResult();

    void appendStatus(const juce::String& message);

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(DeBleedMainComponent)
};
