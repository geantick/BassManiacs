// bassmaniacs-render — moteur de rendu pour la page demo (items 31/32)
// Modes :
//   bassmaniacs-render --list-presets
//   bassmaniacs-render --input in.wav --output out.wav [options]        (rendu fichier)
//   bassmaniacs-render --stream --input in.wav [--start-sec s] [options]
//       Lit le fichier en continu, ecrit le PCM flottant stereo (interleave,
//       little-endian) sur stdout au fil du traitement. Les reglages peuvent
//       etre changes en direct via stdin : trames 'P' + uint32 LE + JSON
//       {"gain":2.0,"drive":1,...} (cles JSON), 'Q' pour quitter. Au demarrage,
//       une ligne JSON {"sr":..., "samples":...} est ecrite sur stderr.
//       --start-sec saute a la position demandee apres un pre-roll interne
//       de 0,25 s (processe mais non emis) pour chauffer les etats.
// Options communes (unites brutes APVTS : gain 0..10, tons 0..1, volume 0..1,
// irgain en dB) : --preset N --gain --bass --mid --treble --volume --irgain
// --drive --amp-lowman --pad --limiter --ultra-lo --ultra-hi --presence
// --bright --mid-freq --ir fichier.wav. Defauts : volume 1.0, irgain 0, limiteur 1.
#include <JuceHeader.h>
#include "PluginProcessor.h"
#include <poll.h>
#include <cstdio>
#include <cmath>
#include <cstring>
#include <map>
#include <string>
#include <vector>

static void setParam (BassmaniacsAudioProcessor& p, const char* id, float v)
{
    if (auto* param = p.apvts.getParameter (id))
        param->setValueNotifyingHost (param->convertTo0to1 (v));
}

static float rawParam (BassmaniacsAudioProcessor& p, const char* id)
{
    return p.apvts.getRawParameterValue (id)->load();
}

// Cle logique -> identifiant APVTS (cles cliniques "--x" et cles JSON "x")
static const char* paramIdForKey (const std::string& key)
{
    static const std::map<std::string, const char*> table = {
        { "gain", "GAIN" }, { "bass", "BASS" }, { "mid", "MID" }, { "treble", "TREBLE" },
        { "volume", "VOLUME" }, { "irgain", "IR_GAIN" }, { "drive", "DRIVE_ON" },
        { "ampLowman", "AMP_LOWMAN" }, { "amp-lowman", "AMP_LOWMAN" },
        { "pad", "INPUT_PAD" }, { "limiter", "LIMITER_ON" },
        { "ultraLo", "ULTRA_LO" }, { "ultra-lo", "ULTRA_LO" },
        { "ultraHi", "ULTRA_HI" }, { "ultra-hi", "ULTRA_HI" },
        { "presence", "PRESENCE_ON" }, { "bright", "BRIGHT_ON" },
        { "midFreq", "MID_FREQ" }, { "mid-freq", "MID_FREQ" },
    };
    auto it = table.find (key);
    return it == table.end() ? nullptr : it->second;
}

static void applyParamMap (BassmaniacsAudioProcessor& p,
                           const std::map<std::string, double>& params)
{
    for (const auto& [key, value] : params)
        if (const char* id = paramIdForKey (key))
            setParam (p, id, (float) value);
}

