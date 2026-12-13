#include "PluginProcessor.h"
#include "PluginEditor.h"
#include "BinaryData.h"

//==============================================================================
// 1. DESSIN DU BOUTON BAKÉLITE
//==============================================================================
void CustomKnob::drawRotarySlider (juce::Graphics& g, int x, int y, int width, int height,
                                   float sliderPos, const float rotaryStartAngle,
                                   const float rotaryEndAngle, juce::Slider& slider)
{
    juce::ignoreUnused (slider);
    // Cercle parfait centre dans la zone du slider (plus grand qu'avant :
    // marge reduite de 10 a 4 px), rayon limite par la largeur de colonne.
    const auto cx = x + width / 2.0f;
    const auto cy = y + height / 2.0f;
    const auto radius = juce::jmin (width, height) / 2.0f - 4.0f;
    const auto angle = rotaryStartAngle + sliderPos * (rotaryEndAngle - rotaryStartAngle);
    const auto diameter = radius * 2.0f;

    // Ombre portee douce sous le potard
    g.setColour (juce::Colours::black.withAlpha (0.35f));
    g.fillEllipse (cx - radius, cy - radius + 3.0f, diameter, diameter);

    if (luxurySkin)
    {
        // Liseré exterieur dore (bague metallique)
        juce::ColourGradient rimGradient (juce::Colour (232, 205, 140), cx - radius, cy - radius,
                                          juce::Colour (122, 95, 45), cx + radius, cy + radius, false);
        rimGradient.addColour (0.55, juce::Colour (168, 137, 74));
        g.setGradientFill (rimGradient);
        g.fillEllipse (cx - radius, cy - radius, diameter, diameter);

        // Corps sombre bronze, eclaire depuis le haut-gauche
        juce::ColourGradient bodyGradient (juce::Colour (88, 72, 50), cx - radius * 0.35f, cy - radius * 0.4f,
                                           juce::Colour (12, 10, 8), cx, cy + radius, true);
        bodyGradient.addColour (0.55, juce::Colour (28, 23, 17));
        const auto bodyRadius = radius * 0.93f;
        g.setGradientFill (bodyGradient);
        g.fillEllipse (cx - bodyRadius, cy - bodyRadius, bodyRadius * 2.0f, bodyRadius * 2.0f);

        // Capuchon dore sur le dessus, fondu vers le corps (clippe au cercle)
        juce::Path bodyCircle;
        bodyCircle.addEllipse (cx - bodyRadius, cy - bodyRadius, bodyRadius * 2.0f, bodyRadius * 2.0f);
        g.saveState();
        g.reduceClipRegion (bodyCircle);
        juce::ColourGradient capGradient (juce::Colour (246, 222, 160).withAlpha (0.95f), cx, cy - radius,
                                          juce::Colour (201, 168, 92).withAlpha (0.0f), cx, cy + radius * 0.45f, false);
        capGradient.addColour (0.45, juce::Colour (201, 168, 92).withAlpha (0.75f));
        g.setGradientFill (capGradient);
        g.fillEllipse (cx - bodyRadius, cy - bodyRadius * 1.35f, bodyRadius * 2.0f, bodyRadius * 1.4f);
        g.restoreState();

        // Reflet speculaire haut-gauche
        juce::Path highlight;
        highlight.addEllipse (-radius * 0.30f, -radius * 0.13f, radius * 0.60f, radius * 0.26f);
        g.setColour (juce::Colours::white.withAlpha (0.28f));
        g.fillPath (highlight, juce::AffineTransform::rotation (-0.5f).translated (cx - radius * 0.38f, cy - radius * 0.52f));

        // Lumiere sur le bord bas de la bague
        juce::Path bottomArc;
        // (startAsNewSubPath=true indispensable : sinon l'arc est relie au
        // point courant (0,0) et trace un trait parasite jusqu'au coin)
        bottomArc.addArc (cx - radius + 1.0f, cy - radius + 1.0f, diameter - 2.0f, diameter - 2.0f,
                          juce::MathConstants<float>::pi * 0.25f, juce::MathConstants<float>::pi * 0.75f, true);
        g.setColour (juce::Colour (232, 205, 140).withAlpha (0.55f));
        g.strokePath (bottomArc, juce::PathStrokeType (1.5f));
    }
    else
    {
        // Classic : bakelite noire, relevee d'un degrade radial et d'un reflet
        juce::ColourGradient bodyGradient (juce::Colour (66, 58, 50), cx - radius * 0.3f, cy - radius * 0.35f,
                                           juce::Colours::black, cx, cy + radius, true);
        bodyGradient.addColour (0.6, juce::Colour (18, 16, 14));
        g.setGradientFill (bodyGradient);
        g.fillEllipse (cx - radius, cy - radius, diameter, diameter);

        juce::Path sheen;
        sheen.addEllipse (-radius * 0.32f, -radius * 0.14f, radius * 0.64f, radius * 0.28f);
        g.setColour (juce::Colours::white.withAlpha (0.16f));
        g.fillPath (sheen, juce::AffineTransform::rotation (-0.5f).translated (cx - radius * 0.35f, cy - radius * 0.5f));

        g.setColour (juce::Colour (210, 190, 150).withAlpha (0.4f));
        g.drawEllipse (cx - radius, cy - radius, diameter, diameter, 1.5f);
    }

    // Index effile (oriente vers la peripherie), ombre puis couleur
    juce::Path pointer;
    const auto tipX = 0.0f, tipY = -radius * 0.82f;
    const auto baseY = radius * 0.10f;
    const auto halfBase = radius * 0.085f, halfTip = radius * 0.04f;
    pointer.startNewSubPath (-halfBase, baseY);
    pointer.lineTo (-halfTip, tipY);
    pointer.lineTo (halfTip, tipY);
    pointer.lineTo (halfBase, baseY);
    pointer.closeSubPath();
    const auto transform = juce::AffineTransform::rotation (angle).translated (cx, cy);
    g.setColour (juce::Colours::black.withAlpha (0.4f));
    g.fillPath (pointer, transform.translated (1.0f, 1.5f));
    g.setColour (luxurySkin ? juce::Colour (240, 214, 150) : juce::Colour (235, 230, 220));
    g.fillPath (pointer, transform);

    // Moyeu central
    juce::ColourGradient hubGradient (luxurySkin ? juce::Colour (232, 205, 140) : juce::Colour (90, 82, 70),
                                      cx - radius * 0.16f, cy - radius * 0.16f,
                                      luxurySkin ? juce::Colour (122, 95, 45) : juce::Colour (30, 27, 24),
                                      cx + radius * 0.16f, cy + radius * 0.16f, false);
    g.setGradientFill (hubGradient);
    g.fillEllipse (cx - radius * 0.16f, cy - radius * 0.16f, radius * 0.32f, radius * 0.32f);
}

