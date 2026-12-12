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
class BassmaniacsAudioProcessorEditor : public juce::AudioProcessorEditor,
                                          public juce::Timer
{
public:
    BassmaniacsAudioProcessorEditor (BassmaniacsAudioProcessor&);
    ~BassmaniacsAudioProcessorEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;
    void timerCallback() override;
    void openFileBrowser();
    void updateIRDisplay();
    void updatePresetDisplay();
    void updateSkinColours();
    void updateModeButtons();     // active/désactive les options SVT vs Bassman
    void updateAmpButtonText();   // "AMP: SVT" / "AMP: BASSMAN"
    void updateMidFreqButtonText();

private:
    BassmaniacsAudioProcessor& audioProcessor;
    CustomKnob customKnobLookAndFeel;

    juce::Slider gainSlider, bassSlider, midSlider, trebleSlider, irGainSlider, volSlider;
    juce::TextButton driveButton { "DRIVE" };
    juce::TextButton loadIRButton { "Load IR" }, nextIRButton { ">" }, prevIRButton { "<" }, skinButton { "STYLE" }, limiterButton { "LIMIT" };
    juce::TextButton presetPrevButton { "<" }, presetNextButton { ">" };

    // Modèles d'ampli (Tier 1) : AMP cyclique, sélecteur médiums SVT, toggles
    juce::TextButton ampButton { "AMP: SVT" };
    juce::TextButton midFreqButton { "MID 800 Hz" };
    juce::TextButton ultraLoButton { "ULTRA LO" }, ultraHiButton { "ULTRA HI" };
    juce::TextButton presenceButton { "PRESENCE" }, brightButton { "BRIGHT" };
    juce::TextButton padButton { "PAD -15" };
    juce::TextButton savePresetButton { "SAVE PRESET" }, loadPresetButton { "LOAD PRESET" };

    juce::Label irNameLabel;
    juce::Label presetLabel;

    using Attachment = juce::AudioProcessorValueTreeState::SliderAttachment;
    std::unique_ptr<Attachment> gainAtt, bassAtt, midAtt, trebleAtt, irGainAtt, volAtt;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> driveAttachment;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> limiterAttachment;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> ampAttachment;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> ultraLoAttachment;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> ultraHiAttachment;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> presenceAttachment;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> brightAttachment;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> padAttachment;
    
    std::unique_ptr<juce::FileChooser> fileChooser;
    
    bool useLuxurySkin = false;
    juce::Image luxuryBackground;

    // LED clip d'entrée (pilotée par le timer, pic relevé côté processeur)
    bool clipLedOn { false };
    int clipHoldTicks { 0 };
    bool lastAmpBassman { false };

    // Metering de sortie : niveau crête lissé (chute exponentielle au timer)
    // et ligne de crête max ; GR du limiteur en dB (affichage attaque rapide,
    // relâchement lissé côté éditeur)
    float outMeterLevel { 0.0f };
    float outPeakHoldFrac { 0.0f };
    float grMeterDb { 0.0f };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (BassmaniacsAudioProcessorEditor)
};