// Parseur JSON minimal pour les trames de controle : {"cle": nombre, ...}
static std::map<std::string, double> parseParamsJson (const std::string& text)
{
    std::map<std::string, double> out;
    static const char* keys[] = { "gain", "bass", "mid", "treble", "volume", "irgain",
                                  "drive", "ampLowman", "pad", "limiter", "ultraLo",
                                  "ultraHi", "presence", "bright", "midFreq", "preset" };
    for (const char* key : keys)
    {
        const std::string needle = std::string ("\"") + key + "\"";
        const auto pos = text.find (needle);
        if (pos == std::string::npos) continue;
        const auto colon = text.find (':', pos + needle.size());
        if (colon == std::string::npos) continue;
        const double v = std::strtod (text.c_str() + colon + 1, nullptr);
        out[key] = v;
    }
    return out;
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

static std::unique_ptr<BassmaniacsAudioProcessor> makeProcessor (double sr,
                                                                 const std::map<std::string, std::string>& args)
{
    auto getFloat = [&] (const char* k, float def)
    {
        auto it = args.find (k);
        return it == args.end() ? def : (float) std::atof (it->second.c_str());
    };
    auto proc = std::make_unique<BassmaniacsAudioProcessor>();
    proc->setPlayConfigDetails (2, 2, sr, 512);
    const int preset = (int) getFloat ("--preset", -1.0f);
    if (preset >= 0)
        proc->applyPreset (preset);

    std::map<std::string, double> params;
    params["volume"] = getFloat ("--volume", 1.0f);
    params["irgain"] = getFloat ("--irgain", 0.0f);
    params["limiter"] = getFloat ("--limiter", 1.0f);
    for (const char* key : { "--gain", "--bass", "--mid", "--treble", "--drive", "--amp-lowman",
                             "--pad", "--ultra-lo", "--ultra-hi", "--presence", "--bright", "--mid-freq" })
        if (args.find (key) != args.end())
            params[std::string (key + 2)] = getFloat (key, 0.0f);
    applyParamMap (*proc, params);

    auto irIt = args.find ("--ir");
    if (irIt != args.end())
    {
        const juce::File irFile (irIt->second);
        if (irFile.existsAsFile())
            proc->loadImpulseResponse (irFile);
    }
    proc->prepareToPlay (sr, 512);
    return proc;
}

static int runFileMode (const std::map<std::string, std::string>& args)
{
    const juce::File inFile (args.at ("--input"));
    const juce::File outFile (args.at ("--output"));
    juce::AudioFormatManager fm;
    fm.registerBasicFormats();
    std::unique_ptr<juce::AudioFormatReader> reader (fm.createReaderFor (inFile));
    if (reader == nullptr)
    {
        std::fprintf (stderr, "format d'entree non lu: %s\n", inFile.getFullPathName().toRawUTF8());
        return 3;
    }

    auto proc = makeProcessor (reader->sampleRate, args);

    juce::WavAudioFormat wavFormat;
    std::unique_ptr<juce::FileOutputStream> outStream (outFile.createOutputStream());
    if (outStream == nullptr)
    {
        std::fprintf (stderr, "impossible de creer: %s\n", outFile.getFullPathName().toRawUTF8());
        return 4;
    }
    std::unique_ptr<juce::AudioFormatWriter> writer (wavFormat.createWriterFor (
        outStream.release(), reader->sampleRate, 2, 16, {}, 0));

    juce::AudioBuffer<float> buf (2, 512);
    juce::MidiBuffer midi;
    int64_t pos = 0;
    while (pos < reader->lengthInSamples)
    {
        const int n = (int) std::min<int64_t> (512, reader->lengthInSamples - pos);
        buf.setSize (2, n, false, false, true);
        buf.clear();
        reader->read (&buf, 0, n, pos, reader->numChannels > 1, reader->numChannels > 1);
        if (reader->numChannels == 1)
            buf.copyFrom (1, 0, buf, 0, 0, n);
        proc->processBlock (buf, midi);
        writer->writeFromAudioSampleBuffer (buf, 0, n);
        pos += n;
    }
    writer.reset();

    const int preset = args.find ("--preset") != args.end() ? std::atoi (args.at ("--preset").c_str()) : -1;
    std::printf ("{\"samples\":%lld,\"sampleRate\":%.0f,\"preset\":%d}\n",
                 (long long) reader->lengthInSamples, reader->sampleRate, preset);
    return 0;
}

static bool readExact (void* dst, size_t bytes)
{
    return std::fread (dst, 1, bytes, stdin) == bytes;
}

static int runStreamMode (const std::map<std::string, std::string>& args)
{
    const juce::File inFile (args.at ("--input"));
    juce::AudioFormatManager fm;
    fm.registerBasicFormats();
    std::unique_ptr<juce::AudioFormatReader> reader (fm.createReaderFor (inFile));
    if (reader == nullptr)
    {
        std::fprintf (stderr, "format d'entree non lu: %s\n", inFile.getFullPathName().toRawUTF8());
        return 3;
    }

    const double sr = reader->sampleRate;
    auto proc = makeProcessor (sr, args);

    const double startSec = args.find ("--start-sec") != args.end()
                                ? std::atof (args.at ("--start-sec").c_str()) : 0.0;
    const int64_t startSample = juce::jlimit<int64_t> (0, reader->lengthInSamples,
                                                       (int64_t) std::llround (startSec * sr));
    const int64_t primeSamples = (int64_t) std::llround (0.25 * sr);
    int64_t pos = juce::jmax<int64_t> (0, startSample - primeSamples);

    std::fprintf (stderr, "{\"sr\":%.0f,\"samples\":%lld,\"start\":%lld}\n",
                  sr, (long long) reader->lengthInSamples, (long long) startSample);
    std::fflush (stderr);
    std::setvbuf (stdin, nullptr, _IONBF, 0);
    std::setvbuf (stdout, nullptr, _IONBF, 0);

    juce::AudioBuffer<float> buf (2, 512);
    juce::MidiBuffer midi;
    std::vector<float> interleave;
    interleave.resize (512 * 2);

    while (pos < reader->lengthInSamples)
    {
        // Trames de controle disponibles ? (sonde sans blocage entre blocs)
        struct pollfd pfdInfo { 0, POLLIN, 0 };
        if (::poll (&pfdInfo, 1, 0) > 0 && (pfdInfo.revents & POLLIN))
        {
            char type = 0;
            if (! readExact (&type, 1)) break;
            if (type == 'Q') break;
            if (type == 'P')
            {
                uint32_t len = 0;
                if (! readExact (&len, sizeof (len))) break;
                std::string json (len, '\0');
                if (len > 0 && ! readExact (json.data(), len)) break;
                auto params = parseParamsJson (json);
                if (params.find ("preset") != params.end())
                    proc->applyPreset ((int) params["preset"]);
                params.erase ("preset");
                applyParamMap (*proc, params);
            }
        }

        const int n = (int) std::min<int64_t> (512, reader->lengthInSamples - pos);
        buf.setSize (2, n, false, false, true);
        buf.clear();
        reader->read (&buf, 0, n, pos, reader->numChannels > 1, reader->numChannels > 1);
        if (reader->numChannels == 1)
            buf.copyFrom (1, 0, buf, 0, 0, n);
        proc->processBlock (buf, midi);

        const int64_t emitFrom = juce::jmax<int64_t> (pos, startSample);
        if (pos + n > emitFrom)
        {
            const auto* left = buf.getReadPointer (0);
            const auto* right = buf.getReadPointer (1);
            const int offset = (int) (emitFrom - pos);
            const int count = n - offset;
            for (int i = 0; i < count; ++i)
            {
                interleave[(size_t) i * 2] = left[offset + i];
                interleave[(size_t) i * 2 + 1] = right[offset + i];
            }
            std::fwrite (interleave.data(), sizeof (float), (size_t) count * 2, stdout);
            std::fflush (stdout);
        }
        pos += n;
    }
    return 0;
}

int main (int argc, char* argv[])
{
    juce::ScopedJuceInitialiser_GUI juceInit;

    for (int i = 1; i < argc; ++i)
        if (std::string (argv[i]) == "--list-presets")
            return listPresets();

    std::map<std::string, std::string> args;
    for (int i = 1; i < argc; ++i)
    {
        const std::string key = argv[i];
        if (key == "--stream") // flag sans valeur
        {
            args[key] = "1";
            continue;
        }
        if (i + 1 >= argc)
        {
            std::fprintf (stderr, "usage: bassmaniacs-render --input in.wav --output out.wav [options]\n");
            return 2;
        }
        args[key] = argv[++i];
    }

    if (args.find ("--input") == args.end())
    {
        std::fprintf (stderr, "usage: bassmaniacs-render --input in.wav --output out.wav [options]\n"
                              "       bassmaniacs-render --stream --input in.wav [options]\n");
        return 2;
    }
    if (args.find ("--stream") != args.end())
        return runStreamMode (args);
    if (args.find ("--output") == args.end())
    {
        std::fprintf (stderr, "usage: bassmaniacs-render --input in.wav --output out.wav [options]\n");
        return 2;
    }
    return runFileMode (args);
}
