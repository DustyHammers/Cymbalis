// cymbalis_bundlecheck: a built plugin bundle carries its packed presets, and plays from them
// (docs/BUILDS.md, "Packed presets in the bundle"). For each bundle given (a .vst3, or on macOS a .component):
//   - its Contents/Resources/presets holds exactly the build's packs (--packs DIR), byte for byte;
//   - hosted with JUCE's plugin hosting at 48 kHz / 512, it plays: its first preset struck on every note from 24
//     to 96 sounds (a plugin that cannot find its packs is silent);
//   - it has its empty tuning folder, Contents/Resources/tuning (docs/TUNING.md, "Tuning files in the bundle").
// With --tuning-test, for each bundle also: a copy of it with a tuning file for its first preset in that folder
// (OUTPUT GAIN -40 dB) plays that preset at least 20 dB quieter, hosted in a process of its own (two bundles of one
// plugin in one process could share one loaded binary). On macOS a copy that won't load as it is is re-signed
// (ad-hoc), and the check says which it needed: the owner's case of a file dropped into an installed bundle.
// Exit status 1 on a failure. CI runs it on both formats of every build, after signing.
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_events/juce_events.h>

#include "SlotTable.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <string>

namespace
{
int failures = 0;

void check (bool ok, const juce::String& what)
{
    std::printf ("  %s %s\n", ok ? "ok  " : "FAIL", what.toRawUTF8());
    if (! ok)
        ++failures;
}

juce::File bundleBinaryFolder (const juce::File& bundle)
{
    for (const auto& name : { "MacOS", "x86_64-linux", "aarch64-linux" })
        if (bundle.getChildFile ("Contents").getChildFile (name).isDirectory())
            return bundle.getChildFile ("Contents").getChildFile (name);
    return {};
}

// The bundle's packs against the build's: the same names, the same bytes.
void checkPacks (const juce::File& bundle, const juce::File& packs)
{
    const auto inBundle = bundle.getChildFile ("Contents/Resources/presets");
    auto want = packs.findChildFiles (juce::File::findFiles, false, "*.bake.pack");
    auto got = inBundle.findChildFiles (juce::File::findFiles, false, "*");
    want.sort();
    got.sort();
    bool same = want.size() == got.size() && ! want.isEmpty();
    juce::int64 bytes = 0;
    for (int i = 0; same && i < want.size(); ++i)
    {
        same = want[i].getFileName() == got[i].getFileName() && want[i].hasIdenticalContentTo (got[i]);
        bytes += got[i].getSize();
    }
    check (same, juce::String (got.size()) + " packs in " + inBundle.getFullPathName() + " (" + juce::String (bytes)
                     + " bytes), the build's " + juce::String (want.size()) + " byte for byte");
    // The code beside them: one binary, of every architecture.
    const auto code = bundleBinaryFolder (bundle);
    juce::int64 codeBytes = 0;
    for (const auto& f : code.findChildFiles (juce::File::findFiles, false, "*"))
        codeBytes += f.getSize();
    std::printf ("  the bundle's code: %lld bytes in %s\n", (long long) codeBytes, code.getFullPathName().toRawUTF8());
}

// The plugin plays from its bundle's packs: hosted as a DAW hosts it, its first preset (the one a new instance
// opens on) struck on every note from 24 to 96, on every channel. The packs are read when the plugin is made,
// from one folder, so a silent strike means the plugin found no packs; the check above shows every pack is
// there, and the instrument test and the unpack check that every one loads.
float firstPresetPeak (juce::AudioPluginInstance& plugin)
{
    constexpr double sr = 48000.0;
    constexpr int block = 512;
    plugin.setPlayConfigDetails (0, 2, sr, block);
    plugin.prepareToPlay (sr, block);
    juce::AudioBuffer<float> buffer (2, block);
    juce::MidiBuffer midi;
    float peak = 0.0f;
    // The first preset is built on the plugin's loader thread: silence until it is, then the strike. Half a
    // second of silence played first, so that the cymbal has taken its tuning (a tuned output gain is smoothed
    // from the bake's over its first 20 ms).
    for (int b = 0; b < 47; ++b)
    {
        buffer.clear();
        midi.clear();
        plugin.processBlock (buffer, midi);
    }
    for (int attempt = 0; attempt < 12 && peak < 1.0e-5f; ++attempt)
    {
        juce::Thread::sleep (250);
        for (int b = 0; b < 40; ++b) // about 0.43 s
        {
            buffer.clear();
            midi.clear();
            if (b == 0)
                for (int ch = 1; ch <= 16; ++ch)
                    for (int note = 24; note <= 96; ++note)
                        midi.addEvent (juce::MidiMessage::noteOn (ch, note, (juce::uint8) 110), 0);
            plugin.processBlock (buffer, midi);
            peak = std::max (peak, buffer.getMagnitude (0, block));
        }
    }
    plugin.releaseResources();
    return peak;
}

void checkPlays (juce::AudioPluginInstance& plugin)
{
    const float peak = firstPresetPeak (plugin);
    check (peak >= 1.0e-5f, "its first preset (" + juce::String (cymbalis::kPresets[0].name) + ") plays from the bundle's packs: peak "
                                + juce::String (peak, 4));
}

std::unique_ptr<juce::AudioPluginInstance> load (juce::AudioPluginFormatManager& formats, const juce::String& path, juce::String& error)
{
    juce::OwnedArray<juce::PluginDescription> found;
    for (auto* f : formats.getFormats())
        if (f->fileMightContainThisPluginType (path))
            f->findAllTypesForFile (found, path);
    if (found.isEmpty())
    {
        error = "no plugin found in " + path;
        return nullptr;
    }
    return formats.createPluginInstance (*found[0], 48000.0, 512, error);
}

// The bundle's tuning folder: there, and what it holds.
void checkTuningFolder (const juce::File& bundle)
{
    const auto folder = bundle.getChildFile ("Contents/Resources/tuning");
    const auto files = folder.findChildFiles (juce::File::findFiles, false, "*");
    check (folder.isDirectory(), "its tuning folder " + folder.getFullPathName() + (folder.isDirectory() ? " (" + juce::String (files.size()) + " files)" : juce::String (" is missing")));
}

// Hosts `path` in a process of its own (this program with --peak) and returns the first preset's peak, or a
// negative value when it would not load.
float peakInOwnProcess (const juce::String& path, juce::String& output)
{
    juce::ChildProcess child;
    const auto self = juce::File::getSpecialLocation (juce::File::currentExecutableFile).getFullPathName();
    if (! child.start (juce::StringArray { self, "--peak", path }))
        return -1.0f;
    output = child.readAllProcessOutput().trim();
    child.waitForProcessToFinish (60000);
    if (child.getExitCode() != 0 || ! output.startsWith ("peak "))
        return -1.0f;
    return output.fromFirstOccurrenceOf ("peak ", false, false).getFloatValue();
}

// A copy of the bundle with a tuning file for the first preset (its OUTPUT GAIN at -40 dB, about 29 dB under its
// bake's) plays it at least 20 dB quieter than the bundle as built.
void checkTuningFile (const juce::File& bundle, float builtPeak)
{
    const auto temp = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("cymbalis_bundlecheck_tuning")
                          .getNonexistentChildFile ("run", "", false);
    const auto copy = temp.getChildFile (bundle.getFileName());
    if (! temp.createDirectory() || ! bundle.copyDirectoryTo (copy))
    {
        check (false, "a copy of the bundle in " + temp.getFullPathName());
        return;
    }
    const auto& first = cymbalis::kPresets[0];
    const auto file = copy.getChildFile ("Contents/Resources/tuning").getChildFile (juce::String (first.id) + ".tuning.json");
    file.getParentDirectory().createDirectory();
    file.replaceWithText (juce::String ("{\"format\": \"cymbalis-tuning\", \"version\": 1, \"preset\": \"") + first.id
                          + "\", \"bake_format_version\": 1, \"producer\": \"cymbalis_bundlecheck\", \"cymbal\": "
                            "{\"output_gain_db\": -40.0, \"fixed_phases\": true, \"spaced_stereo\": true}}\n");
    juce::String output;
    float peak = peakInOwnProcess (copy.getFullPathName(), output);
    juce::String how = "as it is";
#if JUCE_MAC
    if (peak < 0.0f)
    {
        juce::ChildProcess sign;
        if (sign.start (juce::StringArray { "codesign", "--force", "--deep", "-s", "-", copy.getFullPathName() }))
            sign.waitForProcessToFinish (60000);
        peak = peakInOwnProcess (copy.getFullPathName(), output);
        how = "after re-signing";
    }
#endif
    const bool quieter = peak >= 0.0f && builtPeak > 0.0f && peak <= builtPeak * std::pow (10.0f, -20.0f / 20.0f);
    check (quieter, "with " + file.getFileName() + " in its tuning folder (OUTPUT GAIN -40 dB), loaded " + how + ", its first preset plays "
                        + (peak >= 0.0f ? juce::String (20.0f * std::log10 (std::max (peak, 1.0e-9f) / builtPeak), 1) + " dB against the bundle as built"
                                        : juce::String ("nothing (it would not load: ") + output + ")"));
    // A file the plugin refuses (here one naming another preset, under this preset's name) leaves the preset on its
    // bake: it plays as built, within 1 dB.
    if (quieter)
    {
        file.replaceWithText (juce::String ("{\"format\": \"cymbalis-tuning\", \"version\": 1, \"preset\": \"") + cymbalis::kPresets[1].id
                              + "\", \"bake_format_version\": 1, \"producer\": \"cymbalis_bundlecheck\", \"cymbal\": "
                                "{\"output_gain_db\": -40.0, \"fixed_phases\": true, \"spaced_stereo\": true}}\n");
#if JUCE_MAC
        juce::ChildProcess sign;
        if (how != "as it is" && sign.start (juce::StringArray { "codesign", "--force", "--deep", "-s", "-", copy.getFullPathName() }))
            sign.waitForProcessToFinish (60000);
#endif
        const float refused = peakInOwnProcess (copy.getFullPathName(), output);
        const float db = refused > 0.0f ? 20.0f * std::log10 (refused / builtPeak) : -999.0f;
        check (refused > 0.0f && std::abs (db) <= 1.0f, "with a refused file there (another preset's), it plays as built: "
                                                            + juce::String (db, 1) + " dB");
    }
    temp.deleteRecursively();
}
} // namespace

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI juce;
    juce::File packs;
    juce::StringArray bundles;
    bool tuningTest = false;
    juce::AudioPluginFormatManager formats;
    formats.addDefaultFormats();
    if (argc == 3 && juce::String (argv[1]) == "--peak") // the child of --tuning-test: one bundle's first preset
    {
        juce::String error;
        auto plugin = load (formats, juce::File::getCurrentWorkingDirectory().getChildFile (argv[2]).getFullPathName(), error);
        if (plugin == nullptr)
        {
            std::printf ("%s\n", error.toRawUTF8());
            return 1;
        }
        std::printf ("peak %.9g\n", (double) firstPresetPeak (*plugin));
        return 0;
    }
    for (int i = 1; i < argc; ++i)
    {
        const juce::String a (argv[i]);
        if (a == "--packs" && i + 1 < argc)
            packs = juce::File (juce::File::getCurrentWorkingDirectory().getChildFile (argv[++i]));
        else if (a == "--tuning-test")
            tuningTest = true;
        else
            bundles.add (juce::File::getCurrentWorkingDirectory().getChildFile (a).getFullPathName());
    }
    if (bundles.isEmpty() || ! packs.isDirectory())
    {
        std::printf ("usage: cymbalis_bundlecheck --packs BUILD/presets [--tuning-test] BUNDLE...\n");
        return 2;
    }
    for (const auto& path : bundles)
    {
        std::printf ("%s\n", path.toRawUTF8());
        checkPacks (juce::File (path), packs);
        checkTuningFolder (juce::File (path));
        juce::String error;
        auto plugin = load (formats, path, error);
        check (plugin != nullptr, "loads" + (plugin == nullptr ? ": " + error : " (" + plugin->getPluginDescription().pluginFormatName + ")"));
        if (plugin == nullptr)
            continue;
        if (! tuningTest)
        {
            checkPlays (*plugin);
            continue;
        }
        const float peak = firstPresetPeak (*plugin);
        check (peak >= 1.0e-5f, "its first preset (" + juce::String (cymbalis::kPresets[0].name) + ") plays from the bundle's packs: peak "
                                    + juce::String (peak, 4));
        plugin.reset();
        checkTuningFile (juce::File (path), peak);
    }
    std::printf (failures == 0 ? "bundle check: every check passed\n" : "bundle check: %d FAILED\n", failures);
    return failures == 0 ? 0 : 1;
}
