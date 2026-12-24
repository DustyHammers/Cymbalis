#include "NoteMap.h"

#include <algorithm>

namespace cymbalis
{

NoteMap::NoteMap (CymbalInstrument& c) : instrument (c)
{
    for (int k = 0; k < kNumPresets; ++k)
        for (int i = 0; i < kNumSlots; ++i)
            setSlotNote (k, i, defaultNote (k, i)); // the cymbals' shared notes, and the hi-hat's own
    for (std::size_t k = 0; k < sticks.size(); ++k)
        for (std::size_t i = 0; i < (std::size_t) kNumSlots; ++i)
            sticks[k][i].store ((int) kPresets[k].slots[i].defaultStick);
}

void NoteMap::setMidiChannel (int newChannel) noexcept
{
    channel.store (std::clamp (newChannel, 1, 16));
}

void NoteMap::setSlotNote (int preset, int slot, int note) noexcept
{
    if (preset >= 0 && preset < kNumPresets && slot >= 0 && slot < kNumSlots)
        notes[(std::size_t) noteSet (preset)][(std::size_t) slot].store (std::clamp (note, -1, 127));
}

void NoteMap::setPedalCc (int cc) noexcept
{
    pedalController.store (std::clamp (cc, 1, 127));
}

void NoteMap::setSlotStick (int preset, int slot, Stick stick) noexcept
{
    if (preset >= 0 && preset < kNumPresets && slot >= 0 && slot < kNumSlots && hasStickChoice (preset, slot)
        && stick != Stick::none)
        sticks[(std::size_t) preset][(std::size_t) slot].store ((int) stick);
}

Stick NoteMap::shownStick (int preset, int slot) const noexcept
{
    switch (kPresets[(std::size_t) preset].slots[(std::size_t) slot].stick)
    {
        case StickDisplay::choice: return slotStick (preset, slot);
        case StickDisplay::tip: return Stick::tip;
        case StickDisplay::shoulder: return Stick::shoulder;
        case StickDisplay::dash: break;
    }
    return Stick::none;
}

bool NoteMap::stickSelectable (int preset, int slot) const noexcept
{
    return kPresets[(std::size_t) preset].slots[(std::size_t) slot].stick == StickDisplay::choice;
}

void NoteMap::beginBlock() noexcept
{
    blockChannel = channel.load();
    blockPedalCc = pedalController.load();
    blockChokeCc = chokeController.load();
}

void NoteMap::setChokeCc (int cc) noexcept
{
    chokeController.store (std::clamp (cc, 1, 127));
}

void NoteMap::noteOn (int midiChannel, int note, int velocity, int sample) noexcept
{
    if (midiChannel != blockChannel)
        return;
    int learning = learnSlot.load();
    if (learning >= 0 && learnSlot.compare_exchange_strong (learning, -1))
        setSlotNote (instrument.presetIndex(), learning, note);
    if (! instrument.isPlaying())
        return;
    const double v = velocity / 127.0;
    const int preset = instrument.playingPreset();
    const auto& noteRow = notes[(std::size_t) noteSet (preset)];
    for (std::size_t s = 0; s < kSlots.size(); ++s)
    {
        if (noteRow[s].load() != note)
            continue;
        instrument.strikeRow ((int) s, (Stick) sticks[(std::size_t) preset][s].load(), v, sample);
    }
}

void NoteMap::controlChange (int controller, int value, int sample) noexcept
{
    // The hi-hat pedal, on every channel (a keyboard's mod wheel sends on its own channel, often 1,
    // whatever the pads' channel is).
    if (controller == blockPedalCc)
        instrument.setPedal (value, sample);
    if (controller == blockChokeCc)
        instrument.setChoke (value, sample);
}

} // namespace cymbalis