//==============================================================================
// DESSIN DES BOUTONS : Classic = V4 par défaut, Luxury = doré sur fond sombre
// (palette de tools/make-background.py : panneau (36,30,23), liseré
// (168,137,74), or vif (201,168,92)/(217,183,106) du logo)
//==============================================================================
void CustomKnob::drawButtonBackground (juce::Graphics& g, juce::Button& button,
                                       const juce::Colour& backgroundColour,
                                       bool shouldDrawButtonAsHighlighted,
                                       bool shouldDrawButtonAsDown)
{
    if (! luxurySkin)
    {
        juce::LookAndFeel_V4::drawButtonBackground (g, button, backgroundColour,
                                                    shouldDrawButtonAsHighlighted,
                                                    shouldDrawButtonAsDown);
        return;
    }

    auto bounds = button.getLocalBounds().toFloat().reduced (1.0f);
    const auto cornerSize = 6.0f;
    const bool isOn = button.getToggleState();

    juce::Colour topColour, bottomColour;
    if (isOn) // DRIVE/LIMIT actifs : on garde leur couleur ON, en dégradé sombre
    {
        topColour = backgroundColour.brighter (shouldDrawButtonAsHighlighted && ! shouldDrawButtonAsDown ? 0.15f : 0.05f);
        bottomColour = backgroundColour.darker (shouldDrawButtonAsDown ? 0.15f : 0.35f);
    }
    else if (shouldDrawButtonAsDown)
    {
        topColour = juce::Colour (36, 30, 23);
        bottomColour = juce::Colour (23, 19, 15);
    }
    else if (shouldDrawButtonAsHighlighted)
    {
        topColour = juce::Colour (84, 69, 50);
        bottomColour = juce::Colour (52, 43, 31);
    }
    else
    {
        topColour = juce::Colour (61, 51, 37);
        bottomColour = juce::Colour (36, 30, 23);
    }

    const auto alpha = button.isEnabled() ? 1.0f : 0.5f;
    juce::ColourGradient gradient (topColour.withMultipliedAlpha (alpha),
                                   bounds.getX(), bounds.getY(),
                                   bottomColour.withMultipliedAlpha (alpha),
                                   bounds.getX(), bounds.getBottom(), false);
    g.setGradientFill (gradient);
    g.fillRoundedRectangle (bounds, cornerSize);

    const auto borderColour = (isOn || shouldDrawButtonAsHighlighted || shouldDrawButtonAsDown)
                                  ? juce::Colour (217, 183, 106)
                                  : juce::Colour (168, 137, 74).withAlpha (0.9f);
    g.setColour (borderColour.withMultipliedAlpha (alpha));
    g.drawRoundedRectangle (bounds, cornerSize, 1.5f);
}

