// cymbalis_bundlecheck: a built plugin bundle carries its packed presets, and plays from them
// (docs/BUILDS.md, "Packed presets in the bundle"). For each bundle given (a .vst3, or on macOS a .component):
//   - its Contents/Resources/presets holds exactly the build's packs (--packs DIR), byte for byte;
//   - hosted with JUCE's plugin hosting at 48 kHz / 512, it plays: its first preset struck on every note from 24
//     to 96 sounds (a plugin that cannot find its packs is silent).
// Exit status 1 on a failure. CI runs it on both formats of every build, after signing.
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_events/juce_events.h>

#include "SlotTable.h"

#include <cmath>
#include <cstdio>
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
void checkPlays (juce::AudioPluginInstance& plugin)
{
    constexpr double sr = 48000.0;
    constexpr int block = 512;
    plugin.setPlayConfigDetails (0, 2, sr, block);
    plugin.prepareToPlay (sr, block);
    juce::AudioBuffer<float> buffer (2, block);
    juce::MidiBuffer midi;
    float peak = 0.0f;
    // The first preset is built on the plugin's loader thread: silence until it is, then the strike.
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
    check (peak >= 1.0e-5f, "its first preset (" + juce::String (cymbalis::kPresets[0].name) + ") plays from the bundle's packs: peak "
                                + juce::String (peak, 4));
    plugin.releaseResources();
}
} // namespace

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI juce;
    juce::File packs;
    juce::StringArray bundles;
    for (int i = 1; i < argc; ++i)
    {
        const juce::String a (argv[i]);
        if (a == "--packs" && i + 1 < argc)
            packs = juce::File (juce::File::getCurrentWorkingDirectory().getChildFile (argv[++i]));
        else
            bundles.add (juce::File::getCurrentWorkingDirectory().getChildFile (a).getFullPathName());
    }
    if (bundles.isEmpty() || ! packs.isDirectory())
    {
        std::printf ("usage: cymbalis_bundlecheck --packs BUILD/presets BUNDLE...\n");
        return 2;
    }
    juce::AudioPluginFormatManager formats;
    formats.addDefaultFormats();
    for (const auto& path : bundles)
    {
        std::printf ("%s\n", path.toRawUTF8());
        checkPacks (juce::File (path), packs);
        juce::OwnedArray<juce::PluginDescription> found;
        for (auto* f : formats.getFormats())
            if (f->fileMightContainThisPluginType (path))
                f->findAllTypesForFile (found, path);
        if (found.isEmpty())
        {
            check (false, "no plugin found in " + path);
            continue;
        }
        juce::String error;
        auto plugin = formats.createPluginInstance (*found[0], 48000.0, 512, error);
        check (plugin != nullptr, "loads (" + found[0]->pluginFormatName + ")" + (plugin == nullptr ? ": " + error : juce::String()));
        if (plugin != nullptr)
            checkPlays (*plugin);
    }
    std::printf (failures == 0 ? "bundle check: every check passed\n" : "bundle check: %d FAILED\n", failures);
    return failures == 0 ? 0 : 1;
}
