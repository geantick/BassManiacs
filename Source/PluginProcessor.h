#pragma once
#include <JuceHeader.h>

class BassmaniacsAudioProcessor  : public juce::AudioProcessor
{
public:
    BassmaniacsAudioProcessor();
    ~BassmaniacsAudioProcessor() override = default;
    
    void loadImpulseResponse(const juce::File& file);

    // Peau de l'éditeur (persistée dans l'état, hors paramètres APVTS) :
    // index de peau (0 Classic, 1 Luxury, 2 Steampunk, 3 Thrash, 4 Tweed,
    // 5 Noir, 6 Cabinet — items 23/24 ; noms generiques en diffusion, item 31).
    // get/setLuxurySkin conserves pour compatibilite.
    static constexpr int numSkins = 7;
    int getSkinIndex() const { return skinIndex; }
    void setSkinIndex (int newIndex) { skinIndex = juce::jlimit (0, numSkins - 1, newIndex); }
    bool getLuxurySkin() const { return skinIndex == 1; }
    void setLuxurySkin (bool shouldUseLuxurySkin) { skinIndex = shouldUseLuxurySkin ? 1 : 0; }

    // Presets d'usine (internes, l'API programs VST reste inchangée)
    int getNumPresets() const;
    juce::String getPresetName (int index) const;
    int getCurrentPresetIndex() const { return currentPresetIndex; }
    void applyPreset (int index);

    // Presets utilisateur (fichiers XML, etat APVTS complet + IR associee)
    juce::File getUserPresetsDirectory();
    bool saveUserPreset (const juce::File& file);
    bool loadUserPreset (const juce::File& file);

    // Navigation unifiee des presets (item 22) : les presets utilisateur
    // font partie du meme cycle que les presets d'usine (< > de l'editeur),
    // au lieu d'etre perdus des qu'on fait defiler les presets d'usine.
    int getNumSelections();              // presets d'usine + fichiers utilisateur
    int getCurrentSelectionIndex();      // -1 si reglages libres sans nom
    void applySelection (int selectionIndex);
    juce::String getCurrentPresetDisplayName() const;

    // Pic d'entrée depuis le dernier relevé (LED clip de l'éditeur, thread-safe)
    float takeInputPeak() { return inputPeak.exchange (0.0f); }

    // Metering de sortie (même principe, thread-safe)
    float takeOutputPeak() { return outputPeak.exchange (0.0f); }
    float getLimiterGainMeter() const { return limiterGainMeter.load (std::memory_order_relaxed); }

    // Méthodes standards JUCE
    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "Bassmaniacs"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }

   int getNumPrograms() override;
int getCurrentProgram() override;
void setCurrentProgram (int index) override;
const juce::String getProgramName (int index) override;
void changeProgramName (int index, const juce::String& newName) override;

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;
    void loadNextIR();
void loadPreviousIR();
juce::String getActiveIRName() const { return currentIRName; }
juce::File getCurrentIRFile() const { return currentIRFile; }

    #ifndef JucePlugin_PreferredChannelConfigurations
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    #endif

    // Paramètres exposés à l'AudioProcessorValueTreeState
    juce::AudioProcessorValueTreeState apvts;

private:
    juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();
    
    std::atomic<bool> irIsLoaded { false };
    std::atomic<bool> isDriveMode { true };
    // Compensation de niveau de l'IR chargée (linéaire), recalculée à chaque
    // chargement selon la réponse passe-bas de l'IR (voir
    // computeIrCompensationGain) ; presetTrimGain = trim interne du preset
    // d'usine actif (1.0 = aucun).
    std::atomic<double> irCompensationGain { 8.0 }; // défaut historique si calcul impossible
    std::atomic<float> presetTrimGain { 1.0f };
    juce::dsp::Oversampling<float> oversampling;
    juce::dsp::Convolution cabinetSim;
    
    juce::String currentIRName { "Aucune IR" };
    juce::File currentIRFile;