void CustomKnob::drawButtonText (juce::Graphics& g, juce::TextButton& button,
                                 bool shouldDrawButtonAsHighlighted,
                                 bool shouldDrawButtonAsDown)
{
    if (! luxurySkin)
    {
        juce::LookAndFeel_V4::drawButtonText (g, button, shouldDrawButtonAsHighlighted,
                                              shouldDrawButtonAsDown);
        return;
    }

    g.setFont (getTextButtonFont (button, button.getHeight()));

    auto textColour = button.getToggleState() ? juce::Colours::white
                                              : juce::Colour (217, 183, 106);
    if (shouldDrawButtonAsDown)
        textColour = textColour.brighter (0.15f);
    g.setColour (textColour.withMultipliedAlpha (button.isEnabled() ? 1.0f : 0.5f));

    const int yIndent = juce::jmin (4, button.proportionOfHeight (0.3f));
    const int cornerSize = juce::jmin (button.getHeight(), button.getWidth()) / 2;
    const int fontHeight = juce::roundToInt (getTextButtonFont (button, button.getHeight()).getHeight() * 0.6f);
    const int leftIndent = juce::jmin (fontHeight, 2 + cornerSize / 2);
    const int rightIndent = leftIndent;
    const int textWidth = button.getWidth() - leftIndent - rightIndent;

    if (textWidth > 0)
        g.drawFittedText (button.getButtonText(),
                          leftIndent, yIndent + (shouldDrawButtonAsDown ? 1 : 0),
                          textWidth, button.getHeight() - yIndent * 2,
                          juce::Justification::centred, 2);
}

