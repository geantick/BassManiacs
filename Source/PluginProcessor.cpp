#include "PluginProcessor.h"
#include "PluginEditor.h"
#include <cmath>
#include <memory>

//==============================================================================
BassmaniacsAudioProcessor::BassmaniacsAudioProcessor()
    : AudioProcessor (BusesProperties()
                      .withInput  ("Input",  juce::AudioChannelSet::stereo(), true)
                      .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      // 2 canaux, facteur 2 = 2 étapes x2 => sur-échantillonnage x4.
      // (L'ancien facteur 0 donnait un sur-échantillonnage x1 : aucun traitement.)
      oversampling (2, 2, juce::dsp::Oversampling<float>::filterHalfBandPolyphaseIIR, true),
      apvts (*this, nullptr, "Parameters", createParameterLayout())
{
    // Initialisation avec des coefficients neutres
    auto initialCoeffs = juce::dsp::IIR::Coefficients<float>::makeAllPass(44100.0, 1000.0f);
    
    // Utilisation de .state car ce sont des ProcessorDuplicators
    *toneStackChain.get<0>().state = *initialCoeffs;
    *toneStackChain.get<1>().state = *initialCoeffs;
    *toneStackChain.get<2>().state = *initialCoeffs;
    *toneStackChain.get<3>().state = *initialCoeffs;
    *toneStackChain.get<4>().state = *initialCoeffs;
    *toneStackChain.get<5>().state = *initialCoeffs;
    *cabFallbackChain.get<0>().state = *initialCoeffs;
    *cabFallbackChain.get<1>().state = *initialCoeffs;
    *cabFallbackChain.get<2>().state = *initialCoeffs;
    *presenceFilter.state = *initialCoeffs;
    *brightFilter.state = *initialCoeffs;

}

juce::AudioProcessorValueTreeState::ParameterLayout BassmaniacsAudioProcessor::createParameterLayout()
{
    std::vector<std::unique_ptr<juce::RangedAudioParameter>> params;

    // Textes en dB définis au niveau des paramètres (canonique JUCE 8) :
    // le SliderAttachment affichera param.getText(), et le DAW aussi
    // (lanes d'automation). Gain = niveau d'entrée de la saturation.
    auto gainText = [] (float v, int) { return v <= 0.001f ? juce::String ("-inf dB") : juce::String (juce::Decibels::gainToDecibels (v * 1.5f), 1) + " dB"; };
    auto gainFromText = [] (const juce::String& t) { return juce::Decibels::decibelsToGain ((float) t.getDoubleValue()) / 1.5f; };
    auto toneText = [] (float v, int) { return juce::String (v * 24.0f - 12.0f, 1) + " dB"; };
    auto toneFromText = [] (const juce::String& t) { return (float) ((t.getDoubleValue() + 12.0) / 24.0); };
    auto volText = [] (float v, int) { return v <= 0.001f ? juce::String ("-inf dB") : juce::String (juce::Decibels::gainToDecibels (v), 1) + " dB"; };
    auto volFromText = [] (const juce::String& t) { return juce::Decibels::decibelsToGain ((float) t.getDoubleValue()); };
    auto irText = [] (float v, int) { return juce::String (v, 1) + " dB"; };
    auto irFromText = [] (const juce::String& t) { return (float) t.getDoubleValue(); };

    using Attr = juce::AudioParameterFloatAttributes;
    params.push_back(std::make_unique<juce::AudioParameterFloat>("GAIN", "Gain", juce::NormalisableRange<float> (0.0f, 10.0f), 5.0f,
        Attr().withStringFromValueFunction (gainText).withValueFromStringFunction (gainFromText)));
    params.push_back(std::make_unique<juce::AudioParameterFloat>("BASS", "Bass", juce::NormalisableRange<float> (0.0f, 1.0f), 0.5f,
        Attr().withStringFromValueFunction (toneText).withValueFromStringFunction (toneFromText)));
    params.push_back(std::make_unique<juce::AudioParameterFloat>("MID", "Mid", juce::NormalisableRange<float> (0.0f, 1.0f), 0.5f,
        Attr().withStringFromValueFunction (toneText).withValueFromStringFunction (toneFromText)));
    params.push_back(std::make_unique<juce::AudioParameterFloat>("TREBLE", "Treble", juce::NormalisableRange<float> (0.0f, 1.0f), 0.5f,
        Attr().withStringFromValueFunction (toneText).withValueFromStringFunction (toneFromText)));
    params.push_back(std::make_unique<juce::AudioParameterFloat>("VOLUME", "Volume", juce::NormalisableRange<float> (0.0f, 1.0f), 0.5f,
        Attr().withStringFromValueFunction (volText).withValueFromStringFunction (volFromText)));
    // Gain d'IR en dB, relatif à la compensation automatique (voir processBlock)
    params.push_back(std::make_unique<juce::AudioParameterFloat>("IR_GAIN", "IR Gain", juce::NormalisableRange<float> (-24.0f, 24.0f), 0.0f,
        Attr().withStringFromValueFunction (irText).withValueFromStringFunction (irFromText)));
    params.push_back(std::make_unique<juce::AudioParameterBool>("DRIVE_ON", "Drive Mode", true));
    params.push_back(std::make_unique<juce::AudioParameterBool>("LIMITER_ON", "Limiter", true));

    // Modèles d'ampli et options Tier 1 (12/12) : défauts neutres/SVT,
    // les anciennes sessions restent valides (APVTS mappe par identifiant).
    params.push_back(std::make_unique<juce::AudioParameterBool>("AMP_LOWMAN", "Amp Model", false)); // false=SVT, true=Lowman
    params.push_back(std::make_unique<juce::AudioParameterChoice>("MID_FREQ", "Mid Frequency",
        juce::StringArray { "220 Hz", "450 Hz", "800 Hz", "1.6 kHz", "3 kHz" }, 2)); // défaut 800 Hz, proche de l'ancien 600 Hz
    params.push_back(std::make_unique<juce::AudioParameterBool>("ULTRA_LO", "Ultra Lo", false));
    params.push_back(std::make_unique<juce::AudioParameterBool>("ULTRA_HI", "Ultra Hi", false));
    params.push_back(std::make_unique<juce::AudioParameterBool>("PRESENCE_ON", "Presence", false));
    params.push_back(std::make_unique<juce::AudioParameterBool>("BRIGHT_ON", "Bright", false));
    params.push_back(std::make_unique<juce::AudioParameterBool>("INPUT_PAD", "Input Pad -15 dB", false));
    return { params.begin(), params.end() };
}

//==============================================================================
const BassmaniacsAudioProcessor::Preset BassmaniacsAudioProcessor::presets[] =
{
    // nom            Gain  Bass   Mid   Treble Drive  Lowman MidFq UltraLo UltraHi Pres  Bright Trim
    // Trim = alignement RMS sur Clean DI mesuré au harnais (13/12, item 20) :
    // extrait de basse réelle normalisé pic -12 dBFS, IR EBS 410, limiteur off.
    { "Clean DI",       2.0f, 0.55f, 0.50f, 0.50f, false, false, 2, false, false, false, false,   0.0f },
    { "Finger Classic", 3.0f, 0.65f, 0.50f, 0.45f, true,  false, 2, false, false, false, false,  -8.3f },
    { "Pick Attack",    4.5f, 0.50f, 0.60f, 0.75f, true,  false, 3, false, true,  false, false, -10.0f },
    { "Modern Drive",   7.0f, 0.60f, 0.45f, 0.60f, true,  false, 2, false, true,  false, false, -11.2f },
    { "Sub Dub",        2.5f, 0.85f, 0.35f, 0.30f, true,  false, 0, true,  false, false, false,  -3.8f },
    { "Slap Scoop",     3.5f, 0.75f, 0.25f, 0.70f, true,  false, 1, false, true,  false, false,  -7.7f },
    { "Stack Growl",    6.5f, 0.55f, 0.62f, 0.55f, true,  false, 1, false, true,  false, false, -11.8f },
    { "Stack Sub",      3.0f, 0.80f, 0.40f, 0.35f, false, false, 0, true,  false, false, false,  -0.8f },
    { "Tweed Classic",  4.5f, 0.60f, 0.55f, 0.60f, true,  true,  2, false, false, true,  true,   -6.7f },
    { "Tweed Bright",   2.5f, 0.50f, 0.50f, 0.70f, false, true,  2, false, false, true,  true,   -0.5f },
};

int BassmaniacsAudioProcessor::getNumPresets() const
{
    return (int) (sizeof (presets) / sizeof (presets[0]));
}

juce::String BassmaniacsAudioProcessor::getPresetName (int index) const
{
    if (index >= 0 && index < getNumPresets())
        return presets[index].name;
    return currentUserPresetName.isNotEmpty() ? currentUserPresetName : juce::String ("Custom");
}

//==============================================================================
// Presets utilisateur : ~/Documents/bassmaniacs-config/presets/*.xml
// (état APVTS complet, IR LVL/Volume/Pad inclus contrairement aux presets
// d'usine, plus le chemin de l'IR courante si elle existe)
juce::File BassmaniacsAudioProcessor::getUserPresetsDirectory()
{
    auto dir = juce::File::getSpecialLocation (juce::File::userHomeDirectory)
                   .getChildFile ("Documents/bassmaniacs-config/presets");
    dir.createDirectory();
    if (! dir.isDirectory())
    {
        // Repli (item 22) : sur cette machine, "bassmaniacs-config" a ete un
        // fichier (ancien etat standalone) qui empechait la creation du
        // dossier presets/ — les sauvegardes partaient ailleurs et le
        // dossier reste introuvable. On bascule alors sur un dossier jumeau.
        dir = juce::File::getSpecialLocation (juce::File::userHomeDirectory)
                  .getChildFile ("Documents/BassManiacs-presets");
        dir.createDirectory();
    }
    return dir;
}

static void migrateAmpParamId (juce::ValueTree& state); // definition avant getStateInformation (item 31)

bool BassmaniacsAudioProcessor::saveUserPreset (const juce::File& file)
{
    auto xml = std::unique_ptr<juce::XmlElement> (apvts.copyState().createXml());
    if (xml == nullptr) return false;
    xml->setAttribute ("presetName", file.getFileNameWithoutExtension());
    xml->setAttribute ("presetTrimDb", juce::Decibels::gainToDecibels (presetTrimGain.load()));
    if (currentIRFile.existsAsFile())
        xml->setAttribute ("currentIRFile", currentIRFile.getFullPathName());
    if (! xml->writeTo (file))
        return false;
    currentUserPresetName = file.getFileNameWithoutExtension();
    currentPresetIndex = -1;
    return true;
}

bool BassmaniacsAudioProcessor::loadUserPreset (const juce::File& file)
{
    auto xml = juce::parseXML (file);
    if (xml == nullptr || ! xml->hasTagName (apvts.state.getType()))
        return false;
    {
        auto loadedTree = juce::ValueTree::fromXml (*xml);
        migrateAmpParamId (loadedTree);
        apvts.replaceState (loadedTree);
    }
    currentPresetIndex = -1;
    // Trim sauvegardé avec le preset utilisateur (1.0 si fichier antérieur à l'item 20)
    presetTrimGain.store (juce::Decibels::decibelsToGain ((float) xml->getDoubleAttribute ("presetTrimDb", 0.0)));
    currentUserPresetName = xml->hasAttribute ("presetName") ? xml->getStringAttribute ("presetName")
                                                            : file.getFileNameWithoutExtension();
    const juce::File irFile (xml->getStringAttribute ("currentIRFile"));
    if (irFile.existsAsFile())
        loadImpulseResponse (irFile);
    return true;
}

//==============================================================================
// Navigation unifiee (item 22) : cycle = presets d'usine puis presets
// utilisateur (fichiers du dossier SAVE/LOAD, tries naturellement). Avant,
// un preset sauvegarde sortait du cycle des qu'on faisait defiler les
// presets d'usine : il fallait le recharger a chaque fois.
juce::Array<juce::File> BassmaniacsAudioProcessor::getUserPresetFiles()
{
    auto files = getUserPresetsDirectory().findChildFiles (juce::File::TypesOfFileToFind::findFiles, false, "*.xml");
    juce::File::NaturalFileComparator comparator (false);
    files.sort (comparator);
    return files;
}

int BassmaniacsAudioProcessor::getNumSelections()
{
    return getNumPresets() + getUserPresetFiles().size();
}

int BassmaniacsAudioProcessor::getCurrentSelectionIndex()
{
    if (currentPresetIndex >= 0)
        return currentPresetIndex;

    if (currentUserPresetName.isNotEmpty())
    {
        const auto files = getUserPresetFiles();
        for (int i = 0; i < files.size(); ++i)
            if (files[i].getFileNameWithoutExtension() == currentUserPresetName)
                return getNumPresets() + i;
    }
    return -1;
}

void BassmaniacsAudioProcessor::applySelection (int selectionIndex)
{
    const int factoryCount = getNumPresets();
    if (selectionIndex >= 0 && selectionIndex < factoryCount)
    {
        applyPreset (selectionIndex);
    }
    else if (selectionIndex >= factoryCount)
    {
        const auto files = getUserPresetFiles();
        const int userIndex = selectionIndex - factoryCount;
        if (userIndex >= 0 && userIndex < files.size())
            loadUserPreset (files[userIndex]);
    }
}

juce::String BassmaniacsAudioProcessor::getCurrentPresetDisplayName() const
{
    return getPresetName (currentPresetIndex); // le repli "Custom"/nom utilisateur est dans getPresetName
}

void BassmaniacsAudioProcessor::applyPreset (int index)
{
    if (index < 0 || index >= getNumPresets())
        return;

    const auto& p = presets[index];
    currentUserPresetName.clear();
    auto setParam = [this] (const char* id, float value)
    {
        if (auto* param = apvts.getParameter (id))
            param->setValueNotifyingHost (param->convertTo0to1 (value));
    };

    setParam ("GAIN", p.gain);
    setParam ("BASS", p.bass);
    setParam ("MID", p.mid);
    setParam ("TREBLE", p.treble);
    // VOLUME, IR_GAIN et INPUT_PAD volontairement non touchés : réglages
    // de l'utilisateur (sortie, cab, instrument) à ne pas refaire à chaque
    // changement de preset (constaté 12/12). Un preset = le son de l'ampli.
    setParam ("DRIVE_ON", p.drive ? 1.0f : 0.0f);
    setParam ("AMP_LOWMAN", p.ampLowman ? 1.0f : 0.0f);
    setParam ("MID_FREQ", (float) p.midFreq); // choice : valeur brute = index (le lambda convertit en 0..1)
    setParam ("ULTRA_LO", p.ultraLo ? 1.0f : 0.0f);
    setParam ("ULTRA_HI", p.ultraHi ? 1.0f : 0.0f);
    setParam ("PRESENCE_ON", p.presenceOn ? 1.0f : 0.0f);
    setParam ("BRIGHT_ON", p.brightOn ? 1.0f : 0.0f);
    // Trim de niveau propre au preset (interne) : sans lui, basculer de preset
    // changeait le niveau de sortie de jusqu'à ~17 dB (constaté 13/12).
    presetTrimGain.store (juce::Decibels::decibelsToGain (p.trimDb));

    currentPresetIndex = index;
}

void BassmaniacsAudioProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    juce::dsp::ProcessSpec spec;
    spec.sampleRate = sampleRate;
    spec.maximumBlockSize = samplesPerBlock;
    spec.numChannels = 2; // Forcer 2 canaux

    oversampling.reset();
    oversampling.initProcessing(static_cast<size_t>(samplesPerBlock));

    // Lookahead du limiteur : ~2 ms (borné 32..256 échantillons)
    limiterLookaheadSamples = juce::jlimit (32, 256, (int) std::lround (0.002 * sampleRate));
    limiterDelayBuffer.setSize (2, samplesPerBlock + 2 * limiterLookaheadSamples, false, false, true);
    limiterDelayBuffer.clear();
    limiterWritePosition = 0;
    limiterGain = 1.0f;

    setLatencySamples (static_cast<int> (oversampling.getLatencyInSamples()) + limiterLookaheadSamples);
    
    cabinetSim.reset();
    cabinetSim.prepare(spec);
    
    // Crucial : Reset et Prepare de la chaîne d'EQ
    toneStackChain.reset();
    toneStackChain.prepare(spec);

    // Reset des états préampli multi-étages + sag (Tier 2)
    for (int ch = 0; ch < 2; ++ch)
    {
        sagLp[ch] = 0.0f;
        for (int model = 0; model < 2; ++model)
            for (int st = 0; st < 3; ++st)
            {
                hpXPrev[model][ch][st] = 0.0f;
                hpYPrev[model][ch][st] = 0.0f;
            }
    }
    sagGainSmooth = sagGainPrev = 1.0f;

    // Tampon du fondu SVT<->Lowman (item 28), dimensionne au bloc max pour
    // ne jamais avoir a (re)allouer dans processBlock.
    lowmanTempBuffer.setSize (2, samplesPerBlock, false, false, true);
    lowmanTempBuffer.clear();

    // Reset MNA Lowman + filtres Presence/Bright séparés
    for (auto& caps : manCapStates)
        for (auto& cap : caps)
            cap = CapState {};
    mnaReady = false;
    presenceFilter.reset();
    presenceFilter.prepare (spec);
    brightFilter.reset();
    brightFilter.prepare (spec);

    // Cab de secours (aucune IR chargée) : coefficients fixes selon le SR
    cabFallbackChain.reset();
    cabFallbackChain.prepare(spec);
    if (auto hp = juce::dsp::IIR::Coefficients<float>::makeHighPass (sampleRate, 70.0f, 0.707f))
        *cabFallbackChain.get<0>().state = *hp;
    if (auto dip = juce::dsp::IIR::Coefficients<float>::makePeakFilter (sampleRate, 400.0f, 0.8f, juce::Decibels::decibelsToGain (-6.0f)))
        *cabFallbackChain.get<1>().state = *dip;
    if (auto roll = juce::dsp::IIR::Coefficients<float>::makeHighShelf (sampleRate, 6500.0f, 0.7f, juce::Decibels::decibelsToGain (-6.0f)))
        *cabFallbackChain.get<2>().state = *roll;

    updateToneStack (samplesPerBlock);
}

void BassmaniacsAudioProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midiMessages)
{
    juce::ignoreUnused(midiMessages);
    juce::ScopedNoDenormals noDenormals;

    const int numSamples = buffer.getNumSamples();

    // 1. MONO -> STÉRÉO : uniquement si le canal droit est entièrement
    // silencieux (source mono sur piste gauche). Une vraie entrée stéréo
    // n'est plus écrasée.
    if (buffer.getNumChannels() >= 2)
    {
        const auto* rightRead = buffer.getReadPointer(1);
        bool rightIsSilent = true;
        for (int s = 0; s < numSamples; ++s)
        {
            if (rightRead[s] != 0.0f) { rightIsSilent = false; break; }
        }

        if (rightIsSilent)
        {
            auto* leftRead = buffer.getReadPointer(0);
            auto* rightWrite = buffer.getWritePointer(1);
            juce::FloatVectorOperations::copy(rightWrite, leftRead, numSamples);
        }
    }

    // Pic d'entrée pour la LED clip de l'éditeur (avant tout traitement)
    {
        float peak = 0.0f;
        for (int ch = 0; ch < buffer.getNumChannels(); ++ch)
        {
            const auto* data = buffer.getReadPointer (ch);
            for (int s = 0; s < numSamples; ++s)
                peak = juce::jmax (peak, std::abs (data[s]));
        }
        inputPeak.store (peak, std::memory_order_relaxed);
    }

    // (updateToneStack n'est plus appele ici : il tourne par sous-blocs de
    // 32 echantillons dans la section EQ, item 29 — coefficients mis a jour
    // en petits pas plutot qu'en une marche par bloc.)

    // 2. RÉCUPÉRATION UNIQUE DES PARAMÈTRES (Pas de redéfinition ici)
    const bool ampLowman = apvts.getRawParameterValue("AMP_LOWMAN")->load() > 0.5f;
    const bool inputPad = apvts.getRawParameterValue("INPUT_PAD")->load() > 0.5f;
    const float gainRaw = apvts.getRawParameterValue("GAIN")->load() * (inputPad ? 0.17782794f : 1.0f); // -15 dB (SVT)
    const float volRaw = apvts.getRawParameterValue("VOLUME")->load();
    const float irGainDb = apvts.getRawParameterValue("IR_GAIN")->load();
    const bool driveOn = apvts.getRawParameterValue("DRIVE_ON")->load() > 0.5f;
    const bool limiterOn = apvts.getRawParameterValue("LIMITER_ON")->load() > 0.5f;

    // Lissage du gain sur ~20 ms (anti-zipper quand on tourne le knob).
    // La valeur lisee est ensuite rampee echantillon par echantillon dans
    // le bloc sur-echantillonne (item 29) : constante par bloc, elle
    // creait un saut de forme d'onde a chaque frontiere de bloc en lecture.
    if (smoothedGain < 0.0)
    {
        smoothedGain = gainRaw;
        smoothedGainPrevBlock = gainRaw;
    }
    else if (auto sr = getSampleRate(); sr > 0.0)
    {
        const auto alpha = 1.0 - std::exp (-(double) std::max (1, getBlockSize()) / (0.02 * sr));
        smoothedGain += ((double) gainRaw - smoothedGain) * alpha;
    }

    // Compensation du gain d'IR : JUCE normalise l'énergie de l'IR à
    // 0.125/√Σh² (juce_Convolution.cpp), soit -18.06 dB pour un signal large
    // bande décorrélé. Sur une basse réelle (fondamentales cohérentes dans
    // la passe-bas de l'enceinte), le gain effectif de l'IR normalisée est
    // plutôt ~-4 dB : l'ancien x8 fixe laissait donc +14 dB de trop (mesuré
    // 13/12, item 20). irCompensationGain (recalculée par IR chargée) met
    // la passe-bas 80-125 Hz à 0 dB ; IR_GAIN (dB) permet ensuite d'ajuster.
    // Lissage ~20 ms comme le gain de saturation.
    const double irGainTarget = (double) juce::Decibels::decibelsToGain (irGainDb) * irCompensationGain.load();
    if (smoothedIrGain < 0.0)
    {
        smoothedIrGain = irGainTarget;
        smoothedIrGainPrevBlock = irGainTarget;
    }
    else if (auto sr = getSampleRate(); sr > 0.0)
    {
        const auto alpha = 1.0 - std::exp (-(double) std::max (1, getBlockSize()) / (0.02 * sr));
        smoothedIrGain += (irGainTarget - smoothedIrGain) * alpha;
    }

    // Trim interne du preset d'usine (alignement RMS entre presets, item 20),
    // lissé pareillement pour éviter les sauts de niveau au changement.
    const double presetTrimTarget = presetTrimGain.load();
    if (smoothedPresetTrim < 0.0)
        smoothedPresetTrim = presetTrimTarget;
    else if (auto sr = getSampleRate(); sr > 0.0)
    {
        const auto alpha = 1.0 - std::exp (-(double) std::max (1, getBlockSize()) / (0.02 * sr));
        smoothedPresetTrim += (presetTrimTarget - smoothedPresetTrim) * alpha;
    }

    // Fondus anti-clic (item 28) : Drive et modele d'ampli ne basculent
    // plus brutalement — les deux voies sont toujours calculees (les
    // etats HP/tone stacks restent chauds) et fondues au mix lisse
    // (~20 ms, rampe lineaire intra-bloc plus bas).
    const double driveMixTarget = driveOn ? 1.0 : 0.0;
    const double ampMixTarget = ampLowman ? 1.0 : 0.0;
    if (smoothedDriveMix < 0.0)
    {
        smoothedDriveMix = driveMixTarget;
        driveMixPrevBlock = smoothedDriveMix;
    }
    else if (auto sr = getSampleRate(); sr > 0.0)
    {
        const auto alpha = 1.0 - std::exp (-(double) std::max (1, getBlockSize()) / (0.02 * sr));
        smoothedDriveMix += (driveMixTarget - smoothedDriveMix) * alpha;
    }
    if (smoothedAmpMix < 0.0)
    {
        smoothedAmpMix = ampMixTarget;
        ampMixPrevBlock = smoothedAmpMix;
    }
    else if (auto sr = getSampleRate(); sr > 0.0)
    {
        const auto alpha = 1.0 - std::exp (-(double) std::max (1, getBlockSize()) / (0.02 * sr));
        smoothedAmpMix += (ampMixTarget - smoothedAmpMix) * alpha;
    }

    // 3. DSP - SATURATION SUR-ÉCHANTILLONNÉE x4 (anti-aliasing)
    juce::dsp::AudioBlock<float> block(buffer);
    auto upBlock = oversampling.processSamplesUp (block);

    // Facteur de gain rampe intra-bloc (item 29) : prev (fin du bloc
    // precedent) -> courant, en smoothstep sur les upSamples du bloc.
    const float gainFactorPrev = static_cast<float> (smoothedGainPrevBlock) * 1.5f;
    const float gainFactorCurr = static_cast<float> (smoothedGain) * 1.5f;

    // Tier 2 — préampli multi-étages : 3 tanh biaisés séparés par des HP de
    // couplage 1 pôle (le HP bloque le DC du biais entre étages et crée
    // l'interaction graves/saturation). Gains AC petits signaux ≈0,93 (SVT)
    // et ≈0,81 (Lowman), proches des anciennes courbes par-mode.
    // Les DEUX modeles sont toujours calcules (item 28) et fondus avec le
    // mix d'ampli, puis fondus avec le Clean via le mix Drive : ainsi
    // aucun etat (HP de couplage) ne depérit en standby, et une bascule
    // a vide ne produit plus le thump qu'on mesurait a -19 dBFS.
    static const float stageGain[2][3]  = { { 0.80f, 0.90f, 1.00f }, { 0.75f, 0.85f, 0.95f } }; // [0]=SVT [1]=Lowman
    static const float stageBias[2][3]  = { { 0.10f, -0.07f, 0.05f }, { 0.14f, -0.10f, 0.08f } };
    static const float stageScale[2][3] = { { 1.20f, 1.10f, 1.00f }, { 1.20f, 1.10f, 1.05f } };
    static const float driveMakeup[2]   = { 1.35f, 1.50f }; // restaure les crêtes ≈1,2
    static const float modelHpFc[2]     = { 22.0f, 28.0f };
    float hpA[2];
    for (int m = 0; m < 2; ++m)
        hpA[m] = std::exp (-2.0f * juce::MathConstants<float>::pi * modelHpFc[m]
                           / ((float) getSampleRate() * oversampling.getOversamplingFactor()));

    // (pas de jmax<size_t> explicite : sur ARM/NEON il resoud vers l'overload
    // SIMDRegister non instancie pour size_t — erreur vue en CI macOS, item 36)
    const auto upSamples = (float) juce::jmax (upBlock.getNumSamples(), (size_t) 1);
    const float driveMixPrev = (float) driveMixPrevBlock;
    const float driveMixCurr = (float) smoothedDriveMix;
    const float ampMixPrev = (float) ampMixPrevBlock;
    const float ampMixCurr = (float) smoothedAmpMix;
    const float rampInv = 1.0f / upSamples;

    for (size_t ch = 0; ch < upBlock.getNumChannels(); ++ch)
    {
        float* data = upBlock.getChannelPointer(ch);
        const int chan = (int) juce::jmin (ch, (size_t) 1);
        float rampT = 0.0f;

        for (size_t s = 0; s < upBlock.getNumSamples(); ++s)
        {
            // Rampe en smoothstep (item 29) : derivee nulle aux deux bouts
            // de chaque segment de bloc, donc aucun raccord anguleux aux
            // frontieres. On utilise un multiplicateur de 1.5f pour bien
            // entendre la saturation.
            rampT = juce::jmin (1.0f, rampT + rampInv);
            const float rampSmooth = rampT * rampT * (3.0f - 2.0f * rampT);
            const float gainFactor = gainFactorPrev + (gainFactorCurr - gainFactorPrev) * rampSmooth;
            const float inputSignal = data[s] * gainFactor;

            // Mode Clean : linéaire sous le genou (0.8), soft-knee tanh
            // au-dessus seulement. Même gain petits signaux qu'avant
            // (inputSignal * 0.5), mais plus aucune coloration en dessous.
            const float yClean = inputSignal * 0.5f;
            const float knee = 0.8f;
            float cleanSample;
            if (yClean > knee)
                cleanSample = knee + 0.2f * std::tanh ((yClean - knee) / 0.2f);
            else if (yClean < -knee)
                cleanSample = -knee + 0.2f * std::tanh ((yClean + knee) / 0.2f);
            else
                cleanSample = yClean;

            // Drive des deux modeles (toujours calcules : etats chauds)
            float driveModel[2];
            for (int m = 0; m < 2; ++m)
            {
                float v = std::tanh (inputSignal * stageGain[m][0] + stageBias[m][0]) * stageScale[m][0];
                for (int st = 0; st < 3; ++st)
                {
                    // HP 1 pôle : y = a*(yPrev + x - xPrev)
                    const float y = hpA[m] * (hpYPrev[m][chan][st] + v - hpXPrev[m][chan][st]);
                    hpXPrev[m][chan][st] = v;
                    hpYPrev[m][chan][st] = y;
                    v = y;
                    if (st < 2)
                        v = std::tanh (v * stageGain[m][st + 1] + stageBias[m][st + 1]) * stageScale[m][st + 1];
                }
                driveModel[m] = v * driveMakeup[m];
            }

            const float driveMix = driveMixPrev + (driveMixCurr - driveMixPrev) * rampSmooth;
            const float ampMix = ampMixPrev + (ampMixCurr - ampMixPrev) * rampSmooth;
            const float driveSample = driveModel[0] * (1.0f - ampMix) + driveModel[1] * ampMix;
            data[s] = cleanSample * (1.0f - driveMix) + driveSample * driveMix;
        }
    }
    // (driveMixPrevBlock/ampMixPrevBlock seront mis a jour apres le fondu
    // des tone stacks plus bas, qui a besoin de la valeur du bloc precedent)

    oversampling.processSamplesDown (block);

    // 3b. Sag d'alimentation (Tier 2, Drive uniquement) : l'enveloppe des
    // graves (LP 120 Hz, pic sur le bloc) tire le gain vers le bas —
    // attaque ~15 ms, relâchement ~250 ms, rampe linéaire sur le bloc.
    // Profondeur max : Lowman (redressement tube) -4 dB, SVT -1,5 dB,
    // interpolee par le mix d'ampli et pondee par le mix Drive (item 28) ;
    // le detecteur tourne toujours pour rester chaud en mode Clean.
    {
        float sagTarget = 1.0f;
        const double sr = getSampleRate();
        if (sr > 0.0)
        {
            const float lpA = std::exp (-2.0f * juce::MathConstants<float>::pi * 120.0f / (float) sr);
            float lowPeak = 0.0f;
            for (int ch = 0; ch < buffer.getNumChannels(); ++ch)
            {
                const int chan = juce::jmin (ch, 1);
                const auto* d = buffer.getReadPointer (ch);
                float lp = sagLp[chan];
                for (int s = 0; s < numSamples; ++s)
                {
                    lp += (1.0f - lpA) * (d[s] - lp);
                    lowPeak = juce::jmax (lowPeak, std::abs (lp));
                }
                sagLp[chan] = lp;
            }
            const float amount = juce::jlimit (0.0f, 1.0f, (lowPeak - 0.15f) / 0.6f);
            const float depthDb = (1.5f + 2.5f * (float) smoothedAmpMix) * amount * (float) smoothedDriveMix;
            sagTarget = juce::Decibels::decibelsToGain (-depthDb);
        }

        const float tau = sagTarget < sagGainSmooth ? 0.015f : 0.25f;
        const float alpha = (sr > 0.0)
                                ? 1.0f - std::exp (-(float) numSamples / (tau * (float) sr))
                                : 1.0f;
        sagGainPrev = sagGainSmooth;
        sagGainSmooth += (sagTarget - sagGainSmooth) * alpha;

        // Gain du sag applique a CHAQUE bloc, meme constant (item 29) :
        // l'ancien saut conditionnel ("seulement s'il a bouge") passait le
        // signal a l'unite des que le gain convergeait en float, puis le
        // reappliquait au bloc suivant = marche de niveau audible en
        // lecture (saut mesure a la frontiere, retarde du lookahead).
        {
            const float inc = (sagGainSmooth - sagGainPrev) / (float) juce::jmax (1, numSamples);
            for (int ch = 0; ch < buffer.getNumChannels(); ++ch)
            {
                auto* d = buffer.getWritePointer (ch);
                float g = sagGainPrev;
                for (int s = 0; s < numSamples; ++s)
                {
                    g += inc;
                    d[s] *= g;
                }
            }
        }
    }

    // 4. EQ & IR (le bloc a déjà été défini pour l'oversampling)
    juce::dsp::ProcessContextReplacing<float> context(block);

    // Tone stacks SVT (biquads) et Lowman (FMV MNA + Presence/Bright)
    // TOUJOURS calcules et fondus par le mix d'ampli (item 28), et mis a
    // jour par sous-blocs de 32 echantillons (item 29) : les coefficients
    // (pots lisses, selecteur mediums, gates Ultra/Presence) avancent en
    // petits pas plutot qu'en une marche par bloc - les sauts de
    // coefficients cliquaient en lecture (Treble x13,6 mesure en premier
    // bloc). Une premiere tentative de fondu ancien/nouveau coefficients
    // a ete retiree : les etats des filtres JUCE sont partages entre les
    // deux passes et la passe "anciens coefficients" polluait
    // l'historique du filtre (x77 mesure sur Bass).
    if (lowmanTempBuffer.getNumSamples() >= numSamples
        && lowmanTempBuffer.getNumChannels() >= buffer.getNumChannels()
        && buffer.getNumChannels() > 0)
    {
        for (int ch = 0; ch < buffer.getNumChannels(); ++ch)
            lowmanTempBuffer.copyFrom (ch, 0, buffer, ch, 0, numSamples);

        const int subBlockSize = 32;
        const float ampMixPrevF = (float) ampMixPrevBlock;
        const float ampMixCurrF = (float) smoothedAmpMix;

        for (int start = 0; start < numSamples; start += subBlockSize)
        {
            const int sub = juce::jmin (subBlockSize, numSamples - start);
            updateToneStack (sub);

            {
                auto mainSub = juce::dsp::AudioBlock<float> (buffer).getSubBlock ((size_t) start, (size_t) sub);
                juce::dsp::ProcessContextReplacing<float> subContext (mainSub);
                toneStackChain.process (subContext);
            }
            processLowmanStack (lowmanTempBuffer, start, sub);
            {
                auto tempSub = juce::dsp::AudioBlock<float> (lowmanTempBuffer).getSubBlock ((size_t) start, (size_t) sub);
                juce::dsp::ProcessContextReplacing<float> tempContext (tempSub);
                presenceFilter.process (tempContext);
                brightFilter.process (tempContext);
            }

            for (int ch = 0; ch < buffer.getNumChannels(); ++ch)
            {
                auto* mainData = buffer.getWritePointer (ch);
                const auto* tempData = lowmanTempBuffer.getReadPointer (ch);
                for (int s2 = start; s2 < start + sub; ++s2)
                {
                    const float t = (float) (s2 + 1) / (float) juce::jmax (1, numSamples);
                    const float ts = t * t * (3.0f - 2.0f * t);
                    const float ampMix = ampMixPrevF + (ampMixCurrF - ampMixPrevF) * ts;
                    mainData[s2] = mainData[s2] * (1.0f - ampMix) + tempData[s2] * ampMix;
                }
            }
        }
    }
    else if (ampLowman)
    {
        // Repli (bloc plus grand que prepareToPlay) : ancien comportement
        updateToneStack (numSamples);
        processLowmanStack (buffer, 0, numSamples);
        presenceFilter.process (context);
        brightFilter.process (context);
    }
    else
    {
        updateToneStack (numSamples);
        toneStackChain.process (context);
    }
    ampMixPrevBlock = smoothedAmpMix;
    driveMixPrevBlock = smoothedDriveMix;
    smoothedGainPrevBlock = smoothedGain;

    if (irIsLoaded.load())
    {
        cabinetSim.process(context);
        // Gain IR rampe intra-bloc en smoothstep (item 29), comme le gain d'entree
        const float irPrevF = (float) smoothedIrGainPrevBlock;
        const float irCurrF = (float) smoothedIrGain;
        for (int ch = 0; ch < buffer.getNumChannels(); ++ch)
        {
            auto* d = buffer.getWritePointer (ch);
            for (int s = 0; s < numSamples; ++s)
            {
                const float t = (float) (s + 1) / (float) juce::jmax (1, numSamples);
                const float ts = t * t * (3.0f - 2.0f * t);
                d[s] *= irPrevF + (irCurrF - irPrevF) * ts;
            }
        }
    }
    else
    {
        // Aucune IR : cab de secours plutôt que le préampli sec en direct
        cabFallbackChain.process(context);
    }
    smoothedIrGainPrevBlock = smoothedIrGain;

    // 5. VOLUME FINAL (x trim interne du preset), rampe intra-bloc (item 29) :
    // un changement de preset ou un tour de knob de volume ne doit jamais
    // appliquer son nouveau gain en marche d'escalier d'un bloc a l'autre.
    {
        const double finalTarget = (double) volRaw * smoothedPresetTrim;
        const double finalPrev = prevFinalGain < 0.0 ? finalTarget : prevFinalGain;
        const float finalPrevF = (float) finalPrev;
        const float finalCurrF = (float) finalTarget;
        for (int ch = 0; ch < buffer.getNumChannels(); ++ch)
        {
            auto* d = buffer.getWritePointer (ch);
            for (int s = 0; s < numSamples; ++s)
            {
                const float t = (float) (s + 1) / (float) juce::jmax (1, numSamples);
                const float ts = t * t * (3.0f - 2.0f * t);
                d[s] *= finalPrevF + (finalCurrF - finalPrevF) * ts;
            }
        }
        prevFinalGain = finalTarget;
    }

    // 6. LIMITER DE SÉCURITÉ (dernier maillon : protège aussi après le Volume)
    processLimiter (buffer, limiterOn);

    // 7. SÉCURITÉ ANTI-NaN (On garde le nettoyage pour la stabilité)
    // + pic de sortie post-limiteur pour le metering de l'éditeur
    float outPeak = 0.0f;
    for (int ch = 0; ch < buffer.getNumChannels(); ++ch)
    {
        float* data = buffer.getWritePointer(ch);
        for (int s = 0; s < numSamples; ++s)
        {
            if (std::isnan(data[s]) || std::isinf(data[s]))
                data[s] = 0.0f;
            outPeak = juce::jmax (outPeak, std::abs (data[s]));
        }
    }
    outputPeak.store (outPeak, std::memory_order_relaxed);
}
namespace
{
    // Inverse 7x7 Gauss-Jordan avec pivot partiel (matrice du stack FMV)
    bool invert7x7 (const double input[7][7], double output[7][7])
    {
        double a[7][14] {};
        for (int i = 0; i < 7; ++i)
        {
            for (int j = 0; j < 7; ++j) a[i][j] = input[i][j];
            a[i][i + 7] = 1.0;
        }
        for (int col = 0; col < 7; ++col)
        {
            int pivot = col;
            for (int r = col + 1; r < 7; ++r)
                if (std::abs (a[r][col]) > std::abs (a[pivot][col])) pivot = r;
            if (std::abs (a[pivot][col]) < 1.0e-18) return false;
            if (pivot != col)
                for (int j = 0; j < 14; ++j) std::swap (a[col][j], a[pivot][j]);

            const double invPivot = 1.0 / a[col][col];
            for (int j = 0; j < 14; ++j) a[col][j] *= invPivot;
            for (int r = 0; r < 7; ++r)
            {
                if (r == col) continue;
                const double factor = a[r][col];
                if (factor != 0.0)
                    for (int j = 0; j < 14; ++j) a[r][j] -= factor * a[col][j];
            }
        }
        for (int i = 0; i < 7; ++i)
            for (int j = 0; j < 7; ++j) output[i][j] = a[i][j + 7];
        return true;
    }
}

