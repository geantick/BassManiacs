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
    return { params.begin(), params.end() };
}

//==============================================================================
const BassmaniacsAudioProcessor::Preset BassmaniacsAudioProcessor::presets[] =
{
    // nom            Gain  Bass   Mid   Treble Volume IR_Gain Drive
    { "Clean DI",       2.0f, 0.55f, 0.50f, 0.50f, 0.5f, 0.0f, false },
    { "Finger Classic", 3.0f, 0.65f, 0.50f, 0.45f, 0.5f, 0.0f, true  },
    { "Pick Attack",    4.5f, 0.50f, 0.60f, 0.75f, 0.5f, 0.0f, true  },
    { "Modern Drive",   7.0f, 0.60f, 0.45f, 0.60f, 0.5f, 3.0f, true  },
    { "Sub Dub",        2.5f, 0.85f, 0.35f, 0.30f, 0.5f, 0.0f, true  },
    { "Slap Scoop",     3.5f, 0.75f, 0.25f, 0.70f, 0.5f, 0.0f, true  },
};

int BassmaniacsAudioProcessor::getNumPresets() const
{
    return (int) (sizeof (presets) / sizeof (presets[0]));
}

juce::String BassmaniacsAudioProcessor::getPresetName (int index) const
{
    return (index >= 0 && index < getNumPresets()) ? juce::String (presets[index].name) : juce::String ("Custom");
}

