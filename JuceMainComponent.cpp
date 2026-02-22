#include "JuceMainComponent.h"

#include <filesystem>
#include <regex>
#include <set>
#include <thread>

namespace {
constexpr int kRowHeight = 34;

juce::Typeface::Ptr tryLoadMontserratBoldTypefaceFromAssets() {
    const juce::File exeDir = juce::File::getSpecialLocation(juce::File::currentExecutableFile).getParentDirectory();
    const juce::File cwd = juce::File::getCurrentWorkingDirectory();

    const juce::File candidates[] = {
        exeDir.getParentDirectory().getChildFile("assets").getChildFile("fonts").getChildFile("Montserrat-Bold.ttf"),
        cwd.getChildFile("assets").getChildFile("fonts").getChildFile("Montserrat-Bold.ttf")
    };

    for (const auto& fontFile : candidates) {
        if (!fontFile.existsAsFile()) {
            continue;
        }

        juce::FileInputStream stream(fontFile);
        if (!stream.openedOk()) {
            continue;
        }

        juce::MemoryBlock fontData;
        stream.readIntoMemoryBlock(fontData);
        if (fontData.getSize() == 0) {
            continue;
        }

        if (auto typeface = juce::Typeface::createSystemTypefaceFor(fontData.getData(), fontData.getSize())) {
            return typeface;
        }
    }

    return {};
}

bool containsAnyToken(const juce::String& lowerName, std::initializer_list<const char*> tokens) {
    for (const auto* token : tokens) {
        if (lowerName.contains(token)) {
            return true;
        }
    }
    return false;
}

bool seemsLeftChannel(const juce::String& lowerName) {
    return containsAnyToken(lowerName, {" left", "_l", "-l", "(l)", " l ", "lft"});
}

bool seemsRightChannel(const juce::String& lowerName) {
    return containsAnyToken(lowerName, {" right", "_r", "-r", "(r)", " r ", "rgt"});
}

int extractTomNumber(const juce::String& lowerName) {
    const std::string name = lowerName.toStdString();
    const std::regex tomRegex(R"(tom\s*[-_ ]?\s*(1[0-6]|[1-9]))", std::regex::icase);
    std::smatch match;
    if (std::regex_search(name, match, tomRegex) && match.size() >= 2) {
        try {
            return std::stoi(match[1].str());
        } catch (...) {
            return -1;
        }
    }
    return -1;
}

juce::String inferTrackTypeFromFileName(const juce::String& fileName, const juce::StringArray& choices) {
    const juce::String lowerName = fileName.toLowerCase();
    const bool left = seemsLeftChannel(lowerName);
    const bool right = seemsRightChannel(lowerName);

    const bool isOverhead = containsAnyToken(lowerName, {"overhead", "oh " , " oh", "_oh", "-oh", "oh_", "oh-"});
    if (isOverhead) {
        if (right && choices.contains("Overhead R")) return "Overhead R";
        if (left && choices.contains("Overhead L")) return "Overhead L";
        if (choices.contains("Overhead L")) return "Overhead L";
    }

    const bool isRoom = containsAnyToken(lowerName, {"room", " rm", "rm ", "_rm", "-rm"});
    if (isRoom) {
        if (right && choices.contains("Room R")) return "Room R";
        if (left && choices.contains("Room L")) return "Room L";
        if (choices.contains("Room L")) return "Room L";
    }

    const int tomNumber = extractTomNumber(lowerName);
    if (tomNumber > 0) {
        const juce::String tomLabel = "Tom " + juce::String(tomNumber);
        if (choices.contains(tomLabel)) {
            return tomLabel;
        }
    }
    if (containsAnyToken(lowerName, {"tom", "rack", "floor"})) {
        for (const auto& choice : choices) {
            if (choice.startsWith("Tom ")) {
                return choice;
            }
        }
    }

    if (containsAnyToken(lowerName, {"kick", "bd", "bassdrum", "bass drum"}) && choices.contains("Kick")) {
        return "Kick";
    }
    if (containsAnyToken(lowerName, {"snare", "sd"}) && choices.contains("Snare")) {
        return "Snare";
    }
    if (containsAnyToken(lowerName, {"hihat", "hihat", "hi-hat", " hh", "hh ", "hat"}) && choices.contains("Hi-Hat")) {
        return "Hi-Hat";
    }

    if (choices.contains("Snare")) {
        return "Snare";
    }
    return choices.isEmpty() ? juce::String() : choices[0];
}

struct ParamControl {
    juce::Label label;
    juce::TextEditor valueEditor;
    juce::Slider slider;
    float minValue = 0.0f;
    float maxValue = 1.0f;

    void init(juce::Component& parent, const juce::String& name, float value, float minV, float maxV) {
        minValue = minV;
        maxValue = maxV;

        label.setText(name, juce::dontSendNotification);
        label.setJustificationType(juce::Justification::centredLeft);
        parent.addAndMakeVisible(label);

        valueEditor.setInputRestrictions(0, "-.0123456789");
        valueEditor.setText(juce::String(value, 4), juce::dontSendNotification);
        parent.addAndMakeVisible(valueEditor);

        slider.setRange(minValue, maxValue, 0.0001);
        slider.setValue(value, juce::dontSendNotification);
        slider.setSliderStyle(juce::Slider::LinearHorizontal);
        slider.setTextBoxStyle(juce::Slider::NoTextBox, false, 0, 0);
        slider.onValueChange = [this]() {
            valueEditor.setText(juce::String((float) slider.getValue(), 4), juce::dontSendNotification);
        };
        valueEditor.onTextChange = [this]() {
            const float parsed = valueEditor.getText().getFloatValue();
            slider.setValue(juce::jlimit(minValue, maxValue, parsed), juce::dontSendNotification);
        };

        parent.addAndMakeVisible(slider);
    }

    void setBounds(juce::Rectangle<int> area) {
        label.setBounds(area.removeFromTop(18));
        valueEditor.setBounds(area.removeFromTop(24));
        area.removeFromTop(2);
        slider.setBounds(area.removeFromTop(20));
    }