//==============================================================================
// Tone stack Lowman 5F6-A réel (FMV passif interactif, valeurs "factory"
// Robinette : slope 100k, C treble 250pF, C bass .1uF, C mid .02uF,
// pots Treble 250k / Bass 1M (rhéostat) / Mid 25k, source cathode follower
// 1,3k, charge 1M). Nœuds : 0 IN, 1 S (bas slope), 2 haut Treble, 3 OUT
// (curseur Treble), 4 bas Treble, 5 haut Mid, 6 curseur Mid.
// Discrétisation trapézoïdale (compagnons RC), validée en Python contre
// la réponse analogique (écart < 0,1 dB jusqu'a 6,4 kHz).
void BassmaniacsAudioProcessor::updateLowmanStack()
{
    const double sr = getSampleRate();
    if (sr <= 0.0) return;

    const bool changed = ! mnaReady || sr != lastMnaSampleRate
        || std::abs (smoothedBass - lastMnaBass) > 1.0e-4f
        || std::abs (smoothedMid - lastMnaMid) > 1.0e-4f
        || std::abs (smoothedTreble - lastMnaTreble) > 1.0e-4f
        || std::abs (smoothedPresenceLowman - lastAppliedPresenceLowman) > 1.0e-4f
        || std::abs (smoothedBrightLowman - lastAppliedBrightLowman) > 1.0e-4f;
    if (! changed) return;

    double G[7][7] {};
    auto addR = [&G] (int a, int b, double r)
    {
        const double g = 1.0 / r;
        G[a][a] += g; G[b][b] += g; G[a][b] -= g; G[b][a] -= g;
    };
    auto addC = [&G, sr] (int a, int b, double c, double& gcOut)
    {
        gcOut = 2.0 * c * sr; // trapézoïdal : Gc = 2C/T
        G[a][a] += gcOut; G[b][b] += gcOut; G[a][b] -= gcOut; G[b][a] -= gcOut;
    };

    G[0][0] += 1.0 / 1300.0;                                   // Rin (cathode follower)
    addR (0, 1, 100e3);                                        // slope resistor
    addC (0, 2, 250e-12, manCapStates[0][0].gc);               // treble cap
    addR (2, 3, juce::jmax ((1.0 - smoothedTreble) * 250e3, 20.0)); // treble pot, haut
    addR (3, 4, juce::jmax (smoothedTreble * 250e3, 20.0));         // treble pot, bas
    G[3][3] += 1.0 / 1.0e6;                                    // charge aval 1M
    addC (1, 4, 0.1e-6, manCapStates[0][1].gc);                // bass cap
    addR (4, 5, juce::jmax ((double) smoothedBass * 1.0e6, 50.0));  // bass pot (rhéostat)
    addC (1, 6, 0.02e-6, manCapStates[0][2].gc);               // mid cap
    addR (5, 6, juce::jmax ((1.0 - smoothedMid) * 25e3, 20.0));     // mid pot, haut
    G[6][6] += 1.0 / juce::jmax ((double) smoothedMid * 25e3, 20.0); // mid pot, bas -> GND

    for (int ch = 0; ch < 2; ++ch) // gc identique par canal (les états vPrev/iPrev restent)
        for (int i = 0; i < 3; ++i)
            manCapStates[ch][i].gc = manCapStates[0][i].gc;

    double inv[7][7] {};
    if (! invert7x7 (G, inv)) return;

    for (int i = 0; i < 7; ++i)
        for (int j = 0; j < 7; ++j)
            mnaInv[i][j] = inv[i][j];

    if (auto presence = juce::dsp::IIR::Coefficients<float>::makePeakFilter ((float) sr, 4500.0f, 0.8f,
                                                                             juce::Decibels::decibelsToGain (6.0f * smoothedPresenceLowman)))
        *presenceFilter.state = *presence;
    if (auto bright = juce::dsp::IIR::Coefficients<float>::makePeakFilter ((float) sr, 3000.0f, 0.8f,
                                                                           juce::Decibels::decibelsToGain (6.0f * smoothedBrightLowman)))
        *brightFilter.state = *bright;

    lastMnaBass = smoothedBass; lastMnaMid = smoothedMid; lastMnaTreble = smoothedTreble;
    lastAppliedPresenceLowman = smoothedPresenceLowman; lastAppliedBrightLowman = smoothedBrightLowman;
    lastMnaSampleRate = sr;
    mnaReady = true;
}

