// bassmaniacs-render — moteur de rendu hors-ligne pour la page demo (item 31)
// Usage :
//   bassmaniacs-render --list-presets
//   bassmaniacs-render --input in.wav --output out.wav [--preset N]
//       [--gain v] [--bass v] [--mid v] [--treble v] [--volume v] [--irgain v]
//       [--drive 0|1] [--amp-lowman 0|1] [--pad 0|1] [--limiter 0|1]
//       [--ultra-lo 0|1] [--ultra-hi 0|1] [--presence 0|1] [--bright 0|1]
//       [--mid-freq index] [--ir ir.wav]
// Les valeurs sont les unites brutes de l'APVTS (gain 0..10, tons 0..1,
// volume 0..1, irgain en dB). Defauts : preset -1 (aucun), volume 1.0,
// irgain 0, limiteur active. Sortie toujours en stereo, meme SR que l'entree.
#include <JuceHeader.h>
#include "PluginProcessor.h"
#include <cstdio>
#include <cmath>
#include <map>
#include <string>

static void setParam (BassmaniacsAudioProcessor& p, const char* id, float v)
{
    if (auto* param = p.apvts.getParameter (id))
        param->setValueNotifyingHost (param->convertTo0to1 (v));
}

static float rawParam (BassmaniacsAudioProcessor& p, const char* id)
{
    return p.apvts.getRawParameterValue (id)->load();
}

static juce::String jsonEscape (const juce::String& s)
{
    return s.replace ("\\", "\\\\").replace ("\"", "\\\"");
}

static int listPresets()
{
    auto proc = std::make_unique<BassmaniacsAudioProcessor>();
    proc->setPlayConfigDetails (2, 2, 48000.0, 512);
    proc->prepareToPlay (48000.0, 512);
    juce::String out = "[";
    for (int i = 0; i < proc->getNumPresets(); ++i)
    {
        proc->applyPreset (i);
        if (i > 0) out += ",";
        out += juce::String::formatted ("{\"index\":%d,\"name\":\"%s\",\"gain\":%.4f,\"bass\":%.4f,"
                                        "\"mid\":%.4f,\"treble\":%.4f,\"drive\":%d,\"ampLowman\":%d,"
                                        "\"midFreq\":%d,\"ultraLo\":%d,\"ultraHi\":%d,\"presence\":%d,\"bright\":%d}",
                                        i, jsonEscape (proc->getPresetName (i)).toRawUTF8(),
                                        rawParam (*proc, "GAIN"), rawParam (*proc, "BASS"),
                                        rawParam (*proc, "MID"), rawParam (*proc, "TREBLE"),
                                        rawParam (*proc, "DRIVE_ON") > 0.5f ? 1 : 0,
                                        rawParam (*proc, "AMP_LOWMAN") > 0.5f ? 1 : 0,
                                        (int) std::lround (rawParam (*proc, "MID_FREQ")),
                                        rawParam (*proc, "ULTRA_LO") > 0.5f ? 1 : 0,
                                        rawParam (*proc, "ULTRA_HI") > 0.5f ? 1 : 0,
                                        rawParam (*proc, "PRESENCE_ON") > 0.5f ? 1 : 0,
                                        rawParam (*proc, "BRIGHT_ON") > 0.5f ? 1 : 0);
    }
    out += "]";
    std::printf ("%s\n", out.toRawUTF8());
    return 0;
}