    float getValue() const {
        return (float) slider.getValue();
    }
};

class TweakDialogComponent : public juce::Component {
public:
    TweakDialogComponent(DeBleedParameters paramsIn)
        : params(paramsIn), applyButton("Apply"), cancelButton("Cancel") {
        auto addParam = [this](const juce::String& name, float value, float minV, float maxV) {
            auto control = std::make_unique<ParamControl>();
            control->init(*this, name, value, minV, maxV);
            controls.push_back(std::move(control));
        };

        addParam("Debleed Amount", params.debleedAmount, 0.0f, 1.0f);
        addParam("Threshold (dB)", params.threshold, -60.0f, 0.0f);
        addParam("Range (dB)", params.rangeDB, -80.0f, 0.0f);
        addParam("Release", params.release, 0.0f, 1.0f);
        addParam("Hold", params.hold, 0.0f, 1.0f);
        addParam("Lookahead", params.lookahead, 0.0f, 1.0f);
        addParam("AI Strength", params.aiAssistStrength, 0.0f, 1.0f);
        addParam("Adaptive Floor Strength", params.adaptiveFloorStrength, 0.0f, 1.0f);

        addAndMakeVisible(applyButton);
        addAndMakeVisible(cancelButton);

        applyButton.onClick = [this]() {
            params.debleedAmount = controls[0]->getValue();
            params.threshold = controls[1]->getValue();
            params.rangeDB = controls[2]->getValue();
            params.release = controls[3]->getValue();
            params.hold = controls[4]->getValue();
            params.lookahead = controls[5]->getValue();
            params.aiAssistStrength = controls[6]->getValue();
            params.adaptiveFloorStrength = controls[7]->getValue();

            if (auto* dw = findParentComponentOfClass<juce::DialogWindow>()) {
                dw->exitModalState(1);
            }
        };

        cancelButton.onClick = [this]() {
            if (auto* dw = findParentComponentOfClass<juce::DialogWindow>()) {
                dw->exitModalState(0);
            }
        };

        setSize(540, 560);
    }

    void resized() override {
        auto area = getLocalBounds().reduced(12);
        const int rowHeight = 70;
        for (auto& c : controls) {
            c->setBounds(area.removeFromTop(rowHeight));
            area.removeFromTop(4);
        }

        area.removeFromTop(8);
        auto buttons = area.removeFromTop(32);
        applyButton.setBounds(buttons.removeFromLeft(120));
        buttons.removeFromLeft(10);
        cancelButton.setBounds(buttons.removeFromLeft(120));
    }

    DeBleedParameters params;

private:
    std::vector<std::unique_ptr<ParamControl>> controls;
    juce::TextButton applyButton;
    juce::TextButton cancelButton;
};
}

DeBleedMainComponent::TrackRowComponent::TrackRowComponent(
    int rowIndex,
    std::function<void(int)> onRemove,
    std::function<void(int)> onTweak,
    std::function<void(int, const juce::String&)> onTypeChange,
    std::function<void(int, bool)> onDebleedChange)
    : index(rowIndex), tweakButton("T"), removeButton("Remove") {
    fileLabel.setJustificationType(juce::Justification::centredLeft);
    fileLabel.setFont(juce::FontOptions(12.5f, juce::Font::bold));
    addAndMakeVisible(fileLabel);

    typeCombo.onChange = [this, onTypeChange]() {
        onTypeChange(index, typeCombo.getText());
    };
    addAndMakeVisible(typeCombo);

    debleedToggle.setButtonText("Debleed");
    debleedToggle.onClick = [this, onDebleedChange]() {
        onDebleedChange(index, debleedToggle.getToggleState());
    };
    addAndMakeVisible(debleedToggle);

    tweakButton.setTooltip("Tweak parameters for this track");
    tweakButton.onClick = [this, onTweak]() { onTweak(index); };
    addAndMakeVisible(tweakButton);

    removeButton.onClick = [this, onRemove]() { onRemove(index); };
    addAndMakeVisible(removeButton);
}

void DeBleedMainComponent::TrackRowComponent::setFilePath(const juce::String& path) {
    fileLabel.setText(path, juce::dontSendNotification);
}

void DeBleedMainComponent::TrackRowComponent::setTrackTypeChoices(const juce::StringArray& choices, const juce::String& selected) {
    typeCombo.clear(juce::dontSendNotification);
    int id = 1;
    for (const auto& choice : choices) {
        typeCombo.addItem(choice, id++);
    }
    typeCombo.setText(selected, juce::dontSendNotification);
}

void DeBleedMainComponent::TrackRowComponent::setDebleed(bool shouldDebleed) {
    debleedToggle.setToggleState(shouldDebleed, juce::dontSendNotification);
}

void DeBleedMainComponent::TrackRowComponent::resized() {
    auto area = getLocalBounds().reduced(4, 2);
    auto removeArea = area.removeFromRight(90);
    auto tweakArea = area.removeFromRight(42);
    auto toggleArea = area.removeFromRight(110);
    auto typeArea = area.removeFromRight(185);

    removeButton.setBounds(removeArea);
    tweakButton.setBounds(tweakArea.reduced(3));
    debleedToggle.setBounds(toggleArea);
    typeCombo.setBounds(typeArea);
    fileLabel.setBounds(area);
}