void BassmaniacsAudioProcessor::processLowmanStack (juce::AudioBuffer<float>& buffer, int startSample, int numSamplesToProcess)
{
    if (! mnaReady) return;

    // Compensation de la perte d'insertion du stack passif (+6,7 dB =
    // réponse a 100 Hz a midi, prototype Python) : comme le gain du
    // ou des étages suivants dans l'ampli réel.
    static constexpr double makeup = 2.16;
    static constexpr int capA[3] = { 0, 1, 1 }; // IN->Ttop, S->Tbot, S->MW
    static constexpr int capB[3] = { 2, 4, 6 };
    const double rinG = 1.0 / 1300.0;

    for (int ch = 0; ch < buffer.getNumChannels(); ++ch)
    {
        auto* d = buffer.getWritePointer (ch);
        auto& caps = manCapStates[juce::jmin (ch, 1)];

        for (int s = startSample; s < startSample + numSamplesToProcess; ++s)
        {
            double rhs[7] {};
            rhs[0] = d[s] * rinG; // source idéale derrière Rin
            for (int i = 0; i < 3; ++i)
            {
                const double inj = caps[i].gc * caps[i].vPrev + caps[i].iPrev;
                rhs[capA[i]] += inj;
                rhs[capB[i]] -= inj;
            }

            double v[7] {};
            for (int i = 0; i < 7; ++i)
                for (int j = 0; j < 7; ++j)
                    v[i] += mnaInv[i][j] * rhs[j];

            for (int i = 0; i < 3; ++i)
            {
                const double vNow = v[capA[i]] - v[capB[i]];
                const double iNew = caps[i].gc * (vNow - caps[i].vPrev) - caps[i].iPrev;
                caps[i].vPrev = vNow;
                caps[i].iPrev = iNew;
            }

            d[s] = (float) (v[3] * makeup); // OUT = curseur du pot Treble
        }
    }
}

