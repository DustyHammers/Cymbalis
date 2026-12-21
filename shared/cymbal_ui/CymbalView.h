#pragma once

// The wireframe cymbal (docs/UI_SPEC.md section 11): the cymbal area of the editor, drawn over
// the background image and under every control. It is drawn on the GPU through OpenGL, on the
// context's own thread: the area's part of the background as a texture, then the lines (the mesh
// and the surface lines, combined in a layer of their own as the reference does), the hardware on
// the bell (the felt, washer and wing nut, or the rod and sleeve, CymbalHardware.h; the hi-hat's
// clutch and rod), the glow and the flashes; on the presets with a sizzle chain, the chain while it
// is on (ChainDrawing.h). A preset whose cymbal stands on others (the hi-hat's two cymbals; PRIMAL
// STACK's four pieces, CymbalShape::lower) draws them from the bottom up, each hiding what is under
// it. The static geometry is uploaded once per preset;
// per frame only the mesh's heights, slopes and glow and a few uniforms change. New frames are
// drawn only while a hit moves the cymbal (HitTracker asks for them at 30 Hz), and on a resize
// or a preset change. JUCE's software renderer never draws the moving cymbal, and the message
// thread paints nothing per frame. Each preset's cymbal (its geometry, the pieces under it, the
// hardware on its bell) is built the first time the preset is shown and kept, in this view: shown
// again, nothing is built.
//
// Without OpenGL (no context, or its shaders fail) the cymbal is drawn at rest with JUCE's
// drawing, once per preset or size: no motion, no glow. Hits then show only as the lit row.

#include "ChainDrawing.h"
#include "JingleDrawing.h"
#include "CymbalHardware.h"
#include "CymbalModel.h"
#include "PageLook.h"
#include "SlotTable.h"

#include <juce_opengl/juce_opengl.h>

#include <array>
#include <atomic>
#include <memory>

namespace cymbalis::ui
{

class CymbalView final : public juce::Component, private juce::OpenGLRenderer, private juce::Timer
{
public:
    // `backdrop` is what the view is drawn over, at its design size (the owner's background
    // under the view's place; none: the palette's background colour).
    CymbalView (const Fonts& fonts, const juce::Image& backdrop);
    ~CymbalView() override;

    // The cymbal area's size, design units. Cymbalis places it at 400,40 (to 1180,750), inside
    // the right column's divider (x 1188) and above the bottom row's (y 757).
    static constexpr int designWidth = 780, designHeight = 710;
    // The wireframe's projection (CymbalModel, the reference's 1536 x 1024 page) puts the view's
    // top left corner here, wherever the owner places the view.
    static juce::Point<int> frameOrigin() { return { 400, 40 }; }

    // The preset's cymbal; with a load error, the error instead. Built the first time the preset is
    // given (on the message thread, measured on Linux: up to about 100 ms, PRIMAL STACK's four
    // pieces about 160 ms) and kept; given again, it is reused.
    void setPreset (int preset, const juce::String& error);
    // How many presets' cymbals it has built (each preset once; for tools/cymbal_page_test).
    int presetsBuilt() const noexcept { return numBuilt; }
    // The cymbal the hits strike (the hi-hat's top cymbal; PRIMAL STACK's bell, piece 0), and the
    // pieces under it (CymbalShape::lower, the nearest first: the hi-hat's bottom cymbal; PRIMAL
    // STACK's top hat, bottom hat and china, pieces 1 to 3; else none).
    using Lower = std::array<std::shared_ptr<const wire::Geometry>, 4>;
    std::shared_ptr<const wire::Geometry> geometry() const { return shownGeometry; }
    std::shared_ptr<const wire::Geometry> lowerGeometry (int k = 0) const { return shownLower[(size_t) k]; }
    Lower lowerGeometries() const { return shownLower; }

    // The hi-hat's opening, 0 closed to 1 open (the pedal's smoothed openness): its top cymbal,
    // clutch and rod rise by opening x 0.7" (message thread). A new frame is drawn with it.
    void setOpening (float opening);
    float opening() const noexcept { return shownOpening; }

    // The hits to show (message thread): with OpenGL, a new frame is drawn with them.
    void setHits (const wire::Hit* hits, int count);

    // The sizzle chain (message thread; the editor calls it on its timer, on the presets with a
    // chain): drawn while `on`, its beads lifted with `envelope`, the sound's chain envelope
    // smoothed by the editor (0: at rest; at most 1.5). With OpenGL a new frame is drawn while the
    // envelope is above 0 (unless hits are moving the cymbal: their frames show it), and once when
    // it falls to 0 or the switch changes; the still drawing shows the chain at rest while on.
    void setChain (bool on, float envelope);

    // The jingle rings (message thread; the editor calls it on its timer, on the presets with one): ring r drawn while
    // on[r] (kMaxJingleRings flags), each ring's pairs' upper jingles moved with `shakes` (kMaxJingleRings x kJinglePairs, ring-major: the sound's
    // shakes smoothed by the editor; 0 at rest). The hi-hat's ring on its top cymbal; a stack's ring 0 on its lowest
    // piece and ring 1 on the piece under its top (PRIMAL STACK's china and top hat). With OpenGL a new frame is
    // drawn while a shake is above 0 (unless hits are moving the cymbal: their frames show it), and once when they
    // all fall to 0 or the switch changes; the still drawing shows the rings at rest while on.
    static constexpr int kMaxJingleRings = 2;
    void setJingles (const bool* on, const float* shakes);