DeBleedMainComponent::DeBleedMainComponent()
    : analyzeProgressBar(analyzeProgressValue),
      processProgressBar(processProgressValue) {
    if (auto montserratBold = tryLoadMontserratBoldTypefaceFromAssets()) {
        juce::LookAndFeel::getDefaultLookAndFeel().setDefaultSansSerifTypeface(montserratBold);
    } else {
        juce::LookAndFeel::getDefaultLookAndFeel().setDefaultSansSerifTypefaceName("Montserrat Bold");
    }

    titleLabel.setText("DeBleed", juce::dontSendNotification);
    titleLabel.setJustificationType(juce::Justification::centredLeft);
    titleLabel.setFont(juce::FontOptions(21.0f, juce::Font::bold));
    addAndMakeVisible(titleLabel);

    addTrackButton.setButtonText("Add Track(s)...");
    addTrackButton.onClick = [this]() { addTrackFile(); };
    addAndMakeVisible(addTrackButton);

    clearTracksButton.setButtonText("Clear");
    clearTracksButton.onClick = [this]() { clearTracks(); };
    addAndMakeVisible(clearTracksButton);

    chooseOutputButton.setButtonText("Output Folder...");
    chooseOutputButton.onClick = [this]() { chooseOutputDirectory(); };
    addAndMakeVisible(chooseOutputButton);

    analyzeButton.setButtonText("Analyze");
    analyzeButton.onClick = [this]() { runAnalyzeAll(); };
    addAndMakeVisible(analyzeButton);

    processButton.setButtonText("Process");
    processButton.onClick = [this]() { runProcessAll(); };
    addAndMakeVisible(processButton);

    dynamicToggle.setButtonText("Dynamic");
    dynamicToggle.setToggleState(true, juce::dontSendNotification);
    addAndMakeVisible(dynamicToggle);

    spectralToggle.setButtonText("Spectral");
    spectralToggle.setToggleState(true, juce::dontSendNotification);
    addAndMakeVisible(spectralToggle);

    referenceToggle.setButtonText("Reference");
    referenceToggle.setToggleState(true, juce::dontSendNotification);
    addAndMakeVisible(referenceToggle);

    aiToggle.setButtonText("AI Assist");
    aiToggle.setToggleState(true, juce::dontSendNotification);
    addAndMakeVisible(aiToggle);

    adaptiveToggle.setButtonText("Adaptive Floor");
    adaptiveToggle.setToggleState(false, juce::dontSendNotification);
    addAndMakeVisible(adaptiveToggle);

    externalDemucsToggle.setButtonText("External Demucs");
    externalDemucsToggle.setToggleState(true, juce::dontSendNotification);
    addAndMakeVisible(externalDemucsToggle);

    tomCountLabel.setText("Tom Count", juce::dontSendNotification);
    tomCountLabel.setJustificationType(juce::Justification::centredRight);
    addAndMakeVisible(tomCountLabel);

    tomCountEditor.setInputRestrictions(2, "0123456789");
    tomCountEditor.setText("3", juce::dontSendNotification);
    tomCountEditor.onReturnKey = [this]() {
        const int tomCount = getTomCount();
        tomCountEditor.setText(juce::String(tomCount), juce::dontSendNotification);
        refreshRowsUI();
    };
    tomCountEditor.onFocusLost = [this]() {
        const int tomCount = getTomCount();
        tomCountEditor.setText(juce::String(tomCount), juce::dontSendNotification);
        refreshRowsUI();
    };
    addAndMakeVisible(tomCountEditor);

    outputLabel.setText("Output: (not set)", juce::dontSendNotification);
    outputLabel.setJustificationType(juce::Justification::centredLeft);
    outputLabel.setFont(juce::FontOptions(13.0f, juce::Font::bold));
    addAndMakeVisible(outputLabel);

    dropHintLabel.setText("Drop WAV file(s) anywhere in this window to upload", juce::dontSendNotification);
    dropHintLabel.setJustificationType(juce::Justification::centredLeft);
    dropHintLabel.setFont(juce::FontOptions(12.5f, juce::Font::bold));
    addAndMakeVisible(dropHintLabel);

    masterTweakLabel.setText("Master Tweak", juce::dontSendNotification);
    masterTweakLabel.setJustificationType(juce::Justification::centredLeft);
    masterTweakLabel.setFont(juce::FontOptions(13.5f, juce::Font::bold));
    addAndMakeVisible(masterTweakLabel);

    initialiseMasterTweaks();

    addAndMakeVisible(analyzeProgressBar);
    addAndMakeVisible(processProgressBar);
    analyzeProgressBar.setVisible(false);
    processProgressBar.setVisible(false);
    analyzeProgressBar.setColour(juce::ProgressBar::foregroundColourId, juce::Colour(0xff4ea8de));
    processProgressBar.setColour(juce::ProgressBar::foregroundColourId, juce::Colour(0xff9d4edd));

    statusLabel.setText("Ready.", juce::dontSendNotification);
    statusLabel.setJustificationType(juce::Justification::centredLeft);
    statusLabel.setFont(juce::FontOptions(12.5f, juce::Font::bold));
    statusLabel.setColour(juce::Label::backgroundColourId, juce::Colours::black.withAlpha(0.25f));
    statusLabel.setColour(juce::Label::textColourId, juce::Colours::white.withAlpha(0.9f));
    addAndMakeVisible(statusLabel);

    rowsViewport.setViewedComponent(&rowsContainer, false);
    rowsViewport.setScrollBarsShown(true, false);
    addAndMakeVisible(rowsViewport);

    setSize(870, 570);
    startTimerHz(24);
}

DeBleedMainComponent::~DeBleedMainComponent() {
    stopTimer();
}

bool DeBleedMainComponent::isInterestedInFileDrag(const juce::StringArray& files) {
    for (const auto& file : files) {
        if (file.endsWithIgnoreCase(".wav")) {
            return true;
        }
    }
    return false;
}

void DeBleedMainComponent::filesDropped(const juce::StringArray& files, int, int) {
    juce::Array<juce::File> wavFiles;
    for (const auto& file : files) {
        juce::File f(file);
        if (f.existsAsFile() && f.hasFileExtension("wav")) {
            wavFiles.add(f);
        }
    }

    if (!wavFiles.isEmpty()) {
        addTrackFiles(wavFiles);
        appendStatus("Added " + juce::String(wavFiles.size()) + " file(s) from drag and drop.");
    }
}

void DeBleedMainComponent::paint(juce::Graphics& g) {
    juce::ColourGradient gradient(juce::Colour(0xff1a1b26), 0, 0,
                                  juce::Colour(0xff0f1117), 0, (float) getHeight(), false);
    g.setGradientFill(gradient);
    g.fillAll();

    g.setColour(juce::Colours::white.withAlpha(0.06f));
    g.fillRoundedRectangle(getLocalBounds().toFloat().reduced(8.0f), 10.0f);

    g.setColour(juce::Colour(0xfff08c00));
    g.fillRect(10, 10, 4, 28);

    auto panel = getLocalBounds().reduced(20);
    const int statusBarHeight = 28;
    const int panelBaseHeight = 170;
    const int panelExtraHeight = 20;
    const int panelTop = juce::jmax(0, getHeight() - (panelBaseHeight + statusBarHeight + panelExtraHeight));
    panel.removeFromTop(panelTop);
    g.setColour(juce::Colours::white.withAlpha(0.05f));
    g.fillRoundedRectangle(panel.toFloat(), 8.0f);
    g.setColour(juce::Colours::white.withAlpha(0.10f));
    g.drawRoundedRectangle(panel.toFloat(), 8.0f, 1.0f);

    auto statusRect = statusLabel.getBounds().toFloat();
    g.setColour(juce::Colours::black.withAlpha(0.30f));
    g.fillRoundedRectangle(statusRect, 7.0f);
    g.setColour(juce::Colours::white.withAlpha(0.12f));
    g.drawRoundedRectangle(statusRect, 7.0f, 1.0f);
}