void BassmaniacsAudioProcessor::updateToneStack (int dtSamples)
{
    auto sRate = getSampleRate();
    if (sRate <= 0.0) return;

    const float bVal = apvts.getRawParameterValue("BASS")->load();
    const float mVal = apvts.getRawParameterValue("MID")->load();
    const float tVal = apvts.getRawParameterValue("TREBLE")->load();

    // Modèle d'ampli et switches : Ultra Lo/Hi réservés à la SVT,
    // Presence/Bright au Lowman (bright cap : effet maximal à bas Gain).
    const bool ampLowman = apvts.getRawParameterValue("AMP_LOWMAN")->load() > 0.5f;
    const int midFreqIdx = juce::jlimit (0, 4, juce::roundToInt (apvts.getRawParameterValue("MID_FREQ")->load()));
    static const float svtMidFreqs[5] = { 220.0f, 450.0f, 800.0f, 1600.0f, 3000.0f };
    const float midFreqTargetHz = svtMidFreqs[midFreqIdx];
    const float ultraLoTarget = (! ampLowman && apvts.getRawParameterValue("ULTRA_LO")->load() > 0.5f) ? 1.0f : 0.0f;
    const float ultraHiTarget = (! ampLowman && apvts.getRawParameterValue("ULTRA_HI")->load() > 0.5f) ? 1.0f : 0.0f;
    // Presence/Bright : deux cibles, gatee modele pour la chaine SVT,
    // libre pour le stack Lowman (toujours calcule, item 28)
    const bool presenceOn = apvts.getRawParameterValue("PRESENCE_ON")->load() > 0.5f;
    const bool brightOn = apvts.getRawParameterValue("BRIGHT_ON")->load() > 0.5f;
    const float presenceTarget = (! ampLowman && presenceOn) ? 1.0f : 0.0f;
    const float presenceLowmanTarget = presenceOn ? 1.0f : 0.0f;
    const float brightAmount = (smoothedGain >= 0.0)
                                   ? juce::jlimit (0.0f, 1.0f, (7.0f - (float) smoothedGain) / 5.0f) : 0.0f;
    const float brightTarget = (ampLowman && brightOn) ? brightAmount : 0.0f;
    const float brightLowmanTarget = brightOn ? brightAmount : 0.0f;

    // Lissage sur ~20 ms : évite les clics quand les coefficients
    // changent brutalement d'un bloc à l'autre.
    if (! toneStackIsInitialised || sRate != lastToneStackSampleRate)
    {
        smoothedBass = bVal; smoothedMid = mVal; smoothedTreble = tVal;
        smoothedUltraLo = ultraLoTarget; smoothedUltraHi = ultraHiTarget;
        smoothedPresence = presenceTarget; smoothedBright = brightTarget;
        smoothedPresenceLowman = presenceLowmanTarget; smoothedBrightLowman = brightLowmanTarget;
        smoothedMidFreqHz = midFreqTargetHz;
        toneStackIsInitialised = true;
        lastToneStackSampleRate = sRate;
        lastAppliedBass = lastAppliedMid = lastAppliedTreble = -1.0f; // forcer le recalcul
        lastAppliedUltraLo = lastAppliedUltraHi = lastAppliedPresence = lastAppliedBright = -1.0f;
        lastAppliedPresenceLowman = lastAppliedBrightLowman = -1.0f;
        lastAppliedMidFreqHz = -1.0f;
    }
    else
    {
        const auto alpha = 1.0f - std::exp (-(float) std::max (1, dtSamples) / (0.02f * (float) sRate));
        smoothedBass   += (bVal - smoothedBass)   * alpha;
        smoothedMid    += (mVal - smoothedMid)    * alpha;
        smoothedTreble += (tVal - smoothedTreble) * alpha;
        smoothedUltraLo   += (ultraLoTarget - smoothedUltraLo)     * alpha;
        smoothedUltraHi   += (ultraHiTarget - smoothedUltraHi)     * alpha;
        smoothedPresence  += (presenceTarget - smoothedPresence)   * alpha;
        smoothedBright    += (brightTarget - smoothedBright)       * alpha;
        smoothedPresenceLowman += (presenceLowmanTarget - smoothedPresenceLowman) * alpha;
        smoothedBrightLowman   += (brightLowmanTarget - smoothedBrightLowman)     * alpha;
        smoothedMidFreqHz += (midFreqTargetHz - smoothedMidFreqHz) * alpha; // fondu du selecteur mediums
    }

    // Les deux stacks sont calcules a chaque bloc (item 28) : coefficients
    // SVT recalcules seulement s'ils ont bouge (cache), matrice Lowman
    // idem dans updateLowmanStack() appele en fin de fonction.
    const bool svtUnchanged = std::abs (smoothedBass - lastAppliedBass) < 1.0e-5f
        && std::abs (smoothedMid - lastAppliedMid) < 1.0e-5f
        && std::abs (smoothedTreble - lastAppliedTreble) < 1.0e-5f
        && std::abs (smoothedUltraLo - lastAppliedUltraLo) < 1.0e-5f
        && std::abs (smoothedUltraHi - lastAppliedUltraHi) < 1.0e-5f
        && std::abs (smoothedPresence - lastAppliedPresence) < 1.0e-5f
        && std::abs (smoothedBright - lastAppliedBright) < 1.0e-5f
        && std::abs (smoothedMidFreqHz - lastAppliedMidFreqHz) < 0.5f;

    if (! svtUnchanged)
    {
    // Voicing SVT de la chaine biquads (dediee SVT maintenant que les deux
    // stacks tournent en permanence) : Bass @55 Hz (40 Hz au manuel),
    // Mid au selecteur lisse 220..3k, Treble @4k
    const float bassFreq = 55.0f;
    const float midFreq = smoothedMidFreqHz;
    const float trebleFreq = 4000.0f;
    const float trebleDb = smoothedTreble * 24.0f - 12.0f + 6.0f * smoothedBright;

    auto low = juce::dsp::IIR::Coefficients<float>::makeLowShelf(sRate, bassFreq, 0.7f, juce::Decibels::decibelsToGain(smoothedBass * 24.0f - 12.0f));
    auto mid = juce::dsp::IIR::Coefficients<float>::makePeakFilter(sRate, midFreq, 0.5f, juce::Decibels::decibelsToGain(smoothedMid * 24.0f - 12.0f));
    auto high = juce::dsp::IIR::Coefficients<float>::makeHighShelf(sRate, trebleFreq, 0.7f, juce::Decibels::decibelsToGain(trebleDb));
    auto ultraLo = juce::dsp::IIR::Coefficients<float>::makePeakFilter(sRate, 500.0f, 0.6f, juce::Decibels::decibelsToGain(-9.0f * smoothedUltraLo));
    auto ultraHi = juce::dsp::IIR::Coefficients<float>::makeHighShelf(sRate, 8000.0f, 0.7f, juce::Decibels::decibelsToGain(9.0f * smoothedUltraHi));
    auto presence = juce::dsp::IIR::Coefficients<float>::makePeakFilter(sRate, 4500.0f, 0.8f, juce::Decibels::decibelsToGain(6.0f * smoothedPresence));

    if (low && mid && high && ultraLo && ultraHi && presence)
    {
        // Copie des valeurs dans les états du duplicateur
        *toneStackChain.get<0>().state = *low;
        *toneStackChain.get<1>().state = *mid;
        *toneStackChain.get<2>().state = *high;
        *toneStackChain.get<3>().state = *ultraLo;
        *toneStackChain.get<4>().state = *ultraHi;
        *toneStackChain.get<5>().state = *presence;

        lastAppliedBass = smoothedBass;
        lastAppliedMid = smoothedMid;
        lastAppliedTreble = smoothedTreble;
        lastAppliedUltraLo = smoothedUltraLo;
        lastAppliedUltraHi = smoothedUltraHi;
        lastAppliedPresence = smoothedPresence;
        lastAppliedBright = smoothedBright;
        lastAppliedMidFreqHz = smoothedMidFreqHz;
    }
    }

    updateLowmanStack();
}