int main (int argc, char* argv[])
{
    juce::ScopedJuceInitialiser_GUI juceInit;

    std::map<std::string, std::string> args;
    for (int i = 1; i + 1 < argc; i += 2)
        args[argv[i]] = argv[i + 1];
    // (les flags sans valeur comme --list-presets sont detectes a part)
    for (int i = 1; i < argc; ++i)
        if (std::string (argv[i]) == "--list-presets")
            return listPresets();

    auto getStr = [&] (const char* k, const char* def) -> std::string
    {
        auto it = args.find (k);
        return it == args.end() ? def : it->second;
    };
    auto getFloat = [&] (const char* k, float def) -> float
    {
        auto it = args.find (k);
        return it == args.end() ? def : (float) std::atof (it->second.c_str());
    };
    auto has = [&] (const char* k) { return args.find (k) != args.end(); };

    const juce::File inFile (getStr ("--input", ""));
    const juce::File outFile (getStr ("--output", ""));
    if (! inFile.existsAsFile() || outFile.getFullPathName().isEmpty())
    {
        std::fprintf (stderr, "usage: bassmaniacs-render --input in.wav --output out.wav [options]\n");
        return 2;
    }

    juce::AudioFormatManager fm;
    fm.registerBasicFormats();
    std::unique_ptr<juce::AudioFormatReader> reader (fm.createReaderFor (inFile));
    if (reader == nullptr)
    {
        std::fprintf (stderr, "format d'entree non lu: %s\n", inFile.getFullPathName().toRawUTF8());
        return 3;
    }

    const double sr = reader->sampleRate;
    const int blockSize = 512;

    auto proc = std::make_unique<BassmaniacsAudioProcessor>();
    proc->setPlayConfigDetails (2, 2, sr, blockSize);
    const int preset = (int) getFloat ("--preset", -1.0f);
    if (preset >= 0)
        proc->applyPreset (preset);
    setParam (*proc, "VOLUME", getFloat ("--volume", 1.0f));
    setParam (*proc, "IR_GAIN", getFloat ("--irgain", 0.0f));
    setParam (*proc, "LIMITER_ON", getFloat ("--limiter", 1.0f));
    if (has ("--gain"))        setParam (*proc, "GAIN", getFloat ("--gain", 0));
    if (has ("--bass"))        setParam (*proc, "BASS", getFloat ("--bass", 0));
    if (has ("--mid"))         setParam (*proc, "MID", getFloat ("--mid", 0));
    if (has ("--treble"))      setParam (*proc, "TREBLE", getFloat ("--treble", 0));
    if (has ("--drive"))       setParam (*proc, "DRIVE_ON", getFloat ("--drive", 0));
    if (has ("--amp-lowman")) setParam (*proc, "AMP_LOWMAN", getFloat ("--amp-lowman", 0));
    if (has ("--pad"))         setParam (*proc, "INPUT_PAD", getFloat ("--pad", 0));
    if (has ("--ultra-lo"))    setParam (*proc, "ULTRA_LO", getFloat ("--ultra-lo", 0));
    if (has ("--ultra-hi"))    setParam (*proc, "ULTRA_HI", getFloat ("--ultra-hi", 0));
    if (has ("--presence"))    setParam (*proc, "PRESENCE_ON", getFloat ("--presence", 0));
    if (has ("--bright"))      setParam (*proc, "BRIGHT_ON", getFloat ("--bright", 0));
    if (has ("--mid-freq"))    setParam (*proc, "MID_FREQ", getFloat ("--mid-freq", 0));

    const juce::File irFile (getStr ("--ir", ""));
    if (irFile.existsAsFile())
        proc->loadImpulseResponse (irFile);
    proc->prepareToPlay (sr, blockSize);

    juce::WavAudioFormat wavFormat;
    std::unique_ptr<juce::FileOutputStream> outStream (outFile.createOutputStream());
    if (outStream == nullptr)
    {
        std::fprintf (stderr, "impossible de creer: %s\n", outFile.getFullPathName().toRawUTF8());
        return 4;
    }
    std::unique_ptr<juce::AudioFormatWriter> writer (wavFormat.createWriterFor (
        outStream.release(), sr, 2, 16, {}, 0));

    juce::AudioBuffer<float> buf (2, blockSize);
    juce::MidiBuffer midi;
    int64_t pos = 0;
    while (pos < reader->lengthInSamples)
    {
        const int n = (int) std::min<int64_t> ((int64_t) blockSize, reader->lengthInSamples - pos);
        buf.setSize (2, n, false, false, true);
        buf.clear();
        reader->read (&buf, 0, n, pos, reader->numChannels > 1, reader->numChannels > 1);
        if (reader->numChannels == 1)
            buf.copyFrom (1, 0, buf, 0, 0, n); // mono -> duplicata (le plugin ferait pareil)
        proc->processBlock (buf, midi);
        writer->writeFromAudioSampleBuffer (buf, 0, n);
        pos += n;
    }
    writer.reset();

    // Metadonnees (stdout) pour le serveur/tests
    std::printf ("{\"samples\":%lld,\"sampleRate\":%.0f,\"preset\":%d}\n",
                 (long long) reader->lengthInSamples, sr, preset);
    return 0;
}