void DeBleedMainComponent::resized() {
    auto area = getLocalBounds().reduced(12);
    constexpr int contentLeftPad = 2;
    constexpr int contentRightPad = 2;

    auto top = area.removeFromTop(30);
    top.removeFromLeft(contentLeftPad);
    titleLabel.setBounds(top.removeFromLeft(194));
    addTrackButton.setBounds(top.removeFromLeft(120).reduced(2, 2));
    clearTracksButton.setBounds(top.removeFromLeft(78).reduced(2, 2));
    chooseOutputButton.setBounds(top.removeFromLeft(134).reduced(2, 2));
    analyzeButton.setBounds(top.removeFromLeft(88).reduced(2, 2));
    processButton.setBounds(top.removeFromLeft(90).reduced(2, 2));

    area.removeFromTop(4);

    auto toggles = area.removeFromTop(24);
    toggles.removeFromLeft(contentLeftPad);
    dynamicToggle.setBounds(toggles.removeFromLeft(86));
    spectralToggle.setBounds(toggles.removeFromLeft(86));
    referenceToggle.setBounds(toggles.removeFromLeft(96));
    aiToggle.setBounds(toggles.removeFromLeft(78));
    adaptiveToggle.setBounds(toggles.removeFromLeft(112));
    externalDemucsToggle.setBounds(toggles.removeFromLeft(148));
    toggles.removeFromLeft(6);
    tomCountLabel.setBounds(toggles.removeFromLeft(72));
    tomCountEditor.setBounds(toggles.removeFromLeft(42).reduced(0, 2));

    area.removeFromTop(4);
    auto outputRow = area.removeFromTop(20);
    outputRow.removeFromLeft(contentLeftPad);
    outputRow.removeFromRight(contentRightPad);
    outputLabel.setBounds(outputRow);

    auto dropRow = area.removeFromTop(18);
    dropRow.removeFromLeft(contentLeftPad);
    dropRow.removeFromRight(contentRightPad);
    dropHintLabel.setBounds(dropRow);

    area.removeFromTop(4);
    auto analyzeRow = area.removeFromTop(18);
    analyzeRow.removeFromLeft(contentLeftPad);
    analyzeRow.removeFromRight(contentRightPad);
    analyzeProgressBar.setBounds(analyzeRow);
    area.removeFromTop(2);
    auto processRow = area.removeFromTop(18);
    processRow.removeFromLeft(contentLeftPad);
    processRow.removeFromRight(contentRightPad);
    processProgressBar.setBounds(processRow);

    area.removeFromTop(8);

    auto statusRow = area.removeFromBottom(28);
    statusRow.removeFromLeft(contentLeftPad);
    statusRow.removeFromRight(contentRightPad);
    statusLabel.setBounds(statusRow.reduced(1, 1));

    area.removeFromBottom(6);

    auto masterArea = area.removeFromBottom(142);
    masterArea.removeFromLeft(contentLeftPad);
    masterArea.removeFromRight(contentRightPad);
    auto masterLabelArea = masterArea.removeFromTop(18);
    masterLabelArea.translate(8, 0);
    masterTweakLabel.setBounds(masterLabelArea);
    masterArea.removeFromTop(2);

    auto leftColumn = masterArea.removeFromLeft(masterArea.getWidth() / 2).reduced(2, 2);
    auto rightColumn = masterArea.reduced(2, 2);

    const int rowHeight = 28;
    for (int i = 0; i < (int) masterTweakControls.size(); ++i) {
        auto& control = masterTweakControls[(size_t) i];
        auto& column = i < 4 ? leftColumn : rightColumn;
        auto row = column.removeFromTop(rowHeight);

        auto labelArea = row.removeFromLeft(120);
        labelArea.translate(8, 0);
        control->label.setBounds(labelArea);

        auto valueArea = row.removeFromRight(58);
        control->valueEditor.setBounds(valueArea.reduced(4, 2));
        control->slider.setBounds(row.reduced(0, 6));
    }

    area.removeFromBottom(4);

    area.removeFromLeft(contentLeftPad);
    area.removeFromRight(contentRightPad);
    rowsViewport.setBounds(area);

    rowsContainer.setBounds(0, 0, rowsViewport.getWidth() - 12,
                            juce::jmax(kRowHeight * static_cast<int>(rowComponents.size()) + 8, rowsViewport.getHeight()));

    int y = 4;
    for (auto& row : rowComponents) {
        row->setBounds(0, y, rowsContainer.getWidth(), kRowHeight);
        y += kRowHeight;
    }
}

void DeBleedMainComponent::timerCallback() {
    analyzeProgressBar.setVisible(analyzeVisible);
    processProgressBar.setVisible(processVisible);
    analyzeProgressBar.repaint();
    processProgressBar.repaint();
}

juce::StringArray DeBleedMainComponent::buildTrackTypeChoices() const {
    juce::StringArray choices;
    choices.add("Snare");
    choices.add("Kick");
    choices.add("Hi-Hat");
    choices.add("Room L");
    choices.add("Room R");
    choices.add("Overhead L");
    choices.add("Overhead R");

    const int tomCount = getTomCount();
    for (int i = 1; i <= tomCount; ++i) {
        choices.add("Tom " + juce::String(i));
    }

    return choices;
}

int DeBleedMainComponent::getTomCount() const {
    const int parsed = tomCountEditor.getText().getIntValue();
    if (parsed <= 0) {
        return 3;
    }
    return juce::jlimit(1, 16, parsed);
}