// Limiteur lookahead : le signal est retardé de N échantillons dans un
// anneau pendant qu'on regarde le pic des N prochains échantillons déjà
// reçus. Attaque anticipée (pas de distorsion d'attaque sur la basse),
// release exponentielle ~100 ms. Plafond -1 dBFS, gain lié sur les 2 canaux.
// Sans dépassement, le gain reste à 1.0 : aucun traitement, aucun gate.
void BassmaniacsAudioProcessor::processLimiter (juce::AudioBuffer<float>& buffer, bool enabled)
{
    if (limiterDelayBuffer.getNumSamples() == 0 || limiterLookaheadSamples <= 0)
        return;

    const int numChannels = juce::jmin (buffer.getNumChannels(), limiterDelayBuffer.getNumChannels());
    const int numSamples = buffer.getNumSamples();
    const long long capacity = limiterDelayBuffer.getNumSamples();
    const long long writePos = limiterWritePosition;
    const long long readPos = writePos - limiterLookaheadSamples;

    auto ringIndex = [capacity] (long long pos)
    {
        auto r = pos % capacity;
        return static_cast<int> (r < 0 ? r + capacity : r);
    };

    // 1. Écrit le bloc courant dans l'anneau
    for (int ch = 0; ch < numChannels; ++ch)
    {
        auto* ring = limiterDelayBuffer.getWritePointer (ch);
        const auto* in = buffer.getReadPointer (ch);
        for (int i = 0; i < numSamples; ++i)
            ring[ringIndex (writePos + i)] = in[i];
    }

    // 2. Pic et première violation du plafond sur la fenêtre
    // [sortie du bloc .. fin du bloc courant déjà reçu] (détection liée).
    // La fenêtre inclut le bloc courant : le pic est vu N échantillons
    // avant sa sortie, pas un bloc trop tard.
    const float ceiling = 0.891251f; // -1 dBFS
    float peak = 0.0f;
    long long firstViolation = -1;
    for (int ch = 0; ch < numChannels; ++ch)
    {
        const auto* ring = limiterDelayBuffer.getReadPointer (ch);
        for (long long pos = readPos; pos < writePos + numSamples; ++pos)
        {
            const float v = std::abs (ring[ringIndex (pos)]);
            peak = juce::jmax (peak, v);
            if (firstViolation < 0 && v > ceiling)
                firstViolation = pos;
        }
    }

    // 3. Gain visé. Attaque : rampe qui atteint la cible exactement à la
    // première violation (validée en simulation, tous blocs confondus).
    // Sinon : retour exponentiel vers la cible (~100 ms).
    const float targetGain = (enabled && peak > ceiling) ? ceiling / peak : 1.0f;
    const float startGain = limiterGain;
    const bool attackNeeded = enabled && targetGain < startGain && firstViolation >= 0;
    const long long deadlineOffset = attackNeeded ? (firstViolation - readPos) : 0;

    float endGain = startGain;
    if (attackNeeded)
    {
        endGain = deadlineOffset >= numSamples && deadlineOffset > 0
            ? startGain + (targetGain - startGain) * ((float) numSamples / (float) deadlineOffset)
            : targetGain;
    }
    else if (auto sr = getSampleRate(); sr > 0.0)
    {
        const auto alpha = 1.0 - std::exp (-(double) numSamples / (0.1 * sr));
        endGain = static_cast<float> (startGain + (targetGain - startGain) * alpha);
    }

    // 4. Sortie retardée, gain échantillon par échantillon
    for (int ch = 0; ch < numChannels; ++ch)
    {
        const auto* ring = limiterDelayBuffer.getReadPointer (ch);
        auto* out = buffer.getWritePointer (ch);
        for (int i = 0; i < numSamples; ++i)
        {
            float g;
            if (attackNeeded)
                g = (deadlineOffset <= 0 || i >= deadlineOffset) ? targetGain
                    : startGain + (targetGain - startGain) * ((float) i / (float) deadlineOffset);
            else
            {
                const float t = numSamples > 1 ? (float) i / (float) (numSamples - 1) : 1.0f;
                g = startGain + (endGain - startGain) * t;
            }
            out[i] = ring[ringIndex (readPos + i)] * g;
        }
    }

    limiterGain = endGain;
    limiterGainMeter.store (limiterGain, std::memory_order_relaxed); // metering GR de l'éditeur
    limiterWritePosition = writePos + numSamples;
}

