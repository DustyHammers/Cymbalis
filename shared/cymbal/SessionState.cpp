#include "SessionState.h"

#include "Jingles.h"

#include <cstdint>
#include <cwctype>

namespace cymbalis::session
{

namespace
{
// A jingle ring's session key: jingles_<preset id> on a preset of one bake, jingles_<preset id>_<part id> on a preset
// made of parts (PRIMAL STACK: jingles_primal_stack_china, jingles_primal_stack_hats).
std::string jingleKey (int preset, int ring)
{
    const auto& info = kPresets[(std::size_t) preset];
    std::string key = std::string ("jingles_") + info.id;
    if (info.numParts > 0)
        for (int p = 0; p < info.numParts; ++p)
            if (jingleRing (preset, p) == ring)
                key += std::string ("_") + info.parts[(std::size_t) p].id;
    return key;
}

// A preset a saved session may name that the plugin no longer has, and the one in its place
// (docs/PORT_MAP.md, "Stine Flat Ride"): such a session opens on the new preset with the old one's
// sticks and notes of its own, but not its tuning, which belonged to another cymbal (its Tuning element
// names the old preset, so the owner passes over it).
struct FormerPreset
{
    const char* id;  // the id sessions saved
    const char* now; // the id of the preset in its place
};
constexpr FormerPreset kFormerPresets[] = { { "smoke_flat_ride", "stine_flat_ride" } };

// PRIMAL STACK's parts before live-engine decision 42 (SessionState.h, FormerPart).
constexpr FormerPart kFormerParts[] = {
    { "primal_stack", "china_tip", "china", "EDGE", "TIP", false },
    { "primal_stack", "china_edge", "china", "EDGE", "EDGE", true },
    { "primal_stack", "hats_tip", "hats", "EDGE", "TIP", false },
    { "primal_stack", "hats_edge", "hats", "EDGE", "EDGE", true },
};

// The former id of a preset, or nullptr.
const char* formerId (int preset)
{
    for (const auto& f : kFormerPresets)
        if (std::string (f.now) == kPresets[(std::size_t) preset].id)
            return f.id;
    return nullptr;
}

// Saved attributes, read as an XML element's: the first attribute of a name counts.
class Reader
{
public:
    explicit Reader (const SessionAttributes& a) : attributes (a) {}

    const std::string* find (const std::string& name) const
    {
        for (const auto& a : attributes)
            if (a.name == name)
                return &a.value;
        return nullptr;
    }
    bool has (const std::string& name) const { return find (name) != nullptr; }
    std::string text (const std::string& name, const std::string& fallback) const
    {
        const auto* v = find (name);
        return v != nullptr ? *v : fallback;
    }
    // A number as Cymbalis always read one (JUCE's String::getIntValue, here without JUCE): leading
    // white space (a character for which iswspace holds, the text read as UTF-8), a minus sign (no plus),
    // then the digits up to the first other character, in wrapping unsigned arithmetic; 0 for none.
    static int number (const std::string& text)
    {
        const char* s = text.c_str();
        while (std::iswspace ((std::wint_t) peek (s)) != 0)
            s = skip (s);
        const bool negative = *s == '-';
        if (negative)
            ++s;
        unsigned int v = 0;
        for (;;)
        {
            const auto c = decode (s);
            if (c >= '0' && c <= '9')
                v = v * 10u + (unsigned int) (c - '0');
            else
                break;
        }
        return negative ? (int) (0u - v) : (int) v;
    }
    int number (const std::string& name, int fallback) const
    {
        const auto* v = find (name);
        return v != nullptr ? number (*v) : fallback;
    }

