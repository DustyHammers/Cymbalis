// Tuning code only (CYMBALIS_WITH_TUNING, docs/TUNING.md): the processor's meters and the tuning in its
// session state. The tuning values and their hand-over to the audio thread are the cymbal instrument's
// (shared/cymbal, docs/INSTRUMENT.md).
#include "PluginProcessor.h"
#include "TuningFields.h"

#include <cmath>

namespace
{
constexpr double kHitWindowSeconds = 0.5;  // the last hit's peak and RMS are measured over this
constexpr double kOutputRmsSeconds = 0.3;  // output RMS smoothing
} // namespace

// Audio thread. Before the Volume knob: the last hit's 500 ms. After it: the output meters.
void CymbalisProcessor::meterBlock (const float* left, const float* right, int n, bool afterVolume) noexcept
{
    if (! afterVolume)
    {
        if (hitLeft > 0)
        {
            const int from = juce::jlimit (0, n, hitStart);
            const int m = (int) std::min<long> (hitLeft, (long) (n - from));
            for (int i = from; i < from + m; ++i)
            {
                hitSum += (double) left[i] * left[i] + (double) right[i] * right[i];
                hitMax = std::max ({ hitMax, (double) std::abs (left[i]), (double) std::abs (right[i]) });
            }
            hitLeft -= m;
            hitCount += m;
            hitPeakOut.store ((float) hitMax);
            hitRmsOut.store (hitCount > 0 ? (float) std::sqrt (hitSum / (2.0 * (double) hitCount)) : 0.0f);
            if (hitLeft <= 0)
                hitComplete.store (true);
        }
        hitStart = 0;
        return;
    }
    double sum = 0.0;
    float peak = 0.0f;
    for (int i = 0; i < n; ++i)
    {
        sum += (double) left[i] * left[i] + (double) right[i] * right[i];
        peak = std::max ({ peak, std::abs (left[i]), std::abs (right[i]) });
    }
    float was = meterPeak.load();
    while (peak > was && ! meterPeak.compare_exchange_weak (was, peak)) {}
    if (peak >= 1.0f)
        meterClip.store (true);
    const double rate = instrument->preparedRate();
    if (n > 0 && rate > 0.0)
    {
        const double a = std::exp (-(double) n / (kOutputRmsSeconds * rate));
        meterMs = sum / (2.0 * n) + (meterMs - sum / (2.0 * n)) * a;
        meterRms.store ((float) std::sqrt (meterMs));
    }
}

// Audio thread, at a strike at sample `at` of the block.
void CymbalisProcessor::startHitMeter (int row, int entry, double velocity, int at) noexcept
{
    hitRow.store (row);
    hitEntry.store (entry);
    hitVelocity.store ((float) velocity);
    hitStart = at;
    hitLeft = (long) std::lround (kHitWindowSeconds * instrument->preparedRate());
    hitCount = 0;
    hitSum = hitMax = 0.0;
    hitPeakOut.store (0.0f);
    hitRmsOut.store (0.0f);
    hitComplete.store (false);
}

CymbalisProcessor::Meters CymbalisProcessor::readMeters() noexcept
{
    Meters m;
    m.outPeak = meterPeak.exchange (0.0f);
    m.outRms = meterRms.load();
    m.clip = meterClip.load();
    m.hitRow = hitRow.load();
    m.hitEntry = hitEntry.load();
    m.hitVelocity = hitVelocity.load();
    m.hitPeak = hitPeakOut.load();
    m.hitRms = hitRmsOut.load();
    m.hitComplete = hitComplete.load();
    return m;
}

// The tuning of every preset that differs from its bake, as tuning files.
void CymbalisProcessor::writeTuningState (juce::XmlElement& session, const cymbalis::SessionState& state) const
{
    for (int k = 0; k < cymbalis::kNumPresets; ++k)
    {
        const auto& bake = library->preset (k).bake;
        if (bake == nullptr || ! state.tuning[(size_t) k])
            continue;
        const auto& t = *state.tuning[(size_t) k];
        if (! cymbalis::tuning::isModified (*bake, t))
            continue;
        auto* e = session.createNewChildElement ("Tuning");
        e->setAttribute ("preset", cymbalis::kPresets[(size_t) k].id);
        e->addTextElement (cymbalis::tuning::toJson (*bake, cymbalis::kPresets[(size_t) k].id, t, JucePlugin_Name));
    }
}

// The session's tuning of every preset that has one (the last valid tuning file naming it); the
// others go back to their bake's values (cymbalis::session::apply).
void CymbalisProcessor::readTuningState (const juce::XmlElement& session, const cymbalis::PresetLibrary& library,
                                         cymbalis::SessionState& state)
{
    for (int k = 0; k < cymbalis::kNumPresets; ++k)
    {
        const auto& bake = library.preset (k).bake;
        if (bake == nullptr)
            continue;
        for (auto* e : session.getChildWithTagNameIterator ("Tuning"))
            if (e->getStringAttribute ("preset") == cymbalis::kPresets[(size_t) k].id)
            {
                cymbalis::Tuning loaded;
                if (cymbalis::tuning::fromJson (e->getAllSubText(), *bake, cymbalis::kPresets[(size_t) k].id, loaded).isEmpty())
                    state.tuning[(size_t) k] = loaded;
            }
    }
}