void DeBleedMainComponent::initialiseMasterTweaks() {
    const struct {
        const char* name;
        float minValue;
        float maxValue;
    } definitions[] = {
        { "Debleed Amount", 0.0f, 1.0f },
        { "Threshold (dB)", -60.0f, 0.0f },
        { "Range (dB)", -80.0f, 0.0f },
        { "Release", 0.0f, 1.0f },
        { "Hold", 0.0f, 1.0f },
        { "Lookahead", 0.0f, 1.0f },
        { "AI Strength", 0.0f, 1.0f },
        { "Adaptive Strength", 0.0f, 1.0f }
    };

    for (const auto& definition : definitions) {
        auto control = std::make_unique<MasterTweakControl>();
        control->minValue = definition.minValue;
        control->maxValue = definition.maxValue;

        control->label.setText(definition.name, juce::dontSendNotification);
        control->label.setJustificationType(juce::Justification::centredLeft);
        control->label.setColour(juce::Label::textColourId, juce::Colours::white.withAlpha(0.88f));
        control->label.setFont(juce::FontOptions(13.0f, juce::Font::bold));
        addAndMakeVisible(control->label);

        control->valueEditor.setInputRestrictions(0, "-.0123456789");
        control->valueEditor.setText(juce::String(control->defaultValue, 3), juce::dontSendNotification);
        control->valueEditor.setColour(juce::TextEditor::backgroundColourId, juce::Colours::black.withAlpha(0.22f));
        control->valueEditor.setColour(juce::TextEditor::textColourId, juce::Colours::white.withAlpha(0.92f));
        control->valueEditor.setColour(juce::TextEditor::outlineColourId, juce::Colours::white.withAlpha(0.10f));
        addAndMakeVisible(control->valueEditor);

        control->slider.setSliderStyle(juce::Slider::LinearHorizontal);
        control->slider.setTextBoxStyle(juce::Slider::NoTextBox, false, 0, 0);
        control->slider.setRange(0.0, 1.0, 0.0001);
        control->slider.setDoubleClickReturnValue(true, control->defaultValue, juce::dontSendNotification);
        control->slider.setValue(control->defaultValue, juce::dontSendNotification);
        control->slider.setColour(juce::Slider::trackColourId, juce::Colours::white.withAlpha(0.20f));
        control->slider.setColour(juce::Slider::backgroundColourId, juce::Colours::white.withAlpha(0.10f));
        control->slider.setColour(juce::Slider::thumbColourId, juce::Colour(0xfff08c00));

        control->slider.onValueChange = [c = control.get()]() {
            c->valueEditor.setText(juce::String((float) c->slider.getValue(), 3), juce::dontSendNotification);
        };

        control->valueEditor.onTextChange = [c = control.get()]() {
            const float parsed = c->valueEditor.getText().getFloatValue();
            c->slider.setValue(juce::jlimit(0.0f, 1.0f, parsed), juce::dontSendNotification);
        };

        addAndMakeVisible(control->slider);

        masterTweakControls.push_back(std::move(control));
    }
}

float DeBleedMainComponent::applyCenteredMaster(float baseValue, float minValue, float maxValue, float centeredValue) const {
    const float clamped = juce::jlimit(0.0f, 1.0f, centeredValue);
    const float amount = std::abs(clamped - 0.5f) * 2.0f;

    if (clamped > 0.5f) {
        return baseValue + (maxValue - baseValue) * amount;
    }
    if (clamped < 0.5f) {
        return baseValue - (baseValue - minValue) * amount;
    }
    return baseValue;
}

void DeBleedMainComponent::applyMasterTweaks(DeBleedParameters& params) const {
    if (masterTweakControls.size() < 8) {
        return;
    }

    params.debleedAmount = applyCenteredMaster(params.debleedAmount, 0.0f, 1.0f,
                                               (float) masterTweakControls[0]->slider.getValue());
    params.threshold = applyCenteredMaster(params.threshold, -60.0f, 0.0f,
                                           (float) masterTweakControls[1]->slider.getValue());
    params.rangeDB = applyCenteredMaster(params.rangeDB, -80.0f, 0.0f,
                                         (float) masterTweakControls[2]->slider.getValue());
    params.release = applyCenteredMaster(params.release, 0.0f, 1.0f,
                                         (float) masterTweakControls[3]->slider.getValue());
    params.hold = applyCenteredMaster(params.hold, 0.0f, 1.0f,
                                      (float) masterTweakControls[4]->slider.getValue());
    params.lookahead = applyCenteredMaster(params.lookahead, 0.0f, 1.0f,
                                           (float) masterTweakControls[5]->slider.getValue());
    params.aiAssistStrength = applyCenteredMaster(params.aiAssistStrength, 0.0f, 1.0f,
                                                  (float) masterTweakControls[6]->slider.getValue());
    params.adaptiveFloorStrength = applyCenteredMaster(params.adaptiveFloorStrength, 0.0f, 1.0f,
                                                       (float) masterTweakControls[7]->slider.getValue());
}

bool DeBleedMainComponent::hasDuplicateTrackTypes() const {
    juce::StringArray seen;
    for (const auto& track : tracks) {
        if (!track.shouldDebleed) {
            continue;
        }
        if (seen.contains(track.trackType)) {
            return true;
        }
        seen.add(track.trackType);
    }
    return false;
}

void DeBleedMainComponent::refreshRowsUI() {
    const auto choices = buildTrackTypeChoices();

    rowComponents.clear();
    for (int i = 0; i < static_cast<int>(tracks.size()); ++i) {
        auto row = std::make_unique<TrackRowComponent>(
            i,
            [this](int rowIndex) { removeTrackRow(rowIndex); },
            [this](int rowIndex) { tweakTrackAtRow(rowIndex); },
            [this](int rowIndex, const juce::String& type) { onTrackTypeChanged(rowIndex, type); },
            [this](int rowIndex, bool enabled) { onTrackDebleedChanged(rowIndex, enabled); });

        row->setFilePath(juce::File(tracks[(size_t)i].filePath).getFileName());
        row->setTrackTypeChoices(choices, tracks[(size_t)i].trackType);
        row->setDebleed(tracks[(size_t)i].shouldDebleed);
        rowsContainer.addAndMakeVisible(*row);
        rowComponents.push_back(std::move(row));
    }

    resized();
    repaint();
}

void DeBleedMainComponent::addTrackFile() {
    juce::FileChooser chooser("Select drum track WAV(s)", {}, "*.wav");
    if (!chooser.browseForMultipleFilesToOpen()) {
        return;
    }

    addTrackFiles(chooser.getResults());
}