    // The value for `key`, or, where there is none, for the same key under the preset's former id
    // (stick_smoke_flat_ride_BOW for stick_stine_flat_ride_BOW), or `fallback`.
    std::string presetValue (int preset, const std::string& key, const std::string& fallback) const
    {
        if (const auto* v = find (key))
            return *v;
        if (const char* old = formerId (preset))
        {
            const auto oldKey = replaceAll (key, std::string ("_") + kPresets[(std::size_t) preset].id + "_", std::string ("_") + old + "_");
            if (oldKey != key)
                if (const auto* v = find (oldKey))
                    return *v;
        }
        return fallback;
    }

private:
    // The character at s, decoded as JUCE decodes UTF-8 (a lead byte's bits, then the continuation bytes
    // that follow, as many as it announces), with s moved past the bytes read.
    static std::uint32_t decode (const char*& s)
    {
        const auto lead = (unsigned char) *s;
        if (lead == 0)
            return 0;
        ++s;
        if (lead < 0x80)
            return lead;
        std::uint32_t n = lead, mask = 0x7f, bit = 0x40;
        int extra = 0;
        while ((n & bit) != 0 && bit > 0x8)
        {
            mask >>= 1;
            ++extra;
            bit >>= 1;
        }
        n &= mask;
        while (--extra >= 0)
        {
            const auto next = (unsigned char) *s;
            if ((next & 0xc0) != 0x80)
                break;
            ++s;
            n = (n << 6) | (next & 0x3f);
        }
        return n;
    }
    static std::uint32_t peek (const char* s) { return decode (s); }
    // The next character after s, stepped over as JUCE steps (by the lead byte's count), never past
    // the end.
    static const char* skip (const char* s)
    {
        const auto lead = (unsigned char) *s;
        if (lead == 0)
            return s;
        ++s;
        if (lead >= 0x80)
            for (unsigned int bit = 0x40; (lead & bit) != 0 && bit > 0x8 && *s != 0; bit >>= 1)
                ++s;
        return s;
    }

    static std::string replaceAll (std::string s, const std::string& from, const std::string& to)
    {
        if (from.empty())
            return s;
        for (std::size_t i = s.find (from); i != std::string::npos; i = s.find (from, i + to.size()))
            s.replace (i, from.size(), to);
        return s;
    }

