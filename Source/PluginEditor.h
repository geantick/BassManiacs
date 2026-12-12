#pragma once
#include <JuceHeader.h>
#include "PluginProcessor.h"

// --- Le LookAndFeel pour vos boutons ---
class CustomKnob : public juce::LookAndFeel_V4
{
public:
    void drawRotarySlider (juce::Graphics& g, int x, int y, int width, int height,
                           float sliderPos, const float rotaryStartAngle,
                           const float rotaryEndAngle, juce::Slider&) override;

    // Boutons : Classic = dessin V4 par défaut, Luxury = fond sombre
    // liseré doré assorti à background.png (cf. tools/make-background.py)
    void drawButtonBackground (juce::Graphics& g, juce::Button& button,
                               const juce::Colour& backgroundColour,
                               bool shouldDrawButtonAsHighlighted,
                               bool shouldDrawButtonAsDown) override;
    void drawButtonText (juce::Graphics& g, juce::TextButton& button,
                         bool shouldDrawButtonAsHighlighted,
                         bool shouldDrawButtonAsDown) override;

    void setLuxurySkin (bool shouldUseLuxurySkin) { luxurySkin = shouldUseLuxurySkin; }

private:
    bool luxurySkin { false };
};

// --- La classe de votre interface ---
class BassmaniacsAudioProcessorEditor : public juce::AudioProcessorEditor
{
public:
    BassmaniacsAudioProcessorEditor (BassmaniacsAudioProcessor&);
    ~BassmaniacsAudioProcessorEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;
    void openFileBrowser();
    void updateIRDisplay();
    void updatePresetDisplay();
    void updateSkinColours();

private:
    BassmaniacsAudioProcessor& audioProcessor;
    CustomKnob customKnobLookAndFeel;

    juce::Slider gainSlider, bassSlider, midSlider, trebleSlider, irGainSlider, volSlider;
    juce::TextButton driveButton { "DRIVE" };
    juce::TextButton loadIRButton { "Load IR" }, nextIRButton { ">" }, prevIRButton { "<" }, skinButton { "STYLE" }, limiterButton { "LIMIT" };
    juce::TextButton presetPrevButton { "<" }, presetNextButton { ">" };
    juce::Label irNameLabel;
    juce::Label presetLabel;

    using Attachment = juce::AudioProcessorValueTreeState::SliderAttachment;
    std::unique_ptr<Attachment> gainAtt, bassAtt, midAtt, trebleAtt, irGainAtt, volAtt;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> driveAttachment;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> limiterAttachment;
    
    std::unique_ptr<juce::FileChooser> fileChooser;
    
    bool useLuxurySkin = false;
    juce::Image luxuryBackground;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (BassmaniacsAudioProcessorEditor)
};