void DeBleedMainComponent::addTrackFiles(const juce::Array<juce::File>& files) {
    juce::File firstSelectedTrackDirectory;

    int highestAssignedTom = 0;
    for (const auto& track : tracks) {
        if (track.trackType.startsWith("Tom ")) {
            highestAssignedTom = juce::jmax(highestAssignedTom, track.trackType.fromFirstOccurrenceOf("Tom ", false, false).getIntValue());
        }
    }

    int incomingTomLikeCount = 0;
    int incomingExplicitTomMax = 0;
    for (const auto& file : files) {
        if (!file.existsAsFile() || !file.hasFileExtension("wav")) {
            continue;
        }

        const auto lowerName = file.getFileNameWithoutExtension().toLowerCase();
        const int explicitTom = extractTomNumber(lowerName);
        if (explicitTom > 0) {
            ++incomingTomLikeCount;
            incomingExplicitTomMax = juce::jmax(incomingExplicitTomMax, explicitTom);
            continue;
        }

        if (containsAnyToken(lowerName, {"tom", "rack", "floor"})) {
            ++incomingTomLikeCount;
        }
    }

    const int requiredTomCount = juce::jmin(
        16,
        juce::jmax(
            juce::jmax(getTomCount(), highestAssignedTom),
            juce::jmax(incomingExplicitTomMax, highestAssignedTom + incomingTomLikeCount)));
    tomCountEditor.setText(juce::String(requiredTomCount), juce::dontSendNotification);

    auto choices = buildTrackTypeChoices();

    std::set<int> usedTomNumbers;
    for (const auto& track : tracks) {
        if (track.trackType.startsWith("Tom ")) {
            usedTomNumbers.insert(track.trackType.fromFirstOccurrenceOf("Tom ", false, false).getIntValue());
        }
    }

    int nextTomNumber = highestAssignedTom + 1;
    int maxTomChoice = 0;
    for (const auto& choice : choices) {
        if (choice.startsWith("Tom ")) {
            maxTomChoice = juce::jmax(maxTomChoice, choice.fromFirstOccurrenceOf("Tom ", false, false).getIntValue());
        }
    }
    if (nextTomNumber <= 0) {
        nextTomNumber = 1;
    }

    for (const auto& file : files) {
        if (!file.existsAsFile() || !file.hasFileExtension("wav")) {
            continue;
        }

        if (!firstSelectedTrackDirectory.exists()) {
            firstSelectedTrackDirectory = file.getParentDirectory();
        }

        TrackEntry entry;
        entry.filePath = file.getFullPathName();
        entry.trackType = inferTrackTypeFromFileName(file.getFileNameWithoutExtension(), choices);

        const auto lowerName = file.getFileNameWithoutExtension().toLowerCase();
        const int explicitTomNumber = extractTomNumber(lowerName);
        const bool isTomLike = explicitTomNumber > 0 || containsAnyToken(lowerName, {"tom", "rack", "floor"}) || entry.trackType.startsWith("Tom ");
        if (isTomLike && maxTomChoice > 0) {
            int assignedTom = explicitTomNumber;

            if (assignedTom <= 0 || usedTomNumbers.find(assignedTom) != usedTomNumbers.end()) {
                while (usedTomNumbers.find(nextTomNumber) != usedTomNumbers.end() && nextTomNumber <= maxTomChoice) {
                    ++nextTomNumber;
                }

                if (nextTomNumber <= maxTomChoice) {
                    assignedTom = nextTomNumber;
                    ++nextTomNumber;
                } else {
                    assignedTom = maxTomChoice;
                }
            }

            assignedTom = juce::jlimit(1, maxTomChoice, assignedTom);
            usedTomNumbers.insert(assignedTom);
            entry.trackType = "Tom " + juce::String(assignedTom);
        }

        entry.shouldDebleed = !(entry.trackType.startsWith("Overhead") || entry.trackType.startsWith("Room"));
        entry.analyzed = false;
        entry.params = buildDefaultParamsForType(entry.trackType);

        tracks.push_back(entry);
    }

    if (firstSelectedTrackDirectory.exists()) {
        const auto autoOutputDir = firstSelectedTrackDirectory.getChildFile("DeBled");
        outputDirectory = autoOutputDir.getFullPathName();
        outputLabel.setText("Output: " + outputDirectory + " (auto)", juce::dontSendNotification);
        appendStatus("Output folder auto-set to DeBled in selected track directory.");
    }

    refreshRowsUI();
}

void DeBleedMainComponent::clearTracks() {
    tracks.clear();
    analyzeProgressValue = 0.0;
    processProgressValue = 0.0;
    analyzeVisible = false;
    processVisible = false;
    refreshRowsUI();
    appendStatus("Tracks cleared.");
}

void DeBleedMainComponent::chooseOutputDirectory() {
    if (tracks.empty()) {
        appendStatus("Output folder is automatic. Add track(s) to set it.");
        return;
    }

    juce::File firstTrack(tracks.front().filePath);
    if (!firstTrack.existsAsFile()) {
        appendStatus("Output folder is automatic. Add track(s) to set it.");
        return;
    }

    const auto autoOutputDir = firstTrack.getParentDirectory().getChildFile("DeBled");
    outputDirectory = autoOutputDir.getFullPathName();
    outputLabel.setText("Output: " + outputDirectory + " (auto)", juce::dontSendNotification);
    appendStatus("Output folder is automatic and set to DeBled in track directory.");
}

void DeBleedMainComponent::onTrackTypeChanged(int rowIndex, const juce::String& newType) {
    if (rowIndex < 0 || rowIndex >= (int) tracks.size()) {
        return;
    }

    auto& track = tracks[(size_t) rowIndex];
    track.trackType = newType;
    track.params = buildDefaultParamsForType(newType);
    track.analyzed = false;

    if (newType.startsWith("Overhead") || newType.startsWith("Room")) {
        track.shouldDebleed = false;
    }

    refreshRowsUI();
}

void DeBleedMainComponent::onTrackDebleedChanged(int rowIndex, bool enabled) {
    if (rowIndex < 0 || rowIndex >= (int) tracks.size()) {
        return;
    }
    tracks[(size_t) rowIndex].shouldDebleed = enabled;
}

void DeBleedMainComponent::removeTrackRow(int rowIndex) {
    if (rowIndex < 0 || rowIndex >= (int) tracks.size()) {
        return;
    }

    tracks.erase(tracks.begin() + rowIndex);
    refreshRowsUI();
}

