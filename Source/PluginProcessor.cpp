#include "PluginProcessor.h"
#include "PluginEditor.h"
#include <memory>

//==============================================================================
BassmaniacsAudioProcessor::BassmaniacsAudioProcessor()
    : AudioProcessor (BusesProperties()
                      .withInput  ("Input",  juce::AudioChannelSet::stereo(), true)
                      .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      oversampling (2, 0, juce::dsp::Oversampling<float>::filterHalfBandPolyphaseIIR, true),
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
    params.push_back(std::make_unique<juce::AudioParameterFloat>("GAIN", "Gain", 0.0f, 10.0f, 5.0f));
    params.push_back(std::make_unique<juce::AudioParameterFloat>("BASS", "Bass", 0.0f, 1.0f, 0.5f));
    params.push_back(std::make_unique<juce::AudioParameterFloat>("MID", "Mid", 0.0f, 1.0f, 0.5f));
    params.push_back(std::make_unique<juce::AudioParameterFloat>("TREBLE", "Treble", 0.0f, 1.0f, 0.5f));
    params.push_back(std::make_unique<juce::AudioParameterFloat>("VOLUME", "Volume", 0.0f, 1.0f, 0.5f));
    params.push_back(std::make_unique<juce::AudioParameterBool>("DRIVE_ON", "Drive Mode", true));
    return { params.begin(), params.end() };
}

void BassmaniacsAudioProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    juce::dsp::ProcessSpec spec;
    spec.sampleRate = sampleRate;
    spec.maximumBlockSize = samplesPerBlock;
    spec.numChannels = 2; // Forcer 2 canaux

    oversampling.reset();
    oversampling.initProcessing(static_cast<size_t>(samplesPerBlock));
    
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

    // 1. SÉCURITÉ MONO->STÉRÉO
    if (buffer.getNumChannels() >= 2)
    {
        auto* leftRead = buffer.getReadPointer(0);
        auto* rightWrite = buffer.getWritePointer(1);
        juce::FloatVectorOperations::copy(rightWrite, leftRead, numSamples);
    }

    updateToneStack();

    // 2. RÉCUPÉRATION UNIQUE DES PARAMÈTRES (Pas de redéfinition ici)
    const float gainRaw = apvts.getRawParameterValue("GAIN")->load();
    const float volRaw = apvts.getRawParameterValue("VOLUME")->load();
    const bool driveOn = apvts.getRawParameterValue("DRIVE_ON")->load() > 0.5f;

    // 3. DSP - SATURATION
    for (int ch = 0; ch < buffer.getNumChannels(); ++ch)
    {
        float* data = buffer.getWritePointer(ch);
        
        for (int s = 0; s < numSamples; ++s)
        {
            // On utilise un multiplicateur de 1.5f pour bien entendre la saturation
            float inputSignal = data[s] * (gainRaw * 1.5f);
            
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
                // Mode Clean : Simple limiteur transparent
                data[s] = std::tanh(inputSignal * 0.5f);
            }
        }
    }

    // 4. EQ & IR
    juce::dsp::AudioBlock<float> block(buffer);
    juce::dsp::ProcessContextReplacing<float> context(block);

    toneStackChain.process(context);

    if (irIsLoaded.load())
        cabinetSim.process(context);

    // 5. VOLUME FINAL
    buffer.applyGain(volRaw);

    // 6. SÉCURITÉ ANTI-NaN (On garde le nettoyage pour la stabilité)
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

    float bVal = apvts.getRawParameterValue("BASS")->load();
    float mVal = apvts.getRawParameterValue("MID")->load();
    float tVal = apvts.getRawParameterValue("TREBLE")->load();

    // Calcul des coefficients (Shelf pour Bass/Treble, Peak pour Mid)
    auto low = juce::dsp::IIR::Coefficients<float>::makeLowShelf(sRate, 180.0f, 0.7f, juce::Decibels::decibelsToGain(bVal * 24.0f - 12.0f));
    auto mid = juce::dsp::IIR::Coefficients<float>::makePeakFilter(sRate, 600.0f, 0.5f, juce::Decibels::decibelsToGain(mVal * 24.0f - 12.0f));
    auto high = juce::dsp::IIR::Coefficients<float>::makeHighShelf(sRate, 3500.0f, 0.7f, juce::Decibels::decibelsToGain(tVal * 24.0f - 12.0f));

    if (low && mid && high)
    {
        // Copie des valeurs dans les états du duplicateur
        *toneStackChain.get<0>().state = *low;
        *toneStackChain.get<1>().state = *mid;
        *toneStackChain.get<2>().state = *high;
    }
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
    copyXmlToBinary (*xml, destData);
}

void BassmaniacsAudioProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    std::unique_ptr<juce::XmlElement> xmlState (getXmlFromBinary (data, sizeInBytes));
    if (xmlState.get() != nullptr)
        if (xmlState->hasTagName (apvts.state.getType()))
            apvts.replaceState (juce::ValueTree::fromXml (*xmlState));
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
    // Correction : findChildFiles au lieu de findAllFilesWithin
    irFiles = currentDirectory.findChildFiles(juce::File::TypesOfFileToFind::findFiles, false, "*.wav");
    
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
    irIsLoaded = true;
    
    if (currentDirectory != file.getParentDirectory())
        updateIRList(file);
}