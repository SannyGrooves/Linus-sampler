// linus-render: offline renderer for Linus Sampler.
//
//   linus-render <instrument.sfz|.sf2> <song.mid> <out.wav> [--index N] [--rate 48000] [--block 128]
//                [--voices 128] [--tail 2] [--linear]
//   linus-render --demo <folder>      writes the generated demo instruments to <folder>
//
// Prints render speed (x real time), peak voices and underruns.

#include "content/DemoContent.h"
#include "control/OfflineRender.h"

#include <iostream>

using namespace linus;

static juce::String option (const juce::StringArray& args, const juce::String& name, const juce::String& def)
{
    const int i = args.indexOf (name);
    return (i >= 0 && i + 1 < args.size()) ? args[i + 1] : def;
}

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI init;
    juce::StringArray args;
    for (int i = 1; i < argc; ++i) args.add (juce::String::fromUTF8 (argv[i]));

    if (args.size() >= 2 && args[0] == "--demo")
    {
        auto dir = demo::install (juce::File::getCurrentWorkingDirectory().getChildFile (args[1]), true);
        std::cout << "Demo instruments written to " << dir.getFullPathName() << std::endl;
        return 0;
    }

    if (args.size() < 3)
    {
        std::cerr << "usage: linus-render <instrument> <song.mid> <out.wav> [--index N] [--rate SR] [--block N] [--voices N] [--tail S] [--linear]\n"
                     "       linus-render --demo <folder>\n";
        return 2;
    }

    const auto cwd = juce::File::getCurrentWorkingDirectory();
    const auto instrument = cwd.getChildFile (args[0]);
    const auto midiFile = cwd.getChildFile (args[1]);
    const auto outFile = cwd.getChildFile (args[2]);
    const double rate = option (args, "--rate", "48000").getDoubleValue();
    const int block = option (args, "--block", "128").getIntValue();

    Sampler sampler;
    sampler.setVoiceLimit (option (args, "--voices", "128").getIntValue());
    sampler.getEngine().cubicInterpolation.store (! args.contains ("--linear"));
    sampler.prepare (rate, block);
    const int ch = sampler.addChannel().value;
    auto r = sampler.loadInstrument (ch, instrument, option (args, "--index", "0").getIntValue(), true);
    if (r.failed()) { std::cerr << "Load failed: " << r.message() << std::endl; return 1; }

    juce::FileInputStream in (midiFile);
    juce::MidiFile mf;
    if (! in.openedOk() || ! mf.readFrom (in)) { std::cerr << "Can't read MIDI file" << std::endl; return 1; }
    mf.convertTimestampTicksToSeconds();
    juce::MidiMessageSequence seq;
    for (int t = 0; t < mf.getNumTracks(); ++t) seq.addSequence (*mf.getTrack (t), 0.0);
    seq.updateMatchedPairs();

    RenderStats stats;
    auto audio = renderOffline (sampler, seq, rate, block, option (args, "--tail", "2").getDoubleValue(), &stats);

    outFile.deleteFile();
    juce::WavAudioFormat wav;
    std::unique_ptr<juce::OutputStream> os (outFile.createOutputStream());
    std::unique_ptr<juce::AudioFormatWriter> w (os ? wav.createWriterFor (os.get(), rate, 2, 24, {}, 0) : nullptr);
    if (w == nullptr) { std::cerr << "Can't write " << outFile.getFullPathName() << std::endl; return 1; }
    os.release();
    w->writeFromAudioSampleBuffer (audio, 0, audio.getNumSamples());

    std::cout << "Rendered " << juce::String (stats.audioSeconds, 2) << " s in " << juce::String (stats.renderSeconds, 3)
              << " s (" << juce::String (stats.realtimeFactor(), 1) << "x real time), peak voices " << stats.peakVoices
              << ", underruns " << (juce::int64) stats.underruns << std::endl;
    return 0;
}