void DeBleedMainComponent::tweakTrackAtRow(int rowIndex) {
    if (rowIndex < 0 || rowIndex >= (int) tracks.size()) {
        return;
    }

    auto params = tracks[(size_t) rowIndex].params;
    auto* tweakUI = new TweakDialogComponent(params);

    juce::DialogWindow::LaunchOptions options;
    options.content.setOwned(tweakUI);
    options.dialogTitle = "Tweak " + tracks[(size_t) rowIndex].trackType + " Parameters";
    options.dialogBackgroundColour = juce::Colour(0xff14151f);
    options.escapeKeyTriggersCloseButton = true;
    options.useNativeTitleBar = true;
    options.resizable = false;

    const int result = options.runModal();
    if (result == 1) {
        tracks[(size_t) rowIndex].params = tweakUI->params;
        tracks[(size_t) rowIndex].analyzed = true;
        appendStatus("Tweaked: " + tracks[(size_t) rowIndex].trackType);
    }
}

DeBleedParameters DeBleedMainComponent::buildDefaultParamsForType(const juce::String& type) const {
    DeBleedParameters params;

    if (type == "Kick") {
        params.drumType = DrumType::KICK;
        params.enableAIAssistDebleed = true;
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
    } else if (type.startsWith("Tom ")) {
        params.drumType = DrumType::TOMS;
        params.enableAIAssistDebleed = true;
        params.aiAssistStrength = 0.52f;
        params.enableAdaptiveFloorDebleed = true;
        params.adaptiveFloorStrength = 0.40f;
        params.debleedAmount = 0.45f;
        params.release = 0.12f;
        params.hold = 0.05f;
        params.rangeDB = -50.0f;
        params.threshold = -20.0f;
        params.suppressCymbals = true;
    } else if (type == "Snare") {
        params.drumType = DrumType::SNARE;
        params.enableAIAssistDebleed = true;
        params.aiAssistStrength = 0.48f;
        params.enableAdaptiveFloorDebleed = true;
        params.adaptiveFloorStrength = 0.34f;
        params.debleedAmount = 0.44f;
        params.release = 0.12f;
        params.hold = 0.04f;
        params.rangeDB = -46.0f;
        params.threshold = -19.0f;
        params.ghostMode = true;
        params.suppressCymbals = true;
    } else {
        params.drumType = DrumType::SNARE;
        params.enableAIAssistDebleed = true;
        params.aiAssistStrength = 0.58f;
        params.enableAdaptiveFloorDebleed = true;
        params.adaptiveFloorStrength = 0.45f;
        params.debleedAmount = 0.55f;
        params.release = 0.12f;
        params.hold = 0.04f;
        params.rangeDB = -52.0f;
        params.threshold = -22.0f;
        params.ghostMode = false;
        params.suppressCymbals = true;
    }

    if (type.startsWith("Overhead") || type.startsWith("Room")) {
        params.enableDynamicDebleed = false;
        params.enableAIAssistDebleed = false;
        params.useExternalDemucsAI = false;
        params.enableAdaptiveFloorDebleed = false;
        params.suppressCymbals = false;
        params.suppressKick = false;
        params.useKickReference = false;
        params.useOverheadReference = false;
    }

    params.demucsModel = "htdemucs";
    return params;
}

void DeBleedMainComponent::applyGlobalMethodToggles(DeBleedParameters& params) const {
    params.enableDynamicDebleed = dynamicToggle.getToggleState();
    params.enableAIAssistDebleed = aiToggle.getToggleState();
    params.useExternalDemucsAI = externalDemucsToggle.getToggleState();
    params.enableAdaptiveFloorDebleed = adaptiveToggle.getToggleState();
    params.demucsModel = "htdemucs";

    if (!spectralToggle.getToggleState()) {
        params.suppressCymbals = false;
        params.suppressKick = false;
    }

    if (!referenceToggle.getToggleState()) {
        params.useKickReference = false;
        params.useOverheadReference = false;
    }
}

void DeBleedMainComponent::autoSelectMethodTogglesForBestResult() {
    bool hasKick = false;
    bool hasOverhead = false;
    bool hasCloseMic = false;

    for (const auto& track : tracks) {
        if (!track.shouldDebleed) {
            continue;
        }

        if (track.trackType == "Kick") {
            hasKick = true;
        }
        if (track.trackType == "Overhead L" || track.trackType == "Overhead R") {
            hasOverhead = true;
        }
        if (!track.trackType.startsWith("Overhead") && !track.trackType.startsWith("Room")) {
            hasCloseMic = true;
        }
    }

    const juce::File cwd = juce::File::getCurrentWorkingDirectory();
    const juce::File exeDir = juce::File::getSpecialLocation(juce::File::currentExecutableFile).getParentDirectory();
    const bool hasDemucsPython = cwd.getChildFile(".venv").getChildFile("Scripts").getChildFile("python.exe").existsAsFile()
                               || exeDir.getChildFile(".venv").getChildFile("Scripts").getChildFile("python.exe").existsAsFile();

    dynamicToggle.setToggleState(true, juce::dontSendNotification);
    spectralToggle.setToggleState(true, juce::dontSendNotification);
    aiToggle.setToggleState(true, juce::dontSendNotification);
    adaptiveToggle.setToggleState(hasCloseMic, juce::dontSendNotification);
    referenceToggle.setToggleState(hasKick || hasOverhead, juce::dontSendNotification);
    externalDemucsToggle.setToggleState(hasDemucsPython, juce::dontSendNotification);
}