juce::File currentDirectory;
juce::Array<juce::File> irFiles;
int currentIRIndex = -1;
void updateIRList(const juce::File& file);
juce::Array<juce::File> getUserPresetFiles(); // tries par nom naturel, du LOAD/SAVE PRESET
double computeIrCompensationGain (const juce::File& file); // calibration passe-bas (notes, item 20)
    
    // On définit le type de filtre : un duplicateur qui gère le mono vers stéréo
    using FilterType = juce::dsp::IIR::Filter<float>;
    using StereoFilter = juce::dsp::ProcessorDuplicator<FilterType, juce::dsp::IIR::Coefficients<float>>;

    // La chaîne utilise maintenant des filtres stéréo.
    // Tone stack : Bass, Mid, Treble, Ultra Lo (pic), Ultra Hi (shelf), Presence (pic)
    juce::dsp::ProcessorChain<StereoFilter, StereoFilter, StereoFilter,
                              StereoFilter, StereoFilter, StereoFilter> toneStackChain;

    // Cab de secours quand aucune IR n'est chargée (HP + creux bas-mid + rolloff aigu)
    juce::dsp::ProcessorChain<StereoFilter, StereoFilter, StereoFilter> cabFallbackChain;

    // Mode Bassman : tone stack FMV reel (MNA trapézoidal, voir updateBassmanStack)
    // + Presence/Bright simplifiés en filtres séparés après le stack
    StereoFilter presenceFilter, brightFilter;
    struct CapState { double gc { 0.0 }, vPrev { 0.0 }, iPrev { 0.0 }; };
    CapState manCapStates[2][3]; // [canal][cap : treble, bass, mid]
    double mnaInv[7][7] {};
    bool mnaReady { false };
    float lastMnaBass { -1.0f }, lastMnaMid { -1.0f }, lastMnaTreble { -1.0f };
    double lastMnaSampleRate { 0.0 };
    std::atomic<float> inputPeak { 0.0f };
    std::atomic<float> outputPeak { 0.0f };
    std::atomic<float> limiterGainMeter { 1.0f };

    // Lissage des paramètres audio (anti-zipper) et cache des derniers
    // coefficients appliqués : évite de recalculer les IIR à chaque bloc.
    float smoothedBass { 0.5f }, smoothedMid { 0.5f }, smoothedTreble { 0.5f };
    float lastAppliedBass { -1.0f }, lastAppliedMid { -1.0f }, lastAppliedTreble { -1.0f };
    // Fondu des switches (0..1) et cache associé, comme les knobs de tone.
    // Presence/Bright existent en double (SVT gate par le modele, Bassman
    // libre) car les deux stacks sont desormais toujours calcules et
    // fondus (item 28, anti-clic au changement d'ampli).
    float smoothedUltraLo { 0.0f }, smoothedUltraHi { 0.0f }, smoothedPresence { 0.0f };
    float smoothedBright { 0.0f }; // bright cap vu par la chaine SVT (gate modele)
    float smoothedPresenceBassman { 0.0f }, smoothedBrightBassman { 0.0f };
    float lastAppliedUltraLo { -1.0f }, lastAppliedUltraHi { -1.0f };
    float lastAppliedPresence { -1.0f }, lastAppliedBright { -1.0f };
    float lastAppliedPresenceBassman { -1.0f }, lastAppliedBrightBassman { -1.0f };
    float smoothedMidFreqHz { 800.0f }, lastAppliedMidFreqHz { -1.0f }; // selecteur mediums SVT lisse en frequence
    double lastToneStackSampleRate { 0.0 };
    bool toneStackIsInitialised { false };
    double smoothedGain { -1.0 };
    double smoothedGainPrevBlock { -1.0 }; // valeur du bloc precedent (rampe intra-bloc, item 29)
    double smoothedIrGain { -1.0 }; // linéaire, inclut la compensation IR calibrée
    double smoothedIrGainPrevBlock { -1.0 };
    double smoothedPresetTrim { -1.0 }; // linéaire, trim interne du preset
    double prevFinalGain { -1.0 }; // VOLUME x trim du bloc precedent (rampe intra-bloc)

    // Tier 2 : préampli multi-étages (HP de couplage 1 pôle entre étages)
    // et sag d'alimentation (enveloppe des graves -> gain post-drive).
    // Les deux modeles d'ampli sont toujours calcules et fondus
    // (item 28) : etats HP separes par modele [modele][canal][etage].
    float hpXPrev[2][2][3] {};
    float hpYPrev[2][2][3] {};
    double smoothedDriveMix { -1.0 }, driveMixPrevBlock { 0.0 }; // fondu Clean<->Drive
    double smoothedAmpMix { -1.0 }, ampMixPrevBlock { 0.0 };     // fondu SVT(0)<->Bassman(1)
    juce::AudioBuffer<float> bassmanTempBuffer; // copie pour le fondu des stacks
    float sagLp[2] {};
    float sagGainSmooth { 1.0f }, sagGainPrev { 1.0f };

    struct Preset
    {
        const char* name;
        float gain, bass, mid, treble; // pas de volume/IR_GAIN/PAD : réglages utilisateur, jamais imposés (12/12)
        bool drive;
        bool ampBassman;   // false = SVT, true = Bassman
        int midFreq;       // index du sélecteur SVT (0..4)
        bool ultraLo, ultraHi, presenceOn, brightOn;
        float trimDb;      // compensation de niveau propre au preset (interne, pas un knob) :
                           // RMS aligné sur Clean DI, mesuré au harnais (13/12, item 20)
    };
    static const Preset presets[];
    int currentPresetIndex { -1 }; // -1 = réglages libres ("Custom" ou preset utilisateur)
    juce::String currentUserPresetName; // nom du dernier preset utilisateur chargé/sauvé
    int skinIndex { 0 }; // index de peau editeur (voir numSkins)

    // Limiteur de sécurité post-IR/post-Volume : ligne à retard = lookahead.
    juce::AudioBuffer<float> limiterDelayBuffer;
    long long limiterWritePosition { 0 };
    int limiterLookaheadSamples { 0 };
    float limiterGain { 1.0f };
    void processLimiter (juce::AudioBuffer<float>& buffer, bool enabled);

    void updateToneStack (int dtSamples); // dtSamples = pas du lissage (sous-blocs de 32 ech., item 29)
    void updateBassmanStack(); // reconstruit la matrice MNA si les pots ont bougé
    void processBassmanStack (juce::AudioBuffer<float>& buffer, int startSample, int numSamplesToProcess);

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (BassmaniacsAudioProcessor)
};