void BassmaniacsAudioProcessor::applyPreset (int index)
{
    if (index < 0 || index >= getNumPresets())
        return;

    const auto& p = presets[index];
    auto setParam = [this] (const char* id, float value)
    {
        if (auto* param = apvts.getParameter (id))
            param->setValueNotifyingHost (param->convertTo0to1 (value));
    };

    setParam ("GAIN", p.gain);
    setParam ("BASS", p.bass);
    setParam ("MID", p.mid);
    setParam ("TREBLE", p.treble);
    setParam ("VOLUME", p.volume);
    setParam ("IR_GAIN", p.irGain);
    setParam ("DRIVE_ON", p.drive ? 1.0f : 0.0f);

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

    updateToneStack(); 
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

    updateToneStack();

    // 2. RÉCUPÉRATION UNIQUE DES PARAMÈTRES (Pas de redéfinition ici)
    const float gainRaw = apvts.getRawParameterValue("GAIN")->load();
    const float volRaw = apvts.getRawParameterValue("VOLUME")->load();
    const float irGainDb = apvts.getRawParameterValue("IR_GAIN")->load();
    const bool driveOn = apvts.getRawParameterValue("DRIVE_ON")->load() > 0.5f;
    const bool limiterOn = apvts.getRawParameterValue("LIMITER_ON")->load() > 0.5f;

    // Lissage du gain sur ~20 ms (anti-zipper quand on tourne le knob)
    if (smoothedGain < 0.0)
        smoothedGain = gainRaw;
    else if (auto sr = getSampleRate(); sr > 0.0)
    {
        const auto alpha = 1.0 - std::exp (-(double) std::max (1, getBlockSize()) / (0.02 * sr));
        smoothedGain += ((double) gainRaw - smoothedGain) * alpha;
    }

    // Compensation du gain d'IR : JUCE normalise l'énergie de l'IR à
    // 0.125/√Σh² (juce_Convolution.cpp), soit -18.06 dB systématiques.
    // Le facteur x8 ramène le niveau RMS à celui du dry ; IR_GAIN (dB)
    // permet ensuite d'ajuster. Lissage ~20 ms comme le gain de saturation.
    const double irGainTarget = (double) juce::Decibels::decibelsToGain (irGainDb) * 8.0;
    if (smoothedIrGain < 0.0)
        smoothedIrGain = irGainTarget;
    else if (auto sr = getSampleRate(); sr > 0.0)
    {
        const auto alpha = 1.0 - std::exp (-(double) std::max (1, getBlockSize()) / (0.02 * sr));
        smoothedIrGain += (irGainTarget - smoothedIrGain) * alpha;
    }

    // 3. DSP - SATURATION SUR-ÉCHANTILLONNÉE x4 (anti-aliasing)
    juce::dsp::AudioBlock<float> block(buffer);
    auto upBlock = oversampling.processSamplesUp (block);

    const float gainFactor = static_cast<float> (smoothedGain) * 1.5f;
    for (size_t ch = 0; ch < upBlock.getNumChannels(); ++ch)
    {
        float* data = upBlock.getChannelPointer(ch);

        for (size_t s = 0; s < upBlock.getNumSamples(); ++s)
        {
            // On utilise un multiplicateur de 1.5f pour bien entendre la saturation
            float inputSignal = data[s] * gainFactor;

            if (driveOn)
            {
                // Saturation typée "Drive" (Asymétrique pour plus de grain)
                if (inputSignal > 0.0f)
                    data[s] = std::tanh(inputSignal);
                else
                    data[s] = std::tanh(inputSignal * 0.6f) * 1.4f;
            }
            else
            {
                // Mode Clean : linéaire sous le genou (0.8), soft-knee tanh
                // au-dessus seulement. Même gain petits signaux qu'avant
                // (inputSignal * 0.5), mais plus aucune coloration en dessous.
                const float y = inputSignal * 0.5f;
                const float knee = 0.8f;
                if (y > knee)
                    data[s] = knee + 0.2f * std::tanh ((y - knee) / 0.2f);
                else if (y < -knee)
                    data[s] = -knee + 0.2f * std::tanh ((y + knee) / 0.2f);
                else
                    data[s] = y;
            }
        }
    }

    oversampling.processSamplesDown (block);

    // 4. EQ & IR (le bloc a déjà été défini pour l'oversampling)
    juce::dsp::ProcessContextReplacing<float> context(block);

    toneStackChain.process(context);

    if (irIsLoaded.load())
    {
        cabinetSim.process(context);
        buffer.applyGain(static_cast<float>(smoothedIrGain));
    }

    // 5. VOLUME FINAL
    buffer.applyGain(volRaw);

    // 6. LIMITER DE SÉCURITÉ (dernier maillon : protège aussi après le Volume)
    processLimiter (buffer, limiterOn);

    // 7. SÉCURITÉ ANTI-NaN (On garde le nettoyage pour la stabilité)
    for (int ch = 0; ch < buffer.getNumChannels(); ++ch)
    {
        float* data = buffer.getWritePointer(ch);
        for (int s = 0; s < numSamples; ++s)
        {
            if (std::isnan(data[s]) || std::isinf(data[s]))
                data[s] = 0.0f;
        }
    }
}
void BassmaniacsAudioProcessor::updateToneStack()
{
    auto sRate = getSampleRate();
    if (sRate <= 0.0) return;

    const float bVal = apvts.getRawParameterValue("BASS")->load();
    const float mVal = apvts.getRawParameterValue("MID")->load();
    const float tVal = apvts.getRawParameterValue("TREBLE")->load();

    // Lissage sur ~20 ms : évite les clics quand les coefficients
    // changent brutalement d'un bloc à l'autre.
    if (! toneStackIsInitialised || sRate != lastToneStackSampleRate)
    {
        smoothedBass = bVal; smoothedMid = mVal; smoothedTreble = tVal;
        toneStackIsInitialised = true;
        lastToneStackSampleRate = sRate;
        lastAppliedBass = lastAppliedMid = lastAppliedTreble = -1.0f; // forcer le recalcul
    }
    else
    {
        const auto alpha = 1.0f - std::exp (-(float) std::max (1, getBlockSize()) / (0.02f * (float) sRate));
        smoothedBass   += (bVal - smoothedBass)   * alpha;
        smoothedMid    += (mVal - smoothedMid)    * alpha;
        smoothedTreble += (tVal - smoothedTreble) * alpha;
    }

    // Rien n'a bougé depuis les derniers coefficients appliqués : on saute
    // le recalcul IIR (c'était le cas à chaque bloc jusqu'ici).
    if (std::abs (smoothedBass - lastAppliedBass) < 1.0e-5f
        && std::abs (smoothedMid - lastAppliedMid) < 1.0e-5f
        && std::abs (smoothedTreble - lastAppliedTreble) < 1.0e-5f)
        return;

    // Calcul des coefficients (Shelf pour Bass/Treble, Peak pour Mid)
    auto low = juce::dsp::IIR::Coefficients<float>::makeLowShelf(sRate, 180.0f, 0.7f, juce::Decibels::decibelsToGain(smoothedBass * 24.0f - 12.0f));
    auto mid = juce::dsp::IIR::Coefficients<float>::makePeakFilter(sRate, 600.0f, 0.5f, juce::Decibels::decibelsToGain(smoothedMid * 24.0f - 12.0f));
    auto high = juce::dsp::IIR::Coefficients<float>::makeHighShelf(sRate, 3500.0f, 0.7f, juce::Decibels::decibelsToGain(smoothedTreble * 24.0f - 12.0f));

    if (low && mid && high)
    {
        // Copie des valeurs dans les états du duplicateur
        *toneStackChain.get<0>().state = *low;
        *toneStackChain.get<1>().state = *mid;
        *toneStackChain.get<2>().state = *high;

        lastAppliedBass = smoothedBass;
        lastAppliedMid = smoothedMid;
        lastAppliedTreble = smoothedTreble;
    }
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

void BassmaniacsAudioProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    auto state = apvts.copyState();
    std::unique_ptr<juce::XmlElement> xml (state.createXml());
    // Sauvegarde le chemin de l'IR pour la recharger à la réouverture du projet
    if (currentIRFile.existsAsFile())
        xml->setAttribute ("currentIRFile", currentIRFile.getFullPathName());
    xml->setAttribute ("currentPreset", currentPresetIndex);
    xml->setAttribute ("luxurySkin", luxurySkin ? 1 : 0);
    copyXmlToBinary (*xml, destData);
}

void BassmaniacsAudioProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    std::unique_ptr<juce::XmlElement> xmlState (getXmlFromBinary (data, sizeInBytes));
    if (xmlState.get() != nullptr)
        if (xmlState->hasTagName (apvts.state.getType()))
        {
            apvts.replaceState (juce::ValueTree::fromXml (*xmlState));

            // Métadonnée d'affichage uniquement : les paramètres restaurés
            // ci-dessus font foi (on ne ré-applique pas le preset).
            currentPresetIndex = xmlState->getIntAttribute ("currentPreset", -1);
            luxurySkin = xmlState->getIntAttribute ("luxurySkin", 0) != 0;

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
    
    if (currentDirectory != file.getParentDirectory())
        updateIRList(file);
}