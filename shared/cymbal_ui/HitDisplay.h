#pragma once

// The hits on the cymbal (docs/UI_SPEC.md sections 10 and 11). The selected cymbal gives one event
// per strike (CymbalPageModel::popHit, from the audio thread's FIFO); the tracker reads them on the
// page's refresh, keeps up to 16 hits for the wireframe cymbal (CymbalView) to move with, and lights
// the row that played while its hit's flash lasts. Its own 30 Hz timer runs only while a hit is
// younger than 6 s: each tick hands the hits to the cymbal, which draws a new frame with them.

#include "CymbalPageModel.h"
#include "CymbalView.h"

#include <array>
#include <functional>
#include <memory>

namespace cymbalis::ui
{

class HitTracker final : private juce::Timer
{
public:
    HitTracker (CymbalPageModel& model, CymbalView& view);
    ~HitTracker() override;

    // The current preset's cymbal, and the pieces under it (CymbalView::lowerGeometries; PRIMAL
    // STACK's, whose rows strike them, CymbalShape::stackRows): the hits so far go.
    void setGeometry (std::shared_ptr<const wire::Geometry> g, CymbalView::Lower lower = {});

    // Called on the page's refresh (the owner's timer): takes the new hits from the model.
    void poll();

    // Paused while the cymbal is hidden (Cymbalis's TUNING page): the hits are still taken
    // from the FIFO, so that it never fills, but dropped: none is kept, drawn or lit, and the
    // timer stops. Resumed, nothing is replayed: the cymbal shows at rest.
    void setPaused (bool paused);

    // While a row's latest hit's flash lasts (T = 0.25 + 0.25 v seconds).
    bool rowLit (int slot) const noexcept { return lit[(size_t) slot]; }
    std::function<void (int slot)> onRowLitChanged;

    int numActive() const noexcept { return numHits; }
    bool moving() const noexcept { return isTimerRunning(); }

private:
    void timerCallback() override;
    void step (double nowMs);
    void addHit (const HitEvent& e, double nowMs);

    CymbalPageModel& model;
    CymbalView& view;
    std::shared_ptr<const wire::Geometry> geometry;
    CymbalView::Lower lowerPieces;
    juce::Random random;
    std::array<wire::Hit, wire::kMaxHits> hits {};
    int numHits = 0;
    std::array<double, kNumSlots> litUntilMs {};
    std::array<bool, kNumSlots> lit {};
    bool paused = false;
};

} // namespace cymbalis::ui
