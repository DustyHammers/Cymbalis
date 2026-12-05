#pragma once

// The "hits" mode of CymbalisUiTest (docs/UI_SPEC.md sections 10 and 11). Unlike the other
// steps it runs Cymbalis's own processor and editor, compiled into this tool, so that it can
// time them. An audio thread plays note-ons in real time, a strike every 24 ms so that 16 hits
// move the cymbal, and processBlock is timed at 44.1 kHz with 256- and 128-sample blocks, with
// the audio thread at normal priority and as a real-time thread (as a host's audio thread is),
// in five cases:
//
//   editor closed           no editor
//   editor open, idle       the editor of a second processor, given no hits: open, nothing moves
//   editor open, hits       the editor at 1536 x 1024 in a window, the wireframe cymbal moving
//   hits, TUNING page       as "editor open, hits", on the editor's TUNING page: the cymbal is
//                           hidden, and it must draw no OpenGL frame and take no hit update
//                           (on main, before the TUNING page, this case had the Tuning window
//                           open over the cymbal instead)
//   TUNING page, idle       as "editor open, idle", on the editor's TUNING page: the page with
//                           no sound, so that its meters hold (against "hits, TUNING page":
//                           the cost of the meters moving)
//
// Each case runs three times, the cases in turn, and the editor closed once more at the end.
// Then the three cases run once more with 20" PAPER-THIN RIDE selected, and once each with 22"
// SWISH, 22" RAVEN MEDIUM-THIN RIDE, 24" EXTRA PAPER-THIN RIDE, 16" THIN CRASH and 18" MEDIUM-THIN CRASH, the heaviest
// cymbals to draw (their dented meshes), 20" THIN FLAT RIDE (since 2026-12-04, so that its drawing
// time is reported), and 14" HI HATS (two dented cymbals, its clutch and rod), at normal priority with
// 256-sample blocks. On 14" HI HATS the
// notes are its own (42 and 46) and its pedal CC sweeps from closed to open and back every 2 s, so
// the hats and the pedal drawing move as well. Then once more with each of the six presets with a
// sizzle chain, the chain on (docs/UI_SPEC.md, "Sizzle chain beads"): the chain's beads drawn,
// moving with the sizzle.
// For each case: processBlock's median and 99th percentile over all its runs, each run's
// worst block (and the worst against the block's time budget), the audio thread's CPU time
// per block, the CPU time of the rest of the process, the message thread's CPU time, and
// WindowServer's (macOS); then the
// editor open with hits against the editor closed. With an editor open: whether OpenGL draws
// the cymbal, the editor's paint calls (on the message thread) and the cymbal's OpenGL frames
// (their number, rate and render-thread time). Once, after the last hit, the run waits until
// every hit is older than 6 s and then counts, over one second, the frames, the paints and the
// hit updates (the hit tracker's ticks): all should be none. The editor's window is drawn as
// the plugin wrappers draw it (AudioProcessorEditor::wantsLayerBackedView). The timing starts
// once JUCE's splash screen, shown when the first editor opens, has gone.

#include <juce_events/juce_events.h>

#include <functional>
#include <memory>
#include <vector>

class HitTiming final : private juce::Timer
{
public:
    explicit HitTiming (std::function<void (int exitCode)> finished);
    ~HitTiming() override;

    enum class Editor
    {
        none, // no editor
        idle, // the editor of a second processor, given no hits
        hits, // the editor of the processor that plays
        tuning,    // as hits, on the editor's TUNING page
        tuningIdle // as idle, on the editor's TUNING page
    };
    struct Result;

private:
    struct Run;
    struct Step
    {
        Editor editor;
        int block;
        bool realtime;
        bool checkAfter; // after the last hit, count the frames, paints and hit updates
        int preset = -1; // the preset selected (cymbalis::kPresets), or -1: the default
        bool chain = false; // its sizzle chain on (its beads drawn moving with the sound)
    };

    void timerCallback() override;
    void finishRun();
    void report();

    std::function<void (int)> finished;
    std::vector<Step> steps;
    std::vector<Result> results;
    std::unique_ptr<Run> run;
    size_t next = 0;
    int phase = 0;
    double phaseStartMs = 0.0;
    double windowServerStartMs = -1.0;
    size_t lingerPaints = 0;
    int lingerFrames = 0, lingerUpdates = 0;
    double lingerCpuMs = 0.0;
};