    const SessionAttributes& attributes;
};
} // namespace

std::string noteKey (int preset, int slot)
{
    return std::string ("note_") + (kPresets[(std::size_t) preset].ownNotes ? std::string (kPresets[(std::size_t) preset].id) + "_" : std::string())
           + kSlots[(std::size_t) slot].label;
}

std::string stickKey (int preset, int slot)
{
    return std::string ("stick_") + (preset == 0 ? std::string() : std::string (kPresets[(std::size_t) preset].id) + "_")
           + kSlots[(std::size_t) slot].label;
}

std::vector<FormerPart> formerParts (int preset, int part)
{
    std::vector<FormerPart> out;
    const auto& info = kPresets[(std::size_t) preset];
    if (part < 0 || part >= info.numParts)
        return out;
    for (const auto& f : kFormerParts)
        if (std::string (f.preset) == info.id && std::string (f.now) == info.parts[(std::size_t) part].id)
            out.push_back (f);
    return out;
}

const FormerPart* formerPart (int preset, const std::string& id)
{
    for (const auto& f : kFormerParts)
        if (std::string (f.preset) == kPresets[(std::size_t) preset].id && id == f.id)
            return &f;
    return nullptr;
}

#if CYMBALIS_TUNING
std::pair<std::string, std::string> formerArticulationIds (const BakeData& bake, const FormerPart& part)
{
    const int from = bake.slotIndex (part.entry), to = bake.slotIndex (part.nowEntry);
    if (from < 0 || to < 0)
        return {};
    return { bake.slots[(std::size_t) from].id, bake.slots[(std::size_t) to].id };
}

std::optional<Tuning> fromFormerParts (const BakeData& bake, const std::vector<FormerTuning>& read)
{
    if (read.empty())
        return std::nullopt;
    Tuning t = bake.tuning;
    for (const auto& r : read)
        if (r.part.whole)
            t = r.tuning;
    for (const auto& r : read)
        if (const int s = bake.slotIndex (r.part.nowEntry); ! r.part.whole && s >= 0)
        {
            t.articulations[(std::size_t) s] = r.tuning.articulations[(std::size_t) s];
            t.cymbal.rehitWeight[(std::size_t) s] = r.tuning.cymbal.rehitWeight[(std::size_t) s];
        }
    return t;
}
#endif

SessionState capture (const CymbalInstrument& instrument, const NoteMap& noteMap)
{
    SessionState s;
    s.preset = instrument.presetIndex();
    s.midiChannel = noteMap.midiChannel();
    s.pedalCc = noteMap.pedalCc();
    s.chokeCc = noteMap.chokeCc();
    for (int k = 0; k < kNumPresets; ++k)
        for (int i = 0; i < kNumSlots; ++i)
            s.notes[(std::size_t) noteSet (k)][(std::size_t) i] = noteMap.slotNote (k, i);
    for (int k = 0; k < kNumPresets; ++k)
        for (int i = 0; i < kNumSlots; ++i)
            s.sticks[(std::size_t) k][(std::size_t) i] = noteMap.slotStick (k, i);
    for (int k = 0; k < kNumPresets; ++k)
        s.chainOn[(std::size_t) k] = instrument.presetHasChain (k) && instrument.chainOn (k);
    for (int k = 0; k < kNumPresets; ++k)
        for (int r = 0; r < CymbalInstrument::kMaxJingleRings; ++r)
            s.jinglesOn[(std::size_t) k][(std::size_t) r] = r < jingleRingCount (k) && instrument.presetHasJingles (k) && instrument.jinglesOn (k, r);
    for (int k = 0; k < kNumPresets; ++k)
        s.velocityMaps[(std::size_t) k] = instrument.velocityMap (k);
#if CYMBALIS_TUNING
    for (int k = 0; k < kNumPresets; ++k)
        for (int p = 0; p < partCount (k); ++p)
            if (instrument.library().preset (k).parts[(std::size_t) p].bake != nullptr)
                s.tuning[(std::size_t) k][(std::size_t) p] = instrument.tuning (k, p);
#endif
    return s;
}

void apply (const SessionState& s, CymbalInstrument& instrument, NoteMap& noteMap)
{
    noteMap.setMidiChannel (s.midiChannel);
    noteMap.setPedalCc (s.pedalCc);
    noteMap.setChokeCc (s.chokeCc);
    for (int i = 0; i < kNumSlots; ++i)
        noteMap.setSlotNote (0, i, s.notes[(std::size_t) noteSet (0)][(std::size_t) i]);
    // A preset with notes of its own: its rows' notes.
    for (int k = 0; k < kNumPresets; ++k)
        if (kPresets[(std::size_t) k].ownNotes)
            for (int i = 0; i < kNumSlots; ++i)
                noteMap.setSlotNote (k, i, s.notes[(std::size_t) noteSet (k)][(std::size_t) i]);
    for (int k = 0; k < kNumPresets; ++k)
        for (int i = 0; i < kNumSlots; ++i)
            if (hasStickChoice (k, i))
                noteMap.setSlotStick (k, i, s.sticks[(std::size_t) k][(std::size_t) i] == Stick::tip ? Stick::tip : Stick::shoulder);
    for (int k = 0; k < kNumPresets; ++k)
        if (instrument.presetHasChain (k))
            instrument.setChainOn (k, s.chainOn[(std::size_t) k]);
    for (int k = 0; k < kNumPresets; ++k)
        if (instrument.presetHasJingles (k))
            for (int r = 0; r < jingleRingCount (k) && r < CymbalInstrument::kMaxJingleRings; ++r)
                instrument.setJinglesOn (k, r, s.jinglesOn[(std::size_t) k][(std::size_t) r]);
    for (int k = 0; k < kNumPresets; ++k)
        instrument.setVelocityMap (k, s.velocityMaps[(std::size_t) k]);
    instrument.setPreset (s.preset >= 0 && s.preset < kNumPresets ? s.preset : 0);
#if CYMBALIS_TUNING
    // Every preset (each part) goes back to its bake's values, or takes the state's tuning if it has one.
    for (int k = 0; k < kNumPresets; ++k)
        for (int p = 0; p < partCount (k); ++p)
            if (const auto& bake = instrument.library().preset (k).parts[(std::size_t) p].bake)
            {
                const auto& t = s.tuning[(std::size_t) k][(std::size_t) p];
                instrument.setTuning (k, p, t ? *t : bake->tuning);
            }
#endif
}

SessionAttributes toAttributes (const SessionState& s)
{
    SessionAttributes a;
    a.push_back ({ "preset", kPresets[(std::size_t) s.preset].id });
    a.push_back ({ "midiChannel", std::to_string (s.midiChannel) });
    a.push_back ({ "pedalCc", std::to_string (s.pedalCc) });
    if (s.chokeCc != kDefaultChokeCc) // only when changed, so a session that never changed it is as before
        a.push_back ({ "chokeCc", std::to_string (s.chokeCc) });
    for (int i = 0; i < kNumSlots; ++i)
        a.push_back ({ noteKey (0, i), std::to_string (s.notes[(std::size_t) noteSet (0)][(std::size_t) i]) });
    for (int k = 0; k < kNumPresets; ++k)
        if (kPresets[(std::size_t) k].ownNotes)
            for (int i = 0; i < kNumSlots; ++i)
                if (rowPlays (k, i))
                    a.push_back ({ noteKey (k, i), std::to_string (s.notes[(std::size_t) noteSet (k)][(std::size_t) i]) });
    for (int k = 0; k < kNumPresets; ++k) // every preset's, whatever preset plays
        for (int i = 0; i < kNumSlots; ++i)
            if (hasStickChoice (k, i))
                a.push_back ({ stickKey (k, i), stickName (s.sticks[(std::size_t) k][(std::size_t) i]) });
    for (int k = 0; k < kNumPresets; ++k) // the sizzle chain's switch, per preset that has one: only when on
        if (s.chainOn[(std::size_t) k])
            a.push_back ({ std::string ("chain_") + kPresets[(std::size_t) k].id, "1" });
    for (int k = 0; k < kNumPresets; ++k) // each jingle ring's switch, per preset that has one: only when on
        for (int r = 0; r < CymbalInstrument::kMaxJingleRings; ++r)
            if (s.jinglesOn[(std::size_t) k][(std::size_t) r])
                a.push_back ({ jingleKey (k, r), "1" });
    for (int k = 0; k < kNumPresets; ++k) // the VELOCITY MAP, per preset: only when it isn't standard
        if (! s.velocityMaps[(std::size_t) k].isStandard())
            a.push_back ({ std::string ("velmap_") + kPresets[(std::size_t) k].id, velocitymap::toText (s.velocityMaps[(std::size_t) k]) });
    return a;
}

SessionState fromAttributes (const SessionAttributes& attributes)
{
    const Reader r (attributes);
    SessionState s;
    s.midiChannel = r.number ("midiChannel", kDefaultMidiChannel);
    s.pedalCc = r.number ("pedalCc", kDefaultPedalCc);
    s.chokeCc = r.number ("chokeCc", kDefaultChokeCc);
    for (int i = 0; i < kNumSlots; ++i)
        s.notes[(std::size_t) noteSet (0)][(std::size_t) i] = r.number (noteKey (0, i), defaultNote (0, i));
    // A preset with notes of its own: its rows' notes, its defaults where the session has none.
    for (int k = 0; k < kNumPresets; ++k)
        if (kPresets[(std::size_t) k].ownNotes)
            for (int i = 0; i < kNumSlots; ++i)
                s.notes[(std::size_t) noteSet (k)][(std::size_t) i]
                    = Reader::number (r.presetValue (k, noteKey (k, i), std::to_string (defaultNote (k, i))));
    for (int k = 0; k < kNumPresets; ++k)
        for (int i = 0; i < kNumSlots; ++i)
        {
            const auto& slot = kPresets[(std::size_t) k].slots[(std::size_t) i];
            if (! hasStickChoice (k, i))
            {
                s.sticks[(std::size_t) k][(std::size_t) i] = slot.defaultStick;
                continue;
            }
            const auto stick = r.presetValue (k, stickKey (k, i), stickName (slot.defaultStick));
            s.sticks[(std::size_t) k][(std::size_t) i] = stick == "TIP" ? Stick::tip : Stick::shoulder;
        }
    for (int k = 0; k < kNumPresets; ++k) // none in the session: off
        s.chainOn[(std::size_t) k] = r.number (std::string ("chain_") + kPresets[(std::size_t) k].id, 0) != 0;
    for (int k = 0; k < kNumPresets; ++k) // none in the session: off
        for (int ring = 0; ring < CymbalInstrument::kMaxJingleRings; ++ring)
            s.jinglesOn[(std::size_t) k][(std::size_t) ring] = ring < jingleRingCount (k) && r.number (jingleKey (k, ring), 0) != 0;
    for (int k = 0; k < kNumPresets; ++k) // none in the session: standard
        s.velocityMaps[(std::size_t) k] = velocitymap::fromText (r.text (std::string ("velmap_") + kPresets[(std::size_t) k].id, ""));
    // A preset id the plugin does not know (DARK CRASH 18", id konstan, removed on 2026-12-05) and no
    // former preset maps: the first preset. Its sticks, chain switch and tuning in the session belong to
    // no preset here and are passed over; the shared notes are kept.
    auto id = r.text ("preset", kPresets[0].id);
    for (const auto& f : kFormerPresets)
        if (id == f.id)
            id = f.now;
    s.preset = 0;
    for (int k = 0; k < kNumPresets; ++k)
        if (id == kPresets[(std::size_t) k].id)
            s.preset = k;
    return s;
}

} // namespace cymbalis::session