    // Whether OpenGL draws the cymbal now. Its counts since it was made or reset (for
    // tools/cymbalis_uitest): the frames drawn and the render thread's time for them, the times
    // it was given hits; and how many hits it shows now.
    bool usesOpenGL() const noexcept { return glActive.load(); }
    struct Stats
    {
        int frames = 0;
        double totalMs = 0.0, worstMs = 0.0;
        int updates = 0, hits = 0;
        // The last frame's wobble (the hits' tilt, its size): the share drawn (the hi-hat's 0.15 +
        // 0.85 x its opening; else 1), the top cymbal's drawn and its full tilt, and the hi-hat's
        // bottom cymbal's (always 0: it stays still).
        double wobble = 1.0, tiltDrawn = 0.0, tiltFull = 0.0, tiltBottom = 0.0;
    };
    Stats stats() const noexcept;
    void resetStats() noexcept;
    juce::String renderer() const; // the OpenGL renderer's name, once a context has started

    // Off: the cymbal is always drawn still with JUCE's drawing (tools/cymbalis_snapshot,
    // which cannot capture OpenGL).
    static void setOpenGLAllowed (bool allowed) noexcept;

    void paint (juce::Graphics& g) override;

private:
    struct Gpu;
    class Accessibility;
    std::unique_ptr<juce::AccessibilityHandler> createAccessibilityHandler() override;
    // On the hi-hat, for screen readers (and tools/cymbalis_uitest): its opening, and the last
    // frame's wobble (Stats).
    juce::String hiHatDescription() const;

    void newOpenGLContextCreated() override;
    void renderOpenGL() override;
    void openGLContextClosing() override;
    void timerCallback() override;
    // Hidden (the editor's TUNING page), JUCE closes the OpenGL context and nothing renders;
    // the watch on the context's start stops, and starts again when the view shows.
    void visibilityChanged() override;

    void attachOpenGL();
    void detachOpenGL();
    juce::Image renderStill (float scale) const;

    const Fonts& fonts;
    juce::Image background; // the backdrop, ARGB
    // Each preset's cymbal, built the first time it is shown (setPreset) and never changed after:
    // its geometry, the pieces under it (the hi-hat's bottom cymbal, PRIMAL STACK's hats and china),
    // and the hardware on its bell (none on the hi-hat). The render thread may hold them too.
    struct Built
    {
        bool done = false;
        std::shared_ptr<const wire::Geometry> geometry;
        Lower lower;
        std::shared_ptr<const wire::CymbalHardware> hardware;
    };
    std::array<Built, kNumPresets> built;
    int numBuilt = 0;
    std::shared_ptr<const wire::Geometry> shownGeometry;
    Lower shownLower;
    bool shownHiHat = false; // the hi-hat (its top cymbal's Hardware::clutch): it opens with the pedal
    // The hardware on the bell (every preset but the hi-hat: the felt, washer and wing nut, or the
    // rod and sleeve), built with the geometry.
    std::shared_ptr<const wire::CymbalHardware> shownHardware;
    // The sizzle chain and the sizzler it hangs from (in place of shownHardware while the chain is
    // on), built for the preset the first time the chain is switched on; whether it is on and its
    // envelope, as last given.
    std::shared_ptr<const wire::ChainDrawing> shownChain;
    std::shared_ptr<const wire::CymbalHardware> shownSizzler;
    bool shownChainOn = false;
    float shownEnvelope = 0.0f;
    // The jingle rings, built for the preset the first time they are switched on, and the piece each sits on (0: the
    // top cymbal; k: lower piece k - 1; -1: none); whether they are on and the shakes, as last given.
    std::array<std::shared_ptr<const wire::JingleDrawing>, kMaxJingleRings> shownRings;
    std::array<int, kMaxJingleRings> shownRingPiece { -1, -1 };
    bool shownRingsBuilt = false;
    std::array<bool, kMaxJingleRings> shownRingOn {}; // each ring on (setJingles)
    bool shownJinglesOn = false;                      // any of them
    std::array<float, kMaxJingleRings * wire::kJinglePairs> shownShakes {};
    int shownPreset = -1;
    float shownOpening = 0.0f;
    juce::String error;

    // The still drawing (no OpenGL), at the physical scale, opening and chain it was made for.
    juce::Image still;
    float stillScale = 0.0f, stillOpening = -1.0f;
    bool stillChain = false;
    std::array<bool, kMaxJingleRings> stillJingles {};
    const wire::Geometry* stillGeometry = nullptr;

    // OpenGL. The geometry and hits for the render thread, under `lock`.
    juce::OpenGLContext context;
    std::atomic<bool> glActive { false }, glStarted { false }, glCreated { false }, glFailed { false };
    bool attached = false;
    double attachedMs = 0.0;
    juce::SpinLock lock;
    std::shared_ptr<const wire::Geometry> pendingGeometry;
    Lower pendingLower;
    std::shared_ptr<const wire::CymbalHardware> pendingHardware;
    std::shared_ptr<const wire::ChainDrawing> pendingChain; // none while the chain is off
    float pendingEnvelope = 0.0f;
    std::array<std::shared_ptr<const wire::JingleDrawing>, kMaxJingleRings> pendingRings; // none while a ring is off
    std::array<int, kMaxJingleRings> pendingRingPiece { -1, -1 };
    std::array<float, kMaxJingleRings * wire::kJinglePairs> pendingShakes {};
    std::array<wire::Hit, wire::kMaxHits> pendingHits {};
    int numPendingHits = 0;
    float pendingOpening = 0.0f;
    std::unique_ptr<Gpu> gpu; // render thread only

    mutable juce::SpinLock statsLock;
    Stats counts;            // under statsLock
    juce::String glRenderer; // under statsLock

    static std::atomic<bool> openGLAllowed;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (CymbalView)
};

} // namespace cymbalis::ui
