#include <juce_gui_extra/juce_gui_extra.h>
#include "JuceMainComponent.h"

namespace {
juce::File findLogoInAncestors(juce::File startDirectory) {
    auto dir = startDirectory;
    for (int depth = 0; depth < 8; ++depth) {
        const auto candidate = dir.getChildFile("assets").getChildFile("images").getChildFile("Logo.png");
        if (candidate.existsAsFile()) {
            return candidate;
        }

        const auto parent = dir.getParentDirectory();
        if (parent == dir || !parent.exists()) {
            break;
        }
        dir = parent;
    }

    return {};
}

juce::File findLogoFile() {
    const juce::File cwd = juce::File::getCurrentWorkingDirectory();
    const juce::File exeDir = juce::File::getSpecialLocation(juce::File::currentExecutableFile).getParentDirectory();

    if (auto fromExe = findLogoInAncestors(exeDir); fromExe.existsAsFile()) {
        return fromExe;
    }
    if (auto fromCwd = findLogoInAncestors(cwd); fromCwd.existsAsFile()) {
        return fromCwd;
    }

    return {};
}

juce::Image invertLogoImage(const juce::Image& source) {
    if (!source.isValid()) {
        return {};
    }

    juce::Image inverted(juce::Image::ARGB, source.getWidth(), source.getHeight(), true);
    juce::Image::BitmapData srcData(source, juce::Image::BitmapData::readOnly);
    juce::Image::BitmapData dstData(inverted, juce::Image::BitmapData::writeOnly);

    for (int y = 0; y < source.getHeight(); ++y) {
        for (int x = 0; x < source.getWidth(); ++x) {
            const juce::Colour src = srcData.getPixelColour(x, y);
            dstData.setPixelColour(x, y, juce::Colour::fromRGBA(
                static_cast<juce::uint8>(255 - src.getRed()),
                static_cast<juce::uint8>(255 - src.getGreen()),
                static_cast<juce::uint8>(255 - src.getBlue()),
                src.getAlpha()));
        }
    }

    return inverted;
}
}

class DeBleedWindow : public juce::DocumentWindow {
public:
    DeBleedWindow(juce::String name)
        : juce::DocumentWindow(name,
                               juce::Desktop::getInstance().getDefaultLookAndFeel()
                                   .findColour(juce::ResizableWindow::backgroundColourId),
                               juce::DocumentWindow::allButtons) {
        setUsingNativeTitleBar(false);
        setColour(juce::ResizableWindow::backgroundColourId, juce::Colour(0xff0f1117));
        setColour(juce::DocumentWindow::textColourId, juce::Colours::white.withAlpha(0.92f));
        setTitleBarHeight(30);

        const auto logoFile = findLogoFile();
        if (logoFile.existsAsFile()) {
            auto logoImage = juce::ImageFileFormat::loadFrom(logoFile);
            if (logoImage.isValid()) {
                setIcon(invertLogoImage(logoImage));
            }
        }

        setContentOwned(new DeBleedMainComponent(), true);
        centreWithSize(getWidth(), getHeight());
        setResizable(true, true);
        setVisible(true);
    }

    void closeButtonPressed() override {
        juce::JUCEApplication::getInstance()->systemRequestedQuit();
    }
};

class DeBleedJuceApplication : public juce::JUCEApplication {
public:
    const juce::String getApplicationName() override { return "DeBleed"; }
    const juce::String getApplicationVersion() override { return "1.0"; }
    bool moreThanOneInstanceAllowed() override { return true; }

    void initialise(const juce::String&) override {
        mainWindow = std::make_unique<DeBleedWindow>(getApplicationName());
    }

    void shutdown() override {
        mainWindow = nullptr;
    }

    void systemRequestedQuit() override {
        quit();
    }

private:
    std::unique_ptr<DeBleedWindow> mainWindow;
};

START_JUCE_APPLICATION(DeBleedJuceApplication)