//==============================================================================
BassmaniacsAudioProcessorEditor::BassmaniacsAudioProcessorEditor (BassmaniacsAudioProcessor& p)
    : AudioProcessorEditor (&p), audioProcessor (p)
{
    // CHARGEMENT DE L'IMAGE
    luxuryBackground = juce::ImageCache::getFromMemory (BinaryData::background_png, BinaryData::background_pngSize);
    useLuxurySkin = audioProcessor.getLuxurySkin();

    // BOUTON STYLE (Correction de l'erreur C2280 ici)
    addAndMakeVisible(skinButton);
    
    // BOUTON LIMITER (filet de sécurité post-IR, activé par défaut)
    addAndMakeVisible(limiterButton);
    limiterButton.setClickingTogglesState(true);

skinButton.onClick = [this] {
    useLuxurySkin = !useLuxurySkin;
    audioProcessor.setLuxurySkin (useLuxurySkin); // persistée en session
    updateSkinColours();
    repaint();
};

    // CONFIGURATION SLIDERS
    auto setupSlider = [this](juce::Slider& s) {
    s.setSliderStyle(juce::Slider::RotaryHorizontalVerticalDrag);
    s.setTextBoxStyle(juce::Slider::TextBoxBelow, false, 70, 20);
    s.setLookAndFeel(&customKnobLookAndFeel);
    
    // On force le texte en noir pour le mode Classic
    s.setColour(juce::Slider::textBoxTextColourId, juce::Colours::black); 
    s.setColour(juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
    addAndMakeVisible(s);
};

    setupSlider(gainSlider);
    setupSlider(bassSlider);
    setupSlider(midSlider);
    setupSlider(trebleSlider);
    setupSlider(irGainSlider);
    setupSlider(volSlider);

    // BOUTON DRIVE visible (TextButton basculant, surligné quand actif)
    addAndMakeVisible (driveButton);
    driveButton.setClickingTogglesState(true);
    driveButton.onClick = [this] { repaint(); };

    // ATTACHMENTS
    gainAtt = std::make_unique<Attachment>(audioProcessor.apvts, "GAIN", gainSlider);
    bassAtt = std::make_unique<Attachment>(audioProcessor.apvts, "BASS", bassSlider);
    midAtt = std::make_unique<Attachment>(audioProcessor.apvts, "MID", midSlider);
    trebleAtt = std::make_unique<Attachment>(audioProcessor.apvts, "TREBLE", trebleSlider);
    irGainAtt = std::make_unique<Attachment>(audioProcessor.apvts, "IR_GAIN", irGainSlider);
    volAtt = std::make_unique<Attachment>(audioProcessor.apvts, "VOLUME", volSlider);
    driveAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (audioProcessor.apvts, "DRIVE_ON", driveButton);
    limiterAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (audioProcessor.apvts, "LIMITER_ON", limiterButton);

    // MODÈLES D'AMPLI (Tier 1) : AMP SVT/Bassman, sélecteur médiums, switches
    addAndMakeVisible (ampButton);
    ampButton.setClickingTogglesState (true);
    ampButton.onClick = [this] { updateAmpButtonText(); updateModeButtons(); };

    addAndMakeVisible (midFreqButton);
    midFreqButton.onClick = [this]
    {
        if (auto* param = audioProcessor.apvts.getParameter ("MID_FREQ"))
        {
            const int current = juce::jlimit (0, 4, juce::roundToInt (audioProcessor.apvts.getRawParameterValue ("MID_FREQ")->load()));
            param->setValueNotifyingHost (param->convertTo0to1 ((float) ((current + 1) % 5)));
            updateMidFreqButtonText();
        }
    };

    addAndMakeVisible (ultraLoButton);  ultraLoButton.setClickingTogglesState (true);
    addAndMakeVisible (ultraHiButton);  ultraHiButton.setClickingTogglesState (true);
    addAndMakeVisible (presenceButton); presenceButton.setClickingTogglesState (true);
    addAndMakeVisible (brightButton);   brightButton.setClickingTogglesState (true);
    addAndMakeVisible (padButton);      padButton.setClickingTogglesState (true);

    ampAttachment       = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (audioProcessor.apvts, "AMP_BASSMAN", ampButton);
    ultraLoAttachment   = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (audioProcessor.apvts, "ULTRA_LO", ultraLoButton);
    ultraHiAttachment   = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (audioProcessor.apvts, "ULTRA_HI", ultraHiButton);
    presenceAttachment  = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (audioProcessor.apvts, "PRESENCE_ON", presenceButton);
    brightAttachment    = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (audioProcessor.apvts, "BRIGHT_ON", brightButton);
    padAttachment       = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (audioProcessor.apvts, "INPUT_PAD", padButton);

    // Presets utilisateur (bandeau bas, fenetre 600x380)
    addAndMakeVisible (savePresetButton);
    savePresetButton.onClick = [this]
    {
        fileChooser = std::make_unique<juce::FileChooser> ("Save user preset...",
            audioProcessor.getUserPresetsDirectory().getChildFile ("Nouveau preset.xml"), "*.xml");
        const auto flags = juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::warnAboutOverwriting;
        fileChooser->launchAsync (flags, [this] (const juce::FileChooser& fc)
        {
            auto file = fc.getResult();
            if (file.getFileExtension() != ".xml")
                file = file.withFileExtension ("xml");
            if (audioProcessor.saveUserPreset (file))
                updatePresetDisplay();
        });
    };

    addAndMakeVisible (loadPresetButton);
    loadPresetButton.onClick = [this]
    {
        fileChooser = std::make_unique<juce::FileChooser> ("Load user preset...",
            audioProcessor.getUserPresetsDirectory(), "*.xml");
        const auto flags = juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles;
        fileChooser->launchAsync (flags, [this] (const juce::FileChooser& fc)
        {
            auto file = fc.getResult();
            if (audioProcessor.loadUserPreset (file))
            {
                updatePresetDisplay();
                updateIRDisplay();
                updateAmpButtonText();
                updateMidFreqButtonText();
                updateModeButtons();
            }
        });
    };

    // Affichage des valeurs en dB dans les textboxes. IMPORTANT : ces
    // assignations doivent suivre la création des SliderAttachment,
    // dont le constructeur écrase textFromValueFunction/valueFromTextFunction
    // avec le formatage brut du paramètre (vu dans REAPER, 12/12).
    gainSlider.textFromValueFunction = ([] (double v) { return v <= 0.001 ? juce::String ("-inf dB") : juce::String (juce::Decibels::gainToDecibels (v * 1.5), 1) + " dB"; });
    gainSlider.valueFromTextFunction = ([] (const juce::String& t) { return juce::Decibels::decibelsToGain ((float) t.getDoubleValue()) / 1.5; });

    const auto toneText = [] (double v) { return juce::String (v * 24.0 - 12.0, 1) + " dB"; };
    const auto toneFromText = [] (const juce::String& t) { return (t.getDoubleValue() + 12.0) / 24.0; };
    bassSlider.textFromValueFunction = (toneText);   bassSlider.valueFromTextFunction = (toneFromText);
    midSlider.textFromValueFunction = (toneText);    midSlider.valueFromTextFunction = (toneFromText);
    trebleSlider.textFromValueFunction = (toneText); trebleSlider.valueFromTextFunction = (toneFromText);

    volSlider.textFromValueFunction = ([] (double v) { return v <= 0.001 ? juce::String ("-inf dB") : juce::String (juce::Decibels::gainToDecibels (v), 1) + " dB"; });
    volSlider.valueFromTextFunction = ([] (const juce::String& t) { return (double) juce::Decibels::decibelsToGain ((float) t.getDoubleValue()); });

    irGainSlider.textFromValueFunction = ([] (double v) { return juce::String (v, 1) + " dB"; });
    irGainSlider.valueFromTextFunction = ([] (const juce::String& t) { return t.getDoubleValue(); });

    // États actifs bien visibles (le défaut LookAndFeel est trop discret)
    limiterButton.setColour (juce::TextButton::buttonOnColourId, juce::Colours::darkcyan);
    driveButton.setColour (juce::TextButton::buttonOnColourId, juce::Colours::darkorange);

    // IR SECTION
    addAndMakeVisible(loadIRButton);
    loadIRButton.onClick = [this] { openFileBrowser(); };
    addAndMakeVisible(nextIRButton);
    addAndMakeVisible(prevIRButton);
    addAndMakeVisible(irNameLabel);
    irNameLabel.setText(audioProcessor.getActiveIRName(), juce::dontSendNotification);
    irNameLabel.setJustificationType(juce::Justification::centred);

    prevIRButton.onClick = [this] { audioProcessor.loadPreviousIR(); updateIRDisplay(); };
    nextIRButton.onClick = [this] { audioProcessor.loadNextIR(); updateIRDisplay(); };

    // PRESETS SECTION (haut gauche, dans la barre de contrôle)
    addAndMakeVisible (presetPrevButton);
    addAndMakeVisible (presetNextButton);
    addAndMakeVisible (presetLabel);
    presetLabel.setJustificationType (juce::Justification::centred);
    updatePresetDisplay();

    // Cycle unifie usine + presets utilisateur (item 22) : un preset
    // sauvegarde reste atteignable au defilement, sans rechargement manuel.
    presetPrevButton.onClick = [this]
    {
        const int count = audioProcessor.getNumSelections();
        const int current = audioProcessor.getCurrentSelectionIndex();
        audioProcessor.applySelection (current > 0 ? current - 1 : count - 1);
        updatePresetDisplay();
    };
    presetNextButton.onClick = [this]
    {
        const int count = audioProcessor.getNumSelections();
        const int current = audioProcessor.getCurrentSelectionIndex();
        audioProcessor.applySelection (current >= 0 && current + 1 < count ? current + 1 : 0);
        updatePresetDisplay();
    };

    // Même LookAndFeel que les knobs pour les boutons (doré en Luxury)
    juce::TextButton* allButtons[] = { &driveButton, &loadIRButton, &nextIRButton, &prevIRButton,
                                       &skinButton, &limiterButton, &presetPrevButton, &presetNextButton,
                                       &ampButton, &midFreqButton, &ultraLoButton, &ultraHiButton,
                                       &presenceButton, &brightButton, &padButton,
                                       &savePresetButton, &loadPresetButton };
    for (auto* b : allButtons)
        b->setLookAndFeel (&customKnobLookAndFeel);

    updateSkinColours(); // applique la peau restaurée (textboxes + labels + boutons)
    updateAmpButtonText();
    updateMidFreqButtonText();
    updateModeButtons();
    startTimerHz (30); // LED clip + metering de sortie + synchro des libellés AMP/MID (automation hôte)
    repaint();

    setSize (600, 404);
}

BassmaniacsAudioProcessorEditor::~BassmaniacsAudioProcessorEditor()
{
    stopTimer();
    gainSlider.setLookAndFeel(nullptr);
    bassSlider.setLookAndFeel(nullptr);
    midSlider.setLookAndFeel(nullptr);
    trebleSlider.setLookAndFeel(nullptr);
    irGainSlider.setLookAndFeel(nullptr);
    volSlider.setLookAndFeel(nullptr);

    juce::TextButton* allButtons[] = { &driveButton, &loadIRButton, &nextIRButton, &prevIRButton,
                                       &skinButton, &limiterButton, &presetPrevButton, &presetNextButton,
                                       &ampButton, &midFreqButton, &ultraLoButton, &ultraHiButton,
                                       &presenceButton, &brightButton, &padButton,
                                       &savePresetButton, &loadPresetButton };
    for (auto* b : allButtons)
        b->setLookAndFeel (nullptr);
}

//==============================================================================
// Metering : niveau linéaire -> fraction d'échelle -60..0 dB
static float levelToMeterFrac (float level)
{
    const float db = juce::Decibels::gainToDecibels (juce::jmax (level, 1.0e-4f));
    return juce::jlimit (0.0f, 1.0f, (db + 60.0f) / 60.0f);
}

// Barre de metering : OUT remplie depuis la gauche (segments vert/jaune/rouge
// + ligne de crête), GR remplie depuis la droite (0 dB au bord droit)
static void drawMeterBar (juce::Graphics& g, int x, int y, int w, int h,
                          float frac, bool grMeter, bool useLuxurySkin, float peakHoldFrac)
{
    g.setColour (useLuxurySkin ? juce::Colour (10, 8, 5).withAlpha (0.85f)
                               : juce::Colours::black.withAlpha (0.18f));
    g.fillRoundedRectangle ((float) x, (float) y, (float) w, (float) h, 2.0f);

    const float fw = (float) w * juce::jlimit (0.0f, 1.0f, frac);

    if (grMeter)
    {
        if (fw > 0.5f)
        {
            g.setColour (frac > 0.5f ? juce::Colours::red.brighter (0.1f) : juce::Colour (232, 150, 32));
            g.fillRoundedRectangle ((float) x + (float) w - fw, (float) y, fw, (float) h, 2.0f);
        }
        return;
    }

    struct Segment { float from, to; juce::Colour colour; };
    const Segment segments[] = { { 0.0f, 0.75f, juce::Colour (53, 196, 106) },
                                  { 0.75f, 0.9f, juce::Colour (232, 200, 50) },
                                  { 0.9f, 1.01f, juce::Colour (224, 60, 49) } };
    for (const auto& seg : segments)
    {
        const float segW = fw - (float) w * seg.from;
        if (segW <= 0.0f)
            continue;
        g.setColour (seg.colour);
        g.fillRect ((float) x + (float) w * seg.from, (float) y,
                    juce::jmin (segW, (float) w * (seg.to - seg.from)), (float) h);
    }

    if (peakHoldFrac > 0.01f)
    {
        g.setColour (juce::Colours::white.withAlpha (0.9f));
        const float px = (float) x + (float) w * juce::jlimit (0.0f, 1.0f, peakHoldFrac);
        g.fillRect (px - 0.5f, (float) y - 1.0f, 2.0f, (float) h + 2.0f);
    }
}

//==============================================================================
void BassmaniacsAudioProcessorEditor::paint (juce::Graphics& g)
{
    // --- 1. LE FOND ---
    if (useLuxurySkin && luxuryBackground.isValid())
    {
        g.drawImageWithin (luxuryBackground, 0, 0, getWidth(), getHeight(), 
                           juce::RectanglePlacement::fillDestination);
    
       
    }
    
          
    
    else
    {
        g.fillAll (juce::Colours::lightgrey); 
        g.setColour (juce::Colours::black);
        g.setFont (juce::FontOptions(26.0f).withStyle("Bold"));
        g.drawText ("BASSMANIACS", 0, 10, getWidth(), 40, juce::Justification::centred);
    }

    
    //=============texte des boutons=======
    
    g.setColour(useLuxurySkin ? juce::Colours::white : juce::Colours::black);
    g.drawText("GAIN", gainSlider.getX(), gainSlider.getY() - 15, gainSlider.getWidth(), 20, juce::Justification::centred);
    g.drawText("BASS", bassSlider.getX(), bassSlider.getY() - 15, bassSlider.getWidth(), 20, juce::Justification::centred);
    g.drawText("MID", midSlider.getX(), midSlider.getY() - 15, midSlider.getWidth(), 20, juce::Justification::centred);
    g.drawText("TREBLE", trebleSlider.getX(), trebleSlider.getY() - 15, trebleSlider.getWidth(), 20, juce::Justification::centred);
    g.drawText("IR LVL", irGainSlider.getX(), irGainSlider.getY() - 15, irGainSlider.getWidth(), 20, juce::Justification::centred);
    g.drawText("VOL", volSlider.getX(), volSlider.getY() - 15, volSlider.getWidth(), 20, juce::Justification::centred);
    
    
    // --- 2. SECTION SATURATION (Visible sur les deux skins) ---
    int centerX = getWidth() / 2;
    int satY = 275;
    bool isDriveActive = audioProcessor.apvts.getRawParameterValue("DRIVE_ON")->load() > 0.5f;

    // LED + libellé (le bouton DRIVE visible est à droite, cf. resized())
    g.setColour (isDriveActive ? juce::Colours::red : juce::Colours::black.brighter(0.2f));
    g.fillEllipse (static_cast<float>(centerX) - 118.0f, static_cast<float>(satY) - 6.0f, 12.0f, 12.0f);

    g.setColour (useLuxurySkin ? juce::Colours::white : juce::Colours::black);
    g.setFont (juce::FontOptions(16.0f).withStyle("Bold"));
    g.drawText ("SATURATION", centerX - 100, satY - 15, 140, 30, juce::Justification::centred);

    // LED clip d'entrée (sous le bouton MID, au-dessus de la rangée IR)
    g.setColour (clipLedOn ? juce::Colours::red
                           : (useLuxurySkin ? juce::Colours::white.withAlpha (0.35f)
                                            : juce::Colours::black.withAlpha (0.3f)));
    g.fillEllipse (452.0f, 322.0f, 10.0f, 10.0f);
    g.setColour (useLuxurySkin ? juce::Colours::white : juce::Colours::black);
    g.setFont (juce::FontOptions(11.0f).withStyle("Bold"));
    g.drawText ("CLIP IN", 466, 319, 70, 16, juce::Justification::centredLeft);

    // Metering : GR du limiteur (bas gauche) et pic de sortie (bas droite),
    // rentres dans le cadre comme les boutons (item 21)
    g.setFont (juce::FontOptions(9.0f).withStyle("Bold"));
    g.drawText ("LIM GR", 24, 318, 72, 11, juce::Justification::centredLeft);
    g.drawText ("OUT", 488, 342, 80, 11, juce::Justification::centredLeft);
    drawMeterBar (g, 24, 344, 72, 8, juce::jlimit (0.0f, 1.0f, -grMeterDb / 20.0f), true, useLuxurySkin, 0.0f); // sous le losange du fond
    drawMeterBar (g, 488, 354, 80, 8, levelToMeterFrac (outMeterLevel), false, useLuxurySkin, outPeakHoldFrac);

    // Version (bandeau bas, a droite des boutons presets, terminee a 568 px
    // au lieu de 580 : avant, elle mordait sur le cadre dore du bord droit)
    g.setColour (useLuxurySkin ? juce::Colours::white : juce::Colours::black);
    g.setFont (juce::FontOptions(10.0f).withStyle("Bold"));
    g.drawText ("v" + juce::String (ProjectInfo::versionString), 470, 367, 98, 18, juce::Justification::centredRight);
}

void BassmaniacsAudioProcessorEditor::resized() 
{
    auto area = getLocalBounds();
    
    // 1. On réserve le haut pour la barre de contrôle (Style, etc.)
    // Barre rentree dans le cadre dore (24 px de marge laterale, item 21) :
    // avant, STYLE touchait le bord droit et "<" le bord gauche.
    auto topBar = area.removeFromTop(40).reduced (24, 0);
    skinButton.setBounds (topBar.removeFromRight(66).reduced(5));
    limiterButton.setBounds (topBar.removeFromRight(66).reduced(5));
    presetPrevButton.setBounds (topBar.removeFromLeft(36).reduced(4));
    presetLabel.setBounds (topBar.removeFromLeft(108).reduced(5));
    presetNextButton.setBounds (topBar.removeFromLeft(36).reduced(4));

    // 2. On prend la zone des sliders (on commence donc sous la barre de 40px)
    // Rentree de 12 px de chaque cote : le dernier potard (VOL) reste dans
    // le lisere interieur au lieu de le chevaucher (item 21).
    auto sliderArea = area.removeFromTop(200).reduced (12, 0);
    int sliderWidth = sliderArea.getWidth() / 6;

    gainSlider.setBounds(sliderArea.removeFromLeft(sliderWidth).reduced(10));
    bassSlider.setBounds(sliderArea.removeFromLeft(sliderWidth).reduced(10));
    midSlider.setBounds(sliderArea.removeFromLeft(sliderWidth).reduced(10));
    trebleSlider.setBounds(sliderArea.removeFromLeft(sliderWidth).reduced(10));
    irGainSlider.setBounds(sliderArea.removeFromLeft(sliderWidth).reduced(10));
    volSlider.setBounds(sliderArea.reduced(10));

    // 3. Section Basse (Saturation et IR)
    int centerX = getWidth() / 2;
    driveButton.setBounds(centerX + 55, 261, 80, 28);
    
    // Modèles d'ampli : toggles à gauche, AMP/sélecteur médiums à droite
    // (tous rentres dans le lisere interieur, item 21 : avant, la colonne
    // de gauche mordait sur le trait dore et AMP touchait le bord droit)
    ultraLoButton.setBounds(24, 261, 74, 28);
    ultraHiButton.setBounds(104, 261, 74, 28);
    padButton.setBounds(24, 293, 74, 24);
    brightButton.setBounds(104, 293, 74, 24);
    presenceButton.setBounds(104, 315, 74, 20); // décale a droite : degage le losange du fond en bas a gauche
    ampButton.setBounds(436, 261, 132, 28);
    midFreqButton.setBounds(436, 293, 132, 24);

    loadIRButton.setBounds(centerX - 80, 301, 160, 30);
    prevIRButton.setBounds(centerX - 185, 337, 40, 28);
    nextIRButton.setBounds(centerX + 145, 337, 40, 28);
    irNameLabel.setBounds(centerX - 140, 337, 280, 28);

    // Bandeau bas (sous la rangée IR) : presets utilisateur, entierement
    // au-dessus du bord bas du panneau (item 21, avant a cheval sur le cadre)
    savePresetButton.setBounds(28, 367, 118, 22);
    loadPresetButton.setBounds(152, 367, 118, 22);
}

void BassmaniacsAudioProcessorEditor::openFileBrowser() 
{
    // Ouvrir dans le dossier de l'IR courante si elle existe, sinon le dossier utilisateur
    const auto startDirectory = audioProcessor.getCurrentIRFile().existsAsFile()
        ? audioProcessor.getCurrentIRFile().getParentDirectory()
        : juce::File::getSpecialLocation(juce::File::userHomeDirectory);
    fileChooser = std::make_unique<juce::FileChooser> ("Select IR...",
        startDirectory, "*.wav;*.aif;*.aiff;*.flac");
    auto chooserFlags = juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles;
    fileChooser->launchAsync (chooserFlags, [this] (const juce::FileChooser& fc) {
        auto file = fc.getResult();
        if (file.existsAsFile()) {
            audioProcessor.loadImpulseResponse(file);
            updateIRDisplay();
        }
    });
}

void BassmaniacsAudioProcessorEditor::updateIRDisplay() {
    irNameLabel.setText(audioProcessor.getActiveIRName(), juce::dontSendNotification);
}

void BassmaniacsAudioProcessorEditor::updatePresetDisplay() {
    presetLabel.setText(audioProcessor.getCurrentPresetDisplayName(), juce::dontSendNotification);
}

// Textes des textboxes et labels : noir sur Classic, blanc sur Luxury
// (avec fond semi-transparent pour rester lisible sur l'image).
// Boutons : le flag du LookAndFeel bascule entre V4 (Classic) et doré (Luxury).
void BassmaniacsAudioProcessorEditor::updateSkinColours() {
    customKnobLookAndFeel.setLuxurySkin (useLuxurySkin);

    juce::TextButton* allButtons[] = { &driveButton, &loadIRButton, &nextIRButton, &prevIRButton,
                                       &skinButton, &limiterButton, &presetPrevButton, &presetNextButton,
                                       &ampButton, &midFreqButton, &ultraLoButton, &ultraHiButton,
                                       &presenceButton, &brightButton, &padButton,
                                       &savePresetButton, &loadPresetButton };
    for (auto* b : allButtons)
        b->repaint();

    const auto textColour = useLuxurySkin ? juce::Colours::white : juce::Colours::black;
    const auto backColour = useLuxurySkin ? juce::Colours::black.withAlpha (0.4f) : juce::Colours::transparentBlack;

    juce::Slider* sliders[] = { &gainSlider, &bassSlider, &midSlider, &trebleSlider, &irGainSlider, &volSlider };
    for (auto* s : sliders)
    {
        s->setColour (juce::Slider::textBoxTextColourId, textColour);
        s->setColour (juce::Slider::textBoxBackgroundColourId, backColour);
        s->setColour (juce::Slider::textBoxHighlightColourId, textColour);
    }

    irNameLabel.setColour (juce::Label::textColourId, textColour);
    presetLabel.setColour (juce::Label::textColourId, textColour);
}

//==============================================================================
// Modèles d'ampli : libellés et activation selon AMP_BASSMAN
// (Ultra Lo/Hi + sélecteur médiums = SVT, Presence/Bright = Bassman, Pad = les deux)
void BassmaniacsAudioProcessorEditor::updateAmpButtonText()
{
    const bool bassman = audioProcessor.apvts.getRawParameterValue ("AMP_BASSMAN")->load() > 0.5f;
    const juce::String text = bassman ? "AMP: BASSMAN" : "AMP: SVT";
    if (ampButton.getButtonText() != text)
        ampButton.setButtonText (text);
}

void BassmaniacsAudioProcessorEditor::updateMidFreqButtonText()
{
    static const char* freqNames[5] = { "220 Hz", "450 Hz", "800 Hz", "1.6 kHz", "3 kHz" };
    const int idx = juce::jlimit (0, 4, juce::roundToInt (audioProcessor.apvts.getRawParameterValue ("MID_FREQ")->load()));
    const juce::String text = "MID " + juce::String (freqNames[idx]);
    if (midFreqButton.getButtonText() != text)
        midFreqButton.setButtonText (text);
}

void BassmaniacsAudioProcessorEditor::updateModeButtons()
{
    const bool bassman = audioProcessor.apvts.getRawParameterValue ("AMP_BASSMAN")->load() > 0.5f;
    lastAmpBassman = bassman;
    ultraLoButton.setEnabled (! bassman);
    ultraHiButton.setEnabled (! bassman);
    midFreqButton.setEnabled (! bassman);
    presenceButton.setEnabled (bassman);
    brightButton.setEnabled (bassman);
}

// 20 Hz : LED clip (pic relevé côté audio) + synchro si l'hôte automatise AMP/MID_FREQ
void BassmaniacsAudioProcessorEditor::timerCallback()
{
    bool ledChanged = false;
    if (audioProcessor.takeInputPeak() > 0.891251f) // -1 dBFS
    {
        if (! clipLedOn) { clipLedOn = true; ledChanged = true; }
        clipHoldTicks = 15; // ~0,5 s a 30 Hz
    }
    else if (clipLedOn && --clipHoldTicks <= 0)
    {
        clipLedOn = false;
        ledChanged = true;
    }

    const bool bassman = audioProcessor.apvts.getRawParameterValue ("AMP_BASSMAN")->load() > 0.5f;
    if (bassman != lastAmpBassman)
    {
        updateAmpButtonText();
        updateModeButtons();
    }
    updateMidFreqButtonText();

    // Metering : pic de sortie (crête relevée côté audio, chute exponentielle)
    const float outPeak = audioProcessor.takeOutputPeak();
    outMeterLevel = juce::jmax (outPeak, outMeterLevel * 0.82f);
    outPeakHoldFrac = juce::jmax (levelToMeterFrac (outMeterLevel), outPeakHoldFrac * 0.995f);

    // GR du limiteur : attaque immédiate, relâchement lissé (~0,15/tick)
    const float grDb = juce::jlimit (-30.0f, 0.0f,
                                     juce::Decibels::gainToDecibels (juce::jmax (audioProcessor.getLimiterGainMeter(), 1.0e-4f)));
    grMeterDb = (grDb < grMeterDb) ? grDb : grMeterDb + (grDb - grMeterDb) * 0.15f;

    repaint (14, 318, 78, 34);  // barre LIM GR (label + barre sous le losange)
    repaint (492, 342, 88, 20); // barre OUT

    if (ledChanged)
        repaint();
}