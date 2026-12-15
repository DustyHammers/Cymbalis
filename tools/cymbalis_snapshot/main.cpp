// CymbalisSnapshot — renders the plugin editor to PNG files.
//
//   CymbalisSnapshot OUT_DIR [PREFIX]
//
// Writes OUT_DIR/PREFIX-1536x1024.png and OUT_DIR/PREFIX-960x640.png (PREFIX defaults to
// "Cymbalis-editor"), the largest and smallest editor sizes, with every parameter and
// setting at its default, then OUT_DIR/PREFIX-<preset id>.png at the largest size for each
// preset.
//
// JUCE shows its splash logo in the editors a process opens during the two seconds after
// the first one is painted. The first editor here is painted only to start that time and
// let it pass, so the snapshots show the editor itself.
//
// A snapshot cannot capture OpenGL, so the wireframe cymbal is drawn still, with JUCE's
// drawing (docs/UI_SPEC.md section 11).
#include "PluginEditor.h"
#include "PluginProcessor.h"
#include "velmap_mock/VelMapMock.h"
#include <cstdlib>

#include <cstdio>
#include <vector>

int main (int argc, char** argv)
{
    if (argc < 2)
    {
        std::fprintf (stderr, "usage: CymbalisSnapshot OUT_DIR [PREFIX]\n");
        return 2;
    }
    juce::ScopedJuceInitialiser_GUI gui;
    cymbalis::ui::CymbalView::setOpenGLAllowed (false);
    const juce::File dir = juce::File::getCurrentWorkingDirectory().getChildFile (argv[1]);
    const juce::String prefix = argc > 2 ? juce::String (argv[2]) : juce::String ("Cymbalis-editor");
    dir.createDirectory();

    CymbalisProcessor processor;
    if (processor.presetError().isNotEmpty())
        std::fprintf (stderr, "warning: preset failed to load: %s\n", processor.presetError().toRawUTF8());
    {
        // JUCE starts the splash time at its first paint; editors opened 2 s later have none.
        std::unique_ptr<juce::AudioProcessorEditor> first (processor.createEditor());
        first->createComponentSnapshot (first->getLocalBounds(), true, 1.0f);
        juce::Thread::sleep (2500);
    }

    struct Shot { int preset, w, h; juce::String suffix; };
    std::vector<Shot> shots { { 0, 1536, 1024, "1536x1024" }, { 0, 960, 640, "960x640" } };
    for (int k = 0; k < cymbalis::kNumPresets; ++k)
        shots.push_back ({ k, 1536, 1024, cymbalis::kPresets[(size_t) k].id });

    int failures = 0;
    for (const auto& shot : shots)
    {
        processor.setPreset (shot.preset);
        if (processor.presetError().isNotEmpty())
            std::fprintf (stderr, "warning: %s failed to load: %s\n", processor.presetName().toRawUTF8(),
                          processor.presetError().toRawUTF8());
        std::unique_ptr<juce::AudioProcessorEditor> editor (processor.createEditor());
        editor->setSize (shot.w, shot.h);
        std::vector<std::unique_ptr<juce::Component>> mock;
        if (std::getenv ("VELMAP") && shot.w == 1536)
        {
            static cymbalis::ui::Assets fonts;
            using namespace velmock;
            const juce::String id = shot.suffix;
            const bool open = id != "1536x1024";
            if (! (id == "1536x1024" || id == "nova_ride" || id == "hihat" || id == "primal_stack" || id == "splash_8"))
                continue;
            auto btn = std::make_unique<Button> (fonts, open ? "VELOCITY MAP  <" : "VELOCITY MAP  >", open);
            btn->setBounds (61, 473, 277, 38);
            editor->addAndMakeVisible (*btn);
            mock.push_back (std::move (btn));
            if (open)
            {
                const auto name = cymbalis::kPresets[(size_t) shot.preset].name;
                auto w = std::make_unique<Window> (fonts, juce::String (name));
                const float X0 = Window::kPlotX, W = Window::kPlotW;
                auto sf = [] (float v) { return (v - 1.0f) / 126.0f; };
                Lane s { "HIT STRENGTH", "HARD", "SOFT", {}, false, true,
                         { { 1, sf (6) }, { 48, sf (70) }, { 127, sf (127) } } };

                auto at = [] (const Lane& l, float v) { return tympanis::evalVelCurve (l.pts, v); };
                if (id == "nova_ride")
                {
                    s.area = { X0, 116, W, 120 };
                    s.edgeFrom = true; s.selected = 1;
                    s.glows = { { 40, at (s, 40) }, { 118, at (s, 118) }, { 87, at (s, 87) } };
                    Lane b1 { "BELL 2 POSITION", "BOW", "BELL", { X0, 282, W, 110 }, false, false,
                              { { 1, 0.45f }, { 80, 0.50f }, { 127, 0.72f } }, 0.45f, juce::String ("ROUND BLEND POSITION 1") };
                    b1.glows = { { 64, at (b1, 64) } };
                    Lane b2 { "BOW 2 POSITION", "EDGE", "BOW", { X0, 438, W, 110 }, false, false,
                              { { 1, 0.30f }, { 72, 0.36f }, { 127, 0.88f } }, 0.30f, juce::String ("ROUND BLEND POSITION 2") };
                    b2.glows = { { 104, at (b2, 104) } };
                    w->lanes = { s, b1, b2 };
                    w->hasEdgeFrom = true; w->edgeFrom = 112;
                    w->readout = "VEL 48  " + kDot + "  PLAYS AS 70";
                }
                else if (id == "splash_8")
                {
                    s.area = { X0, 116, W, 400 };
                    s.edgeFrom = true;
                    s.glows = { { 70, at (s, 70) }, { 124, at (s, 124) } };
                    w->lanes = { s };
                    w->hasEdgeFrom = true; w->edgeFrom = 120;
                }
                else if (id == "primal_stack")
                {
                    s.area = { X0, 116, W, 400 };
                    s.glows = { { 55, at (s, 55) }, { 96, at (s, 96) } };
                    w->lanes = { s };
                }
                else // hihat
                {
                    s.area = { X0, 116, W, 170 };
                    s.edgeFrom = true;
                    s.glows = { { 92, at (s, 92) } };
                    Lane p { "PEDAL", "OPEN", "CLOSED", { X0, 396, W, 170 }, true, true,
                             { { 0, 0.0f }, { 40, 0.08f }, { 96, 0.70f }, { 127, 1.0f } } };
                    p.knobName = "CC 1";
                    p.selected = 2;
                    p.glows = { { 64, at (p, 64) } };
                    w->lanes = { s, p };
                    w->hasEdgeFrom = true; w->edgeFrom = 0;
                    w->readout = "CC 96  " + kDot + "  " + juce::String (juce::roundToInt (at (p, 96) * 100.0f)) + "% OPEN";
                }
                w->setBounds (466, 60, 700, 680);
                editor->addAndMakeVisible (*w);
                mock.push_back (std::move (w));
            }
        }
        else if (std::getenv ("VELMAP"))
            continue;
        const auto image = editor->createComponentSnapshot (editor->getLocalBounds(), true, 1.0f);
        const auto file = dir.getChildFile (prefix + "-" + shot.suffix + ".png");
        file.deleteFile();
        juce::FileOutputStream out (file);
        juce::PNGImageFormat png;
        if (! out.openedOk() || ! png.writeImageToStream (image, out))
        {
            std::fprintf (stderr, "cannot write %s\n", file.getFullPathName().toRawUTF8());
            ++failures;
            continue;
        }
        std::printf ("%s (%d x %d)\n", file.getFullPathName().toRawUTF8(), image.getWidth(), image.getHeight());
    }
    return failures == 0 ? 0 : 1;
}
