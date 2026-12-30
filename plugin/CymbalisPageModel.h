#pragma once

// Cymbalis's side of the cymbal page (shared/cymbal_ui, docs/CYMBAL_PAGE.md): the selected cymbal is the
// processor's one cymbal, and the page's popups open in the editor's popup layer. Every call forwards; the
// processor keeps its own methods, which the rest of the editor and the tools use.

#include "CymbalPageModel.h"
#include "PluginProcessor.h"

#include <functional>
#include <memory>

class CymbalisPageModel final : public cymbalis::ui::CymbalPageModel
{
public:
    // The editor's popup layer, in `layer`'s coordinates (the editor's design units): `show` opens a
    // popup at a rectangle and calls the function given when it closes; `close` closes the open one.
    using ShowPopup = std::function<void (std::unique_ptr<juce::Component>, juce::Rectangle<int>, std::function<void()>)>;
    CymbalisPageModel (CymbalisProcessor& processor, const juce::Component& layer, ShowPopup show, std::function<void()> close);

    int presetIndex() const override { return processor.presetIndex(); }
    juce::String presetName() const override { return processor.presetName(); }
    juce::String presetError() const override { return processor.presetError(); }

    int slotNote (int slot) const override { return processor.slotNote (slot); }
    void setSlotNote (int slot, int note) override { processor.setSlotNote (slot, note); }
    void startMidiLearn (int slot) override { processor.startMidiLearn (slot); }
    void cancelMidiLearn() override { processor.cancelMidiLearn(); }
    int midiLearnSlot() const override { return processor.midiLearnSlot(); }
    cymbalis::Stick shownStick (int slot) const override { return processor.shownStick (slot); }
    bool stickSelectable (int slot) const override { return processor.stickSelectable (slot); }
    cymbalis::Stick slotStick (int slot) const override { return processor.slotStick (slot); }
    void setSlotStick (int slot, cymbalis::Stick stick) override { processor.setSlotStick (slot, stick); }

    int pedalCc() const override { return processor.pedalCc(); }
    void setPedalCc (int cc) override { processor.setPedalCc (cc); }
    int chokeCc() const override { return processor.chokeCc(); }
    void setChokeCc (int cc) override { processor.setChokeCc (cc); }
    float pedalOpenness() const override { return processor.pedalOpenness(); }

    bool presetHasChain (int preset) const override { return processor.presetHasChain (preset); }
    bool chainOn (int preset) const override { return processor.chainOn (preset); }
    void setChainOn (int preset, bool on) override { processor.setChainOn (preset, on); }
    float chainEnvelope() const override { return processor.chainEnvelope(); }

    bool presetHasJingles (int preset) const override { return processor.presetHasJingles (preset); }
    bool jinglesOn (int preset, int ring) const override { return processor.jinglesOn (preset, ring); }
    float jingleShake (int ring, int pair) const override { return processor.jingleShake (ring, pair); }
    void setJinglesOn (int preset, int ring, bool on) override { processor.setJinglesOn (preset, ring, on); }

    // Each hit also goes to onHit (the VELOCITY MAP's window), as the page takes it.
    bool popHit (cymbalis::HitEvent& e) override
    {
        const bool got = processor.popHit (e);
        if (got && onHit)
            onHit (e);
        return got;
    }
    std::function<void (const cymbalis::HitEvent&)> onHit;

    cymbalis::CymbalVelocityMap velocityMap() const override { return processor.velocityMap (processor.presetIndex()); }
    void setVelocityMap (const cymbalis::CymbalVelocityMap& m) override { processor.setVelocityMap (processor.presetIndex(), m); }
    cymbalis::CymbalInstrument::StandardSwell standardSwell() const override { return processor.standardSwell (processor.presetIndex()); }
    cymbalis::CymbalInstrument::StandardSwell rowStandardSwell (int slot) const override { return processor.standardSwell (processor.presetIndex(), slot); }
    void clearHits() override { processor.clearHits(); }

#if CYMBALIS_TUNING
    // The FOOT and SPLASH tabs' pedal values: the current preset's tuning values (its TUNING page's), on a hi-hat.
    bool hasPedalValues() const override { return cymbalis::kPresets[(size_t) processor.presetIndex()].pedal; }
    double pedalValue (PedalValue v) const override { return field (processor.tuning (processor.presetIndex()).cymbal, v); }
    double pedalValueBaked (PedalValue v) const override
    {
        const auto bake = processor.presetBake (processor.presetIndex());
        return bake != nullptr ? field (bake->tuning.cymbal, v) : pedalValue (v);
    }
    void setPedalValue (PedalValue v, double value) override
    {
        const int p = processor.presetIndex();
        auto t = processor.tuning (p);
        field (t.cymbal, v) = value;
        processor.setTuning (p, t);
    }
#endif

    bool hasPanWidth() const override { return true; }
    float panWidth() const override { return processor.panWidth(); }
    void setPanWidth (float w) override { processor.setPanWidth (w); }

    juce::RangedAudioParameter& knobParameter (KnobId knob) override;

    void showPopup (std::unique_ptr<juce::Component> popup, const juce::Component& from, juce::Rectangle<int> bounds,
                    std::function<void()> onClose) override;
    void closePopup() override;

private:
#if CYMBALIS_TUNING
    static double& field (cymbalis::CymbalTuning& c, PedalValue v)
    {
        switch (v)
        {
            case PedalValue::footRearm: return c.hhFootRearm;
            case PedalValue::footShut: return c.hhFootShutMs;
            case PedalValue::splashWindow: return c.hhSplashWindowMs;
            case PedalValue::splashReopen: return c.hhSplashReopen;
            case PedalValue::splashSoften: return c.hhSplashSoftenDb;
        }
        return c.hhFootRearm;
    }
    static double field (const cymbalis::CymbalTuning& c, PedalValue v) { return field (const_cast<cymbalis::CymbalTuning&> (c), v); }
#endif
    CymbalisProcessor& processor;
    const juce::Component& layer;
    ShowPopup show;
    std::function<void()> close;
};