void DeBleedMainComponent::runAnalyzeAll() {
    if (workerRunning.exchange(true)) {
        appendStatus("Another operation is already running.");
        return;
    }

    if (tracks.empty()) {
        appendStatus("No tracks loaded.");
        workerRunning = false;
        return;
    }

    if (hasDuplicateTrackTypes()) {
        appendStatus("Error: duplicate track types exist. Fix dropdowns before analyze.");
        juce::AlertWindow::showMessageBoxAsync(juce::MessageBoxIconType::WarningIcon,
                                               "Duplicate track type",
                                               "Multiple enabled tracks share the same track type. Fix duplicates before Analyze.");
        workerRunning = false;
        return;
    }

    analyzeProgressValue = 0.0;
    processProgressValue = 0.0;
    analyzeVisible = true;
    processVisible = false;

    std::thread([this]() {
        std::vector<int> indices;
        {
            std::lock_guard<std::mutex> lock(trackMutex);
            for (int i = 0; i < (int) tracks.size(); ++i) {
                if (tracks[(size_t) i].shouldDebleed) {
                    indices.push_back(i);
                }
            }
        }

        if (indices.empty()) {
            juce::MessageManager::callAsync([this]() {
                appendStatus("No tracks enabled for debleed.");
                analyzeVisible = false;
                workerRunning = false;
            });
            return;
        }

        juce::String kickPath;
        juce::String overheadPath;
        {
            std::lock_guard<std::mutex> lock(trackMutex);
            for (const auto& track : tracks) {
                if (track.trackType == "Kick") {
                    kickPath = track.filePath;
                }
                if (overheadPath.isEmpty() && (track.trackType == "Overhead L" || track.trackType == "Overhead R")) {
                    overheadPath = track.filePath;
                }
            }
        }

        std::atomic<int> done { 0 };
        std::vector<std::thread> workers;

        for (int idx : indices) {
            workers.emplace_back([this, idx, kickPath, overheadPath, &done, total = (int) indices.size()]() {
                try {
                    TrackEntry localTrack;
                    {
                        std::lock_guard<std::mutex> lock(trackMutex);
                        localTrack = tracks[(size_t) idx];
                    }

                    DeBleedProcessor processor;
                    processor.loadAudioFile(localTrack.filePath.toStdString());

                    auto params = localTrack.params;
                    applyGlobalMethodToggles(params);
                    applyMasterTweaks(params);
                    processor.setParameters(params);

                    if (!kickPath.isEmpty() && localTrack.trackType != "Kick") {
                        try { processor.loadKickReference(kickPath.toStdString()); } catch (...) {}
                    }
                    if (!overheadPath.isEmpty() && !localTrack.trackType.startsWith("Overhead")) {
                        try { processor.loadOverheadReference(overheadPath.toStdString()); } catch (...) {}
                    }

                    processor.analyzeAudio();
                    params = processor.getParameters();
                    applyGlobalMethodToggles(params);

                    {
                        std::lock_guard<std::mutex> lock(trackMutex);
                        tracks[(size_t) idx].params = params;
                        tracks[(size_t) idx].analyzed = true;
                    }
                } catch (...) {
                }

                const int finished = ++done;
                analyzeProgressValue = (double) finished / (double) total;
            });
        }

        for (auto& worker : workers) {
            worker.join();
        }

        juce::MessageManager::callAsync([this]() {
            autoSelectMethodTogglesForBestResult();
            appendStatus("Analysis complete. Auto-selected best method toggles for this track set.");
            analyzeVisible = false;
            refreshRowsUI();
            workerRunning = false;
        });
    }).detach();
}

void DeBleedMainComponent::runProcessAll() {
    if (workerRunning.exchange(true)) {
        appendStatus("Another operation is already running.");
        return;
    }

    if (tracks.empty()) {
        appendStatus("No tracks loaded.");
        workerRunning = false;
        return;
    }

    if (hasDuplicateTrackTypes()) {
        appendStatus("Error: duplicate track types exist. Fix dropdowns before process.");
        juce::AlertWindow::showMessageBoxAsync(juce::MessageBoxIconType::WarningIcon,
                                               "Duplicate track type",
                                               "Multiple enabled tracks share the same track type. Fix duplicates before Processing.");
        workerRunning = false;
        return;
    }

    if (outputDirectory.isEmpty()) {
        appendStatus("Choose output directory first.");
        workerRunning = false;
        return;
    }

    processProgressValue = 0.0;
    analyzeProgressValue = 0.0;
    processVisible = true;
    analyzeVisible = false;

    std::thread([this]() {
        std::vector<int> pendingAnalyze;
        {
            std::lock_guard<std::mutex> lock(trackMutex);
            for (int i = 0; i < (int) tracks.size(); ++i) {
                if (tracks[(size_t) i].shouldDebleed && !tracks[(size_t) i].analyzed) {
                    pendingAnalyze.push_back(i);
                }
            }
        }

        if (!pendingAnalyze.empty()) {
            juce::MessageManager::callAsync([this]() {
                appendStatus("Some tracks are not analyzed.");
                processVisible = false;
                workerRunning = false;
            });
            return;
        }

        juce::String kickPath;
        juce::String overheadPath;
        {
            std::lock_guard<std::mutex> lock(trackMutex);
            for (const auto& track : tracks) {
                if (track.trackType == "Kick") {
                    kickPath = track.filePath;
                }
                if (overheadPath.isEmpty() && (track.trackType == "Overhead L" || track.trackType == "Overhead R")) {
                    overheadPath = track.filePath;
                }
            }
        }

        std::atomic<int> done { 0 };
        const int total = (int) tracks.size();
        std::vector<std::thread> workers;

        for (int idx = 0; idx < total; ++idx) {
            workers.emplace_back([this, idx, kickPath, overheadPath, &done, total]() {
                try {
                    TrackEntry localTrack;
                    {
                        std::lock_guard<std::mutex> lock(trackMutex);
                        localTrack = tracks[(size_t) idx];
                    }

                    DeBleedProcessor processor;
                    processor.loadAudioFile(localTrack.filePath.toStdString());

                    auto params = localTrack.params;
                    if (!localTrack.shouldDebleed) {
                        params.bypass = true;
                    }
                    applyGlobalMethodToggles(params);
                    applyMasterTweaks(params);

                    if (params.useKickReference && !kickPath.isEmpty() && localTrack.trackType != "Kick") {
                        try { processor.loadKickReference(kickPath.toStdString()); } catch (...) {}
                    }
                    if (params.useOverheadReference && !overheadPath.isEmpty() && !localTrack.trackType.startsWith("Overhead")) {
                        try { processor.loadOverheadReference(overheadPath.toStdString()); } catch (...) {}
                    }

                    processor.setParameters(params);
                    processor.processAudio();

                    std::filesystem::path inputPath(localTrack.filePath.toStdString());
                    std::filesystem::path outDir(outputDirectory.toStdString());
                    std::filesystem::create_directories(outDir);
                    std::string suffix = localTrack.shouldDebleed ? "_debled.wav" : "_passthrough.wav";
                    std::filesystem::path outPath = outDir / (inputPath.stem().string() + suffix);
                    processor.saveAudioFile(outPath.string());
                } catch (...) {
                }

                const int finished = ++done;
                processProgressValue = (double) finished / (double) total;
            });
        }

        for (auto& worker : workers) {
            worker.join();
        }

        juce::MessageManager::callAsync([this]() {
            appendStatus("Processing complete.");
            processVisible = false;
            workerRunning = false;
        });
    }).detach();
}

void DeBleedMainComponent::appendStatus(const juce::String& message) {
    statusLabel.setText(message, juce::dontSendNotification);
}
