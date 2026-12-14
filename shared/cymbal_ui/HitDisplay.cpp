#include "HitDisplay.h"

#include <algorithm>

namespace cymbalis::ui
{

HitTracker::HitTracker (CymbalPageModel& m, CymbalView& v) : model (m), view (v) {}

HitTracker::~HitTracker()
{
    stopTimer();
}

void HitTracker::setGeometry (std::shared_ptr<const wire::Geometry> g, CymbalView::Lower lower)
{
    geometry = std::move (g);
    lowerPieces = std::move (lower);
    numHits = 0;
    litUntilMs.fill (0.0);
    step (juce::Time::getMillisecondCounterHiRes());
}

// While hits move, this tracker's own timer reads the FIFO (one 30 Hz frame clock); otherwise
// the page's refresh does, and a hit starts this one.
void HitTracker::poll()
{
    if (isTimerRunning())
        return;
    const double now = juce::Time::getMillisecondCounterHiRes();
    HitEvent e;
    if (paused)
    {
        while (model.popHit (e)) {} // dropped: the cymbal is hidden
        return;
    }
    bool any = false;
    while (model.popHit (e))
    {
        addHit (e, now);
        any = true;
    }
    if (any)
        step (now);
}

void HitTracker::setPaused (bool p)
{
    if (p == paused)
        return;
    paused = p;
    numHits = 0;
    litUntilMs.fill (0.0);
    if (paused)
    {
        stopTimer();
        for (int s = 0; s < kNumSlots; ++s)
            if (lit[(size_t) s])
            {
                lit[(size_t) s] = false;
                if (onRowLitChanged)
                    onRowLitChanged (s);
            }
    }
    else
    {
        // What waited while paused is dropped too: nothing missed is replayed.
        HitEvent e;
        while (model.popHit (e)) {}
        step (juce::Time::getMillisecondCounterHiRes()); // the cymbal at rest
    }
}

void HitTracker::timerCallback()
{
    const double now = juce::Time::getMillisecondCounterHiRes();
    HitEvent e;
    while (model.popHit (e))
        addHit (e, now);
    step (now);
}

// Drops the hits older than 6 s, updates the lit rows, and hands the hits to the cymbal (a new
// frame); the timer runs only while a hit moves.
void HitTracker::step (double now)
{
    int kept = 0;
    for (int i = 0; i < numHits; ++i)
        if (now - hits[(size_t) i].startMs < wire::kHitLifeMs)
            hits[(size_t) kept++] = hits[(size_t) i];
    numHits = kept;
    for (int s = 0; s < kNumSlots; ++s)
    {
        const bool on = now < litUntilMs[(size_t) s];
        if (on != lit[(size_t) s])
        {
            lit[(size_t) s] = on;
            if (onRowLitChanged)
                onRowLitChanged (s);
        }
    }
    view.setHits (hits.data(), numHits);
    if (numHits == 0)
        stopTimer();
    else if (! isTimerRunning())
        startTimerHz (30);
}

void HitTracker::addHit (const HitEvent& e, double now)
{
    if (e.slot < 0 || e.slot >= kNumSlots || geometry == nullptr)
        return;
    if (numHits == wire::kMaxHits) // the oldest goes
    {
        std::move (hits.begin() + 1, hits.begin() + numHits, hits.begin());
        --numHits;
    }
    // 4 to 5 o'clock: 45 degrees clockwise from 3 o'clock, +-12 degrees at random.
    const double angle = juce::degreesToRadians (45.0 + 24.0 * (random.nextDouble() - 0.5));
    const double velocity = juce::jlimit (0.0, 1.0, (double) e.velocity);
    const bool shoulder = e.stick == (std::int8_t) Stick::shoulder;
    const auto& shape = geometry->shape;
    if (shape.hasStackRows)
    {
        // A stack (PRIMAL STACK's stack_draw, the CHIME STACKS' chime_stack_draw): the row strikes its own
        // piece at its own radius, as a bow or an edge hit (StackRow), and gives the whole stack the row's
        // wobble. The angle as on every preset.
        const auto& row = shape.stackRows[(size_t) e.slot];
        const auto& piece = row.piece == 0 ? geometry : lowerPieces[(size_t) (row.piece - 1)];
        if (piece == nullptr)
            return;
        auto h = wire::makeHitAt (*piece, now, row.radius, row.edge, velocity, shoulder, angle);
        h.piece = (std::uint8_t) row.piece;
        h.ownMotion = true;
        h.motion = { row.amplitude, row.tau, row.frequency, row.spin };
        hits[(size_t) numHits++] = h;
    }
    else
        hits[(size_t) numHits++] = wire::makeHit (*geometry, now, e.position, velocity, shoulder, angle, e.rim);
    litUntilMs[(size_t) e.slot] = now + 1000.0 * wire::flashSeconds (velocity);
}

} // namespace cymbalis::ui
