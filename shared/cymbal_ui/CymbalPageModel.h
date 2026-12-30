#pragma once

// The selected cymbal as the cymbal page sees it (docs/CYMBAL_PAGE.md): what the page shows and
// changes, the five knobs' parameters, and where its popups open. The owner implements it: the
// Cymbalis plugin for its one cymbal, Modalis for the kit cymbal its tab has chosen. The page calls it
// on the message thread only; the hits come from the audio thread through popHit, which the owner's
// queue makes safe (cymbalis::HitFifo).

#include "CymbalInstrument.h" // HitEvent
#include "SlotTable.h"        // Stick, kPresets, kNumSlots

#include <juce_audio_processors/juce_audio_processors.h>

#include <functional>
#include <memory>

namespace cymbalis::ui
{

class CymbalPageModel
{
public:
    virtual ~CymbalPageModel() = default;

    // The preset: its index in kPresets (SlotTable.h), its name, and why it failed to load (empty
    // when it loaded).
    virtual int presetIndex() const = 0;
    virtual juce::String presetName() const = 0;
    virtual juce::String presetError() const = 0;

    // The rows (slots 0 to kNumSlots - 1, in the current preset): each one's MIDI note (-1: none);
    // MIDI learn (the next note-on is assigned to the learning slot; -1: none is learning); and its
    // stick: the one its box shows (Stick::none: a dash), whether the box can choose, and the choice.
    virtual int slotNote (int slot) const = 0;
    virtual void setSlotNote (int slot, int note) = 0;
    virtual void startMidiLearn (int slot) = 0;
    virtual void cancelMidiLearn() = 0;
    virtual int midiLearnSlot() const = 0;
    virtual Stick shownStick (int slot) const = 0;
    virtual bool stickSelectable (int slot) const = 0;
    virtual Stick slotStick (int slot) const = 0;
    virtual void setSlotStick (int slot, Stick stick) = 0;

    // The hi-hat (a preset with a pedal): the pedal's MIDI CC (1-127), and its smoothed openness,
    // 0 closed to 1 open.
    virtual int pedalCc() const = 0;
    virtual void setPedalCc (int cc) = 0;
    // The CHOKE's MIDI CC (decision 46; 1-127, default 1), its row's box (on presets with a choke). Defaults for an
    // owner without a choke.
    virtual int chokeCc() const { return 1; }
    virtual void setChokeCc (int /*cc*/) {}
    virtual float pedalOpenness() const = 0;

    // The sizzle chain: whether a preset has one and whether it is on, and the sound's chain
    // envelope (0 at rest, 1 a full hit's drive).
    virtual bool presetHasChain (int preset) const = 0;
    virtual bool chainOn (int preset) const = 0;
    // Sets a preset's chain switch (the SIZZLE panel's; the same switch as Cymbalis's TUNING page's).
    virtual void setChainOn (int /*preset*/, bool /*on*/) {}
    virtual float chainEnvelope() const = 0;

    // The jingle rings (docs/PORT_MAP.md, live-engine decision 45): whether a preset carries one, whether each ring is on
    // (ring 0 .. 1 in part order), and each ring's pairs' shakes (pair 0 .. 4; 0 at rest, about 1 on a full hit). Not
    // pure, so that an owner without rings (Modalis, until it takes them) builds as before and draws none.
    virtual bool presetHasJingles (int /*preset*/) const { return false; }
    virtual bool jinglesOn (int /*preset*/, int /*ring*/) const { return false; }
    virtual float jingleShake (int /*ring*/, int /*pair*/) const { return 0.0f; }
    // Sets a ring's switch (the JINGLES panel's OFF | ON; the same switch as Cymbalis's TUNING page's).
    virtual void setJinglesOn (int /*preset*/, int /*ring*/, bool /*on*/) {}

    // The hits, one per strike: popHit takes the oldest (false when none is left); clearHits drops
    // them all (when the page is made, so that hits from before it are not shown).
    virtual bool popHit (HitEvent& e) = 0;
    virtual void clearHits() = 0;

    // The five knobs' parameters (docs/UI_SPEC.md section 9).
    enum class KnobId
    {
        velocitySensitivity,
        volume,
        pan,
        blendPosition1,
        blendPosition2
    };
    virtual juce::RangedAudioParameter& knobParameter (KnobId knob) = 0;

    // WIDTH inside the PAN knob (docs/UI_SPEC.md section 9; docs/CYMBAL_PAGE.md): the cymbal's stereo image before
    // Pan, 0 (mono) .. 1 (as it plays, the default) .. 2, session state, not a host parameter. Not pure: an owner
    // without it (Modalis until its pin move takes it) keeps hasPanWidth false, and the PAN knob is as before.
    virtual bool hasPanWidth() const { return false; }
    virtual float panWidth() const { return 1.0f; }
    virtual void setPanWidth (float) {}

    // Where the page's popups open (the note menu, the TIP / SHOULDER popup, the PEDAL grid): a
    // layer the owner provides over its window, which closes the popup on a click outside it and
    // then calls onClose. `bounds` is in `from`'s coordinates. closePopup closes the open one.
    virtual void showPopup (std::unique_ptr<juce::Component> popup, const juce::Component& from, juce::Rectangle<int> bounds,
                            std::function<void()> onClose) = 0;
    virtual void closePopup() = 0;

    // The VELOCITY MAP (VelocityMapWindow, docs/VELOCITY_MAP.md) of the current preset, and its tuned swell (the
    // standard EDGE SWELL lane). Not pure: an owner without the map yet (Modalis until it adds it) keeps these,
    // a standard map that nothing changes.
    virtual CymbalVelocityMap velocityMap() const { return {}; }
    virtual void setVelocityMap (const CymbalVelocityMap&) {}
    virtual CymbalInstrument::StandardSwell standardSwell() const { return {}; }
    // The tuned swell of a bow row (slot 1 BOW, 4 BOW2), each with its own EDGE SWELL lane since 2026-12-27. Not
    // pure: by default the BOW row's (standardSwell) for either, as before; Cymbalis gives each row its own.
    virtual CymbalInstrument::StandardSwell rowStandardSwell (int slot) const
    {
        juce::ignoreUnused (slot);
        return standardSwell();
    }

    // The hi-hat's pedal values the VELOCITY MAP's FOOT and SPLASH tabs show under their curves (since 2026-12-30; the
    // current preset's tuning values, the same as its TUNING page's: FOOT RE-ARM %, FOOT AT SHUT ms, SPLASH WINDOW ms,
    // SPLASH REOPEN %, SPLASH SOFTEN dB), each one's baked value (its reset), and a change. Not pure: an owner without
    // them (Modalis until it takes them) keeps hasPedalValues false, and the tabs show their curves alone.
    enum class PedalValue
    {
        footRearm,
        footShut,
        splashWindow,
        splashReopen,
        splashSoften
    };
    virtual bool hasPedalValues() const { return false; }
    virtual double pedalValue (PedalValue) const { return 0.0; }
    virtual double pedalValueBaked (PedalValue) const { return 0.0; }
    virtual void setPedalValue (PedalValue, double) {}
};

} // namespace cymbalis::ui