/*void BassmaniacsAudioProcessor::loadImpulseResponse(const juce::File& file)
{
    cabinetSim.loadImpulseResponse(file, 
                                   juce::dsp::Convolution::Stereo::yes, 
                                   juce::dsp::Convolution::Trim::yes, 0, 
                                   juce::dsp::Convolution::Normalise::yes);
    irIsLoaded = true;
}*/

//==============================================================================
int BassmaniacsAudioProcessor::getNumPrograms() { return 1; }
int BassmaniacsAudioProcessor::getCurrentProgram() { return 0; }
void BassmaniacsAudioProcessor::setCurrentProgram (int index) { juce::ignoreUnused(index); }
const juce::String BassmaniacsAudioProcessor::getProgramName (int index) { juce::ignoreUnused(index); return {}; }
void BassmaniacsAudioProcessor::changeProgramName (int index, const juce::String& newName) { juce::ignoreUnused(index, newName); }
void BassmaniacsAudioProcessor::releaseResources() {}

#ifndef JucePlugin_PreferredChannelConfigurations
bool BassmaniacsAudioProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    // On accepte uniquement la sortie stéréo
    return layouts.getMainOutputChannelSet() == juce::AudioChannelSet::stereo();
}
#endif

// Migration d'identifiant de parametre (item 31) : les anciennes sessions
// et presets utilisateur stockent AMP_BASSMAN ; le parametre s'appelle
// desormais AMP_LOWMAN. Sans ce renommage silencieux a la restauration,
// l'ancien reglage d'ampli serait perdu (defaut Stack).
static void migrateAmpParamId (juce::ValueTree& state)
{
    for (int i = 0; i < state.getNumChildren(); ++i)
    {
        auto child = state.getChild (i);
        if (child["id"].toString() == "AMP_BASSMAN")
            child.setProperty ("id", "AMP_LOWMAN", nullptr);
    }
}

void BassmaniacsAudioProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    auto state = apvts.copyState();
    std::unique_ptr<juce::XmlElement> xml (state.createXml());
    // Sauvegarde le chemin de l'IR pour la recharger à la réouverture du projet
    if (currentIRFile.existsAsFile())
        xml->setAttribute ("currentIRFile", currentIRFile.getFullPathName());
    xml->setAttribute ("currentPreset", currentPresetIndex);
    xml->setAttribute ("presetTrimDb", juce::Decibels::gainToDecibels (presetTrimGain.load()));
    xml->setAttribute ("currentUserPreset", currentUserPresetName);
    xml->setAttribute ("luxurySkin", skinIndex == 1 ? 1 : 0); // compat anciens chargements
    xml->setAttribute ("skinIndex", skinIndex);
    copyXmlToBinary (*xml, destData);
}

void BassmaniacsAudioProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    std::unique_ptr<juce::XmlElement> xmlState (getXmlFromBinary (data, sizeInBytes));
    if (xmlState.get() != nullptr)
        if (xmlState->hasTagName (apvts.state.getType()))
        {
            {
                auto restoredTree = juce::ValueTree::fromXml (*xmlState);
                migrateAmpParamId (restoredTree);
                apvts.replaceState (restoredTree);
            }

            // Métadonnée d'affichage uniquement : les paramètres restaurés
            // ci-dessus font foi (on ne ré-applique pas le preset).
            currentPresetIndex = xmlState->getIntAttribute ("currentPreset", -1);
            // Trim : valeur sauvegardée si présente (sessions item 20+), sinon
            // déduit de l'index du preset d'usine (anciennes sessions).
            if (xmlState->hasAttribute ("presetTrimDb"))
                presetTrimGain.store (juce::Decibels::decibelsToGain ((float) xmlState->getDoubleAttribute ("presetTrimDb", 0.0)));
            else if (currentPresetIndex >= 0 && currentPresetIndex < getNumPresets())
                presetTrimGain.store (juce::Decibels::decibelsToGain (presets[currentPresetIndex].trimDb));
            else
                presetTrimGain.store (1.0f);
            currentUserPresetName = xmlState->getStringAttribute ("currentUserPreset");
            // Peau : skinIndex prime, sinon ancien booleen luxurySkin
            skinIndex = xmlState->hasAttribute ("skinIndex")
                            ? juce::jlimit (0, numSkins - 1, xmlState->getIntAttribute ("skinIndex", 0))
                            : (xmlState->getIntAttribute ("luxurySkin", 0) != 0 ? 1 : 0);

            const juce::File restoredIR (xmlState->getStringAttribute ("currentIRFile"));
            if (restoredIR.existsAsFile())
                loadImpulseResponse (restoredIR);
        }
}

juce::AudioProcessorEditor* BassmaniacsAudioProcessor::createEditor() 
{ 
    return new BassmaniacsAudioProcessorEditor (*this); 
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new BassmaniacsAudioProcessor();
}

void BassmaniacsAudioProcessor::updateIRList(const juce::File& file)
{
    currentDirectory = file.getParentDirectory();
    // Tous les formats acceptés par le sélecteur, triés naturellement
    irFiles.clear();
    for (auto* ext : { "*.wav", "*.aif", "*.aiff", "*.flac" })
        irFiles.addArray (currentDirectory.findChildFiles (juce::File::TypesOfFileToFind::findFiles, false, ext));
    juce::File::NaturalFileComparator comparator (false);
    irFiles.sort (comparator);
    
    for (int i = 0; i < irFiles.size(); ++i)
    {
        if (irFiles[i] == file)
        {
            currentIRIndex = i;
            break;
        }
    }
}

void BassmaniacsAudioProcessor::loadNextIR()
{
    if (irFiles.size() <= 0) return;
    currentIRIndex = (currentIRIndex + 1) % irFiles.size();
    loadImpulseResponse(irFiles[currentIRIndex]);
}

void BassmaniacsAudioProcessor::loadPreviousIR()
{
    if (irFiles.size() <= 0) return;
    currentIRIndex = (currentIRIndex - 1 + irFiles.size()) % irFiles.size();
    loadImpulseResponse(irFiles[currentIRIndex]);
}

// Compensation de niveau d'une IR (item 20, 13/12) : JUCE normalise
// l'IR par 0.125/√Σh² (énergie) — référence large bande qui, sur une basse
// réelle, laisse ~+14 dB de trop (gain effectif ~-4 dB dans la passe-bas
// 80-125 Hz d'une enceinte plutôt que -18 dB). On recalibre ici : DFT
// directe de l'IR brute, magnitude moyenne (par canal) à 80/100/125 Hz,
// moyenne géométrique, multipliée par le facteur JUCE exact
// (0.125/√max Σh²) ; la compensation met cette moyenne géométrique à 0 dB.
// Validé sur le pack Shift Line (12 IR) : sortie Clean DI alignée à ±1 dB
// de la voie sans IR (moyenne géométrique 80-125 Hz, écart-type 0,47 dB).
// Borne de sécurité [0.25 .. 16] pour les IR dégénérées.
double BassmaniacsAudioProcessor::computeIrCompensationGain (const juce::File& file)
{
    juce::AudioFormatManager manager;
    manager.registerBasicFormats();
    std::unique_ptr<juce::AudioFormatReader> reader (manager.createReaderFor (file));
    if (reader == nullptr) return 8.0; // repli historique

    const int numChannels = juce::jlimit (1, 2, (int) reader->numChannels);
    const int64_t maxLength = std::min<int64_t> (reader->lengthInSamples,
                                                   (int64_t) (reader->sampleRate * 4.0)); // 4 s max suffisent
    if (maxLength <= 0) return 8.0;

    juce::AudioBuffer<float> buffer (numChannels, (int) maxLength);
    reader->read (buffer.getArrayOfWritePointers(), numChannels, 0, (int) maxLength);

    double maxSumSquared = 0.0;
    for (int ch = 0; ch < numChannels; ++ch)
    {
        const float* d = buffer.getReadPointer (ch);
        double sum = 0.0;
        for (int64_t s = 0; s < maxLength; ++s) sum += (double) d[s] * d[s];
        maxSumSquared = juce::jmax (maxSumSquared, sum);
    }
    if (maxSumSquared < 1.0e-12) return 1.0;
    const double juceFactor = 0.125 / std::sqrt (maxSumSquared);

    static const double freqs[] = { 80.0, 100.0, 125.0 };
    double logSum = 0.0;
    for (double f : freqs)
    {
        double magSum = 0.0;
        const double step = -2.0 * juce::MathConstants<double>::pi * f / reader->sampleRate;
        for (int ch = 0; ch < numChannels; ++ch)
        {
            const float* d = buffer.getReadPointer (ch);
            double re = 0.0, im = 0.0;
            for (int64_t s = 0; s < maxLength; ++s)
            {
                const double angle = step * (double) s;
                re += (double) d[s] * std::cos (angle);
                im += (double) d[s] * std::sin (angle);
            }
            magSum += std::sqrt (re * re + im * im);
        }
        const double mag = magSum / numChannels * juceFactor;
        logSum += std::log (juce::jmax (mag, 1.0e-12));
    }

    const double geoMag = std::exp (logSum / 3.0);
    if (geoMag <= 0.0) return 8.0;
    return juce::jlimit (0.25, 16.0, 1.0 / geoMag);
}

// Modifie aussi ta fonction existante loadImpulseResponse :
void BassmaniacsAudioProcessor::loadImpulseResponse(const juce::File& file)
{
    if (!file.existsAsFile()) return;

    cabinetSim.loadImpulseResponse(file, 
                                   juce::dsp::Convolution::Stereo::yes, 
                                   juce::dsp::Convolution::Trim::yes, 0, 
                                   juce::dsp::Convolution::Normalise::yes);
    
    currentIRName = file.getFileNameWithoutExtension();
    currentIRFile = file;
    irIsLoaded = true;
    irCompensationGain.store (computeIrCompensationGain (file));
    
    if (currentDirectory != file.getParentDirectory())
        updateIRList(file);
}