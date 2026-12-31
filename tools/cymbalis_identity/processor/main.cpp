// CymbalisProcessorIdentity (tools/cymbalis_identity/processor; run.sh there builds and runs it): Cymbalis's
// processor (CymbalisProcessor: the plugin's audio path, what its editor reads, its saved session) through
// scripted sessions, in memory. run.sh builds this file twice, into REF's tree (default origin/main) and into
// the working tree, runs both and compares what they print: for every case at every rate and block size, a
// hash of every output sample's bits, a hash of what the editor reads after each block (hit events, pedal
// openness, chain envelope, chosen preset, MIDI learn, and with the TUNING page its meters and onset peaks),
// and a hash of the session getStateInformation then saves (each tuning file's save time masked). Nothing is
// written; no audio leaves memory.
//
//   CymbalisProcessorIdentity save
//       sessions this build saves, one per line (name, then the bytes in hex), for both builds to load
//   CymbalisProcessorIdentity presets
//       this build's preset ids, on one line, comma-separated
//   CymbalisProcessorIdentity run [--full] [--rate SR]... [--block N]... [--case PREFIX]... [--presets IDS] < SESSIONS
//       every case; the sessions read from standard input (REF's, from save) load in the session cases.
//       --presets (REF's, from presets): only those presets' rows cases and onset peaks, and the saved
//       session without what it holds for the others, so that a preset the working tree adds is left out of
//       the comparison
//
// The processor is driven as a host drives it (prepareToPlay, processBlock with MIDI, parameters set
// between blocks, getStateInformation, setStateInformation), with one difference: its loader thread is
// stopped once constructed and its loaderTick() called before every block, so that both builds take a new
// cymbal at the same block. That needs two of its private members (loader, loaderTick): this file includes
// PluginProcessor.h with private made public, after every other header it needs.
//
// The rates and block sizes: 44.1 and 96 kHz, blocks of 1, 37, 64, 128 and 4096 samples (--full: all of
// them; else the reduced set, kReduced); with the TUNING page (CYMBALIS_TUNING) also the tuning cases.

#include <juce_audio_processors/juce_audio_processors.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cwctype>
#include <functional>
#include <iostream>
#include <memory>
#include <mutex>
#include <optional>
#include <stdexcept>
#include <string>
#include <thread>
#include <utility>
#include <vector>

// The driver reaches the processor's loader (to stop its thread and tick it before every block): private
// is public for the processor's header only, after every other header.
#if defined(__clang__)
 #pragma clang diagnostic push
 #pragma clang diagnostic ignored "-Wkeyword-macro"
#endif
#define private public
#include "PluginProcessor.h"
#undef private
#if defined(__clang__)
 #pragma clang diagnostic pop
#endif

// The pedal's closed CC value, for pedalCcValue below: SlotTable.h's where the tree has one, else this fallback (0).
namespace cymbalis
{
namespace identity_fallback
{
constexpr int kPedalClosedCc = 0;
}
using namespace identity_fallback; // a qualified cymbalis::kPedalClosedCc finds SlotTable.h's first, where there is one
} // namespace cymbalis

namespace
{
using cymbalis::Stick;

constexpr double kRates[] = { 44100.0, 96000.0 };
constexpr int kBlocks[] = { 1, 37, 64, 128, 4096 };
// The reduced set (every pull request): every case at these.
constexpr std::pair<double, int> kReduced[] = { { 44100.0, 37 }, { 44100.0, 4096 }, { 96000.0, 128 } };

// The presets the cases play, looked up by id in the tree's own table (REF's and the working tree's: their order may
// differ, as when 20" HEAVY EARTH RIDE joined the 20" rides, 2026-12-22, moving every preset from 22" SWISH on).
constexpr int presetById (const char* id)
{
    for (int k = 0; k < cymbalis::kNumPresets; ++k)
    {
        const char* a = cymbalis::kPresets[(size_t) k].id;
        const char* b = id;
        while (*a != 0 && *a == *b)
            ++a, ++b;
        if (*a == *b)
            return k;
    }
    return -1;
}
constexpr int kNova = presetById ("nova_ride"), kStine = presetById ("stine_flat_ride"), kHammered = presetById ("hammered_thin_ride"),
              kSwish = presetById ("swish"), kRaven = presetById ("raven"),
              kHiHat = presetById ("medium_thin_hihats_14"); // the hi-hat cases (14" HI HATS until 2026-12-30, removed)
constexpr int kBell = 0, kBow = 1, kEdge = 2;

// The presets compared (run --presets): all of them unless given.
std::array<bool, cymbalis::kNumPresets> compared = [] { std::array<bool, cymbalis::kNumPresets> a {}; a.fill (true); return a; }();

// copyXmlToBinary and getXmlFromBinary (protected statics of AudioProcessor), for the session edits.
struct XmlBinary : juce::AudioProcessor
{
    using juce::AudioProcessor::copyXmlToBinary;
    using juce::AudioProcessor::getXmlFromBinary;
};

struct Hash
{
    std::uint64_t h = 0xcbf29ce484222325ULL;
    void bytes (const void* p, std::size_t n)
    {
        const auto* b = static_cast<const unsigned char*> (p);
        for (std::size_t i = 0; i < n; ++i)
        {
            h ^= b[i];
            h *= 0x100000001b3ULL;
        }
    }
    void f (float x)
    {
        std::uint32_t u;
        std::memcpy (&u, &x, sizeof u);
        bytes (&u, sizeof u);
    }
    void i (int x) { bytes (&x, sizeof x); }
    void s (const juce::String& t) { bytes (t.toRawUTF8(), t.getNumBytesAsUTF8()); }
};

std::string hex (std::uint64_t v)
{
    char b[17];
    std::snprintf (b, sizeof b, "%016llx", (unsigned long long) v);
    return b;
}

// A saved session's bytes with each tuning file's save time ("date", the clock when getStateInformation ran:
// TuningFields.cpp) overwritten by '#', the same length: two programs saving the same session at different
// moments differ there only.
std::string withoutDates (const juce::MemoryBlock& state)
{
    std::string out (static_cast<const char*> (state.getData()), state.getSize());
    const std::string key = "&quot;date&quot;: &quot;", end = "&quot;";
    for (auto at = out.find (key); at != std::string::npos; at = out.find (key, at))
    {
        at += key.size();
        const auto stop = out.find (end, at);
        if (stop == std::string::npos)
            break;
        std::fill (out.begin() + (std::ptrdiff_t) at, out.begin() + (std::ptrdiff_t) stop, '#');
        at = stop;
    }
    return out;
}

// A saved session without what it holds for the presets left out of the comparison (run --presets: those REF
// does not have): their stick choices, their own notes and their sizzle chain switch (the Session element's
// attributes, named as cymbalis::session names them) and their Tuning elements. They are cut out of the saved
// bytes, which copyXmlToBinary writes on one line (each attribute as ` name="value"`, a value's quotes and '>'
// escaped; elements with nothing between them; a text's '<' escaped), so all the rest stays as saved, byte for
// byte. The XML is not written again: that would not give the saved bytes (the parser reads a tuning file's
// CR LF line ends as LF). With nothing to cut, or a cut session that does not parse, the session is as saved.
juce::MemoryBlock comparedSession (const juce::MemoryBlock& state)
{
    std::vector<std::string> ids, names;
    for (int k = 0; k < cymbalis::kNumPresets; ++k)
    {
        if (compared[(std::size_t) k])
            continue;
        const auto& info = cymbalis::kPresets[(std::size_t) k];
        ids.emplace_back (info.id);
        names.push_back (std::string ("chain_") + info.id);
        for (int i = 0; i < cymbalis::kNumSlots; ++i)
        {
            if (k != 0) // preset 0's stick keys are the shared ones
                names.push_back (cymbalis::session::stickKey (k, i));
            if (info.ownNotes) // else the shared note keys
                names.push_back (cymbalis::session::noteKey (k, i));
        }
    }
    if (ids.empty() || state.getSize() < 9)
        return state;
    // The XML text: after the magic number and the length, before the closing 0.
    std::string text (static_cast<const char*> (state.getData()) + 8, state.getSize() - 9);
    constexpr auto npos = std::string::npos;
    bool cut = false;
    if (const auto session = text.find ("<Session "); session != npos)
        for (const auto& n : names)
        {
            const auto tagEnd = text.find ('>', session);
            const auto key = " " + n + "=\"";
            const auto at = text.find (key, session);
            if (at == npos || tagEnd == npos || at > tagEnd)
                continue;
            const auto close = text.find ('"', at + key.size());
            if (close == npos || close > tagEnd)
                continue;
            text.erase (at, close + 1 - at);
            cut = true;
        }
    for (const auto& id : ids)
    {
        const auto open = "<Tuning preset=\"" + id + "\"";
        for (auto at = text.find (open); at != npos; at = text.find (open, at))
        {
            const auto next = at + open.size() < text.size() ? text[at + open.size()] : '\0';
            const auto gt = text.find ('>', at);
            if ((next != ' ' && next != '>' && next != '/') || gt == npos)
            {
                at += open.size();
                continue;
            }
            const auto closeTag = text[gt - 1] == '/' ? gt : text.find ("</Tuning>", gt);
            if (closeTag == npos)
                break;
            text.erase (at, (text[gt - 1] == '/' ? gt + 1 : closeTag + 9) - at);
            cut = true;
        }
    }
    if (! cut)
        return state;
    juce::MemoryBlock out (state.getData(), 4); // the magic number
    const auto length = juce::ByteOrder::swapIfBigEndian ((juce::uint32) text.size());
    out.append (&length, sizeof length);
    out.append (text.data(), text.size());
    out.append ("", 1);
    if (XmlBinary::getXmlFromBinary (out.getData(), (int) out.getSize()) == nullptr)
        return state;
    return out;
}

// One scripted session: a new processor, its events, rendered block by block at one rate and block size.
class Script
{
public:
    Script (double sampleRate, int blockSize) : rate (sampleRate), block (blockSize)
    {
        p = std::make_unique<CymbalisProcessor>();
        // Its loader: stopped (before the first prepareToPlay it has nothing to build); ticked below instead.
        reinterpret_cast<juce::Thread*> (p->loader.get())->stopThread (2000);
        buffer.setSize (2, block);
    }

    CymbalisProcessor& proc() { return *p; }
    std::int64_t at (double seconds) const { return (std::int64_t) std::llround (seconds * rate); }
    void prepare() { p->prepareToPlay (rate, block); }

    // Events at a time in seconds: MIDI into the block that holds it, at its sample; a call (the editor, the
    // host, the session) before that block.
    void midi (double t, const juce::MidiMessage& m) { events.push_back ({ at (t), m, {} }); }
    void note (double t, int channel, int note, int velocity) { midi (t, juce::MidiMessage (0x90 | (channel - 1), note, velocity)); }
    void note (double t, int note, int velocity) { this->note (t, p->midiChannel(), note, velocity); }
    void cc (double t, int channel, int controller, int value) { midi (t, juce::MidiMessage (0xb0 | (channel - 1), controller, value)); }
    void call (double t, std::function<void (CymbalisProcessor&)> f) { events.push_back ({ at (t), {}, std::move (f) }); }
    // A parameter as the host sets it (its plain value), before the block.
    void param (double t, const char* id, float value)
    {
        call (t, [id, value] (CymbalisProcessor& q) {
            auto* prm = q.parameters().getParameter (id);
            prm->setValueNotifyingHost (prm->convertTo0to1 (value));
        });
    }

    // Renders whole blocks until `seconds`.
    void run (double seconds)
    {
        std::stable_sort (events.begin() + (std::ptrdiff_t) next, events.end(),
                          [] (const Event& a, const Event& b) { return a.at < b.at; });
        const auto end = at (seconds);
        while (now < end)
        {
            const std::int64_t blockEnd = now + block;
            // The calls due in this block, then the loader, then the block with its MIDI.
            juce::MidiBuffer midiBuffer;
            for (; next < events.size() && events[next].at < blockEnd; ++next)
            {
                auto& e = events[next];
                if (e.fn)
                    e.fn (*p);
                else
                    midiBuffer.addEvent (e.message, (int) std::max<std::int64_t> (0, e.at - now));
            }
            p->loaderTick();
            // What the host hands over: a fixed pattern (a host may hand over anything).
            for (int c = 0; c < 2; ++c)
            {
                auto* d = buffer.getWritePointer (c);
                for (int i = 0; i < block; ++i)
                    d[i] = (float) ((((now + i) * 7919 + c * 104729) % 2001) - 1000) * 1.0e-6f;
            }
            p->processBlock (buffer, midiBuffer);
            for (int c = 0; c < 2; ++c)
            {
                const auto* d = buffer.getReadPointer (c);
                for (int i = 0; i < block; ++i)
                {
                    audio.f (d[i]);
                    peak = std::max (peak, std::abs (d[i]));
                }
            }
            readEditor();
            now = blockEnd;
        }
    }

    // The case's line: the hashes of its output, of what the editor read and of the session it saves.
    std::string result()
    {
#if CYMBALIS_TUNING
        for (int k = 0; k < cymbalis::kNumPresets; ++k)
            for (int e = 0; e < cymbalis::kMaxArticulations && compared[(std::size_t) k]; ++e)
            {
                std::array<float, cymbalis::kExcitationBands> peaks {};
                const bool set = p->onsetPeaks (k, e, peaks);
                ui.i (set ? 1 : 0);
                if (set)
                    for (float x : peaks)
                        ui.f (x);
            }
#endif
        ui.s (p->presetError());
        ui.s (p->presetName());
        juce::MemoryBlock state;
        p->getStateInformation (state);
        const auto saved = withoutDates (comparedSession (state));
        Hash session;
        session.bytes (saved.data(), saved.size());
        char b[64];
        std::snprintf (b, sizeof b, "%lld samples, peak %.4f", (long long) now, (double) peak);
        return "audio " + hex (audio.h) + "  editor " + hex (ui.h) + "  session " + hex (session.h) + " (" + std::to_string (saved.size())
               + " bytes)  " + b;
    }

private:
    struct Event
    {
        std::int64_t at;
        juce::MidiMessage message;
        std::function<void (CymbalisProcessor&)> fn;
    };

    // After every block: what the editor reads (the hit display's events, the hats and pedal, the chain's
    // drawing, the preset, MIDI learn; the TUNING page's meters).
    void readEditor()
    {
        CymbalisProcessor::HitEvent e;
        while (p->popHit (e))
        {
            ui.i (e.slot);
            ui.i (e.stick);
            ui.i (e.rim ? 1 : 0);
            ui.f (e.position);
            ui.f (e.velocity);
        }
        ui.f (p->pedalOpenness());
        ui.f (p->chainEnvelope());
        // The chosen preset by its id, not its place in the list (since 2026-12-19: 15" RAVEN HIHATS, added after
        // 14" HI HATS, moved every preset after it one place down, so the same preset has another index at REF).
        const int chosen = p->presetIndex();
        ui.s (chosen >= 0 && chosen < cymbalis::kNumPresets ? juce::String (cymbalis::kPresets[(std::size_t) chosen].id) : juce::String (chosen));
        ui.i (p->midiLearnSlot());
#if CYMBALIS_TUNING
        const auto m = p->readMeters();
        ui.f (m.outPeak);
        ui.f (m.outRms);
        ui.i (m.clip ? 1 : 0);
        ui.i (m.hitRow);
        ui.i (m.hitEntry);
        ui.f (m.hitVelocity);
        ui.f (m.hitPeak);
        ui.f (m.hitRms);
        ui.i (m.hitComplete ? 1 : 0);
#endif
    }

    double rate;
    int block;
    std::unique_ptr<CymbalisProcessor> p;
    juce::AudioBuffer<float> buffer;
    std::vector<Event> events;
    std::size_t next = 0;
    std::int64_t now = 0;
    Hash audio, ui;
    float peak = 0.0f;
};

// ---- the cases

// Every row of a preset with TIP and SHOULDER at four velocities, the blend knobs moving.
void rows (Script& s, int preset)
{
    auto& p = s.proc();
    p.setPreset (preset);
    for (int i = 0; i < cymbalis::kNumSlots; ++i) // every row that plays a note (the hi-hat's BELL2 and BOW2 have none)
        if (cymbalis::rowPlays (preset, i) && p.slotNote (preset, i) < 0)
            p.setSlotNote (preset, i, 70 + i);
    s.prepare();
    double t = 0.03;
    int knob = 0;
    for (int i = 0; i < cymbalis::kNumSlots; ++i)
        for (const auto stick : { Stick::tip, Stick::shoulder })
        {
            if (p.slotNote (preset, i) < 0) // a row the preset doesn't have, without a note
                continue;
            s.call (t, [preset, i, stick] (CymbalisProcessor& q) { q.setSlotStick (preset, i, stick); });
            for (const int v : { 127, 96, 50, 8 })
            {
                s.note (t, p.slotNote (preset, i), v);
                t += 0.07;
            }
            ++knob;
            s.param (t, CymbalisProcessor::paramBlend1, (float) (knob % 5) / 4.0f);
            s.param (t + 0.035, CymbalisProcessor::paramBlend2, (float) ((knob * 3) % 7) / 6.0f);
        }
    s.run (t + 0.4);
}

// Velocity Sensitivity at 100, 50 and 0 %, soft to hard strikes; the Volume and Pan knobs moving and still.
void velocity (Script& s)
{
    s.proc().setPreset (kNova);
    s.prepare();
    double t = 0.02;
    for (const float sens : { 1.0f, 0.5f, 0.0f })
    {
        s.param (t, CymbalisProcessor::paramVelocitySensitivity, sens);
        for (const int v : { 1, 30, 64, 100, 127 })
        {
            s.note (t, 62, v);
            s.note (t + 0.06, 60, v);
            t += 0.13;
        }
    }
    s.param (0.5, CymbalisProcessor::paramVolumeDb, -6.0f);
    s.param (1.2, CymbalisProcessor::paramPan, -0.3f);
    s.param (1.6, CymbalisProcessor::paramVolumeDb, 3.0f);
    s.param (1.9, CymbalisProcessor::paramPan, 0.55f);
    s.run (t + 0.5);
}

// The hi-hat pedal's CC value for an opening given as 0 closed .. 127 open: as sent to a tree whose pedal reads 127
// as closed (kPedalClosedCc, SlotTable.h, since 2026-12-28) mirrored, so the two trees play the same pedal and must
// give the same bits; a tree without kPedalClosedCc (closed at 0) finds the fallback's 0 (above) and takes it as it is.
constexpr int pedalCcValue (int closedAt0) { return cymbalis::kPedalClosedCc == 127 ? 127 - closedAt0 : closedAt0; }

// 14" HI HATS: the pedal CC moving with strikes, FOOT, SPLASH, the pedal from another channel, another CC
// ignored, then another pedal CC.
void hihatPedal (Script& s)
{
    s.proc().setPreset (kHiHat);
    s.prepare();
    const int ch = s.proc().midiChannel();
    for (int k = 0; k <= 50; ++k) // opening over 0.5 s, strikes on the way
        s.cc (0.05 + 0.01 * k, ch, 1, (k * 127) / 50);
    s.note (0.1, 42, 100);
    s.note (0.3, 46, 110);
    s.note (0.45, 53, 90);
    s.note (0.62, 42, 127);
    for (int k = 0; k <= 4; ++k) // FOOT: closed within 20 ms
        s.cc (0.9 + 0.005 * k, ch, 1, 127 - (k * 127) / 4);
    s.note (1.1, 46, 80);
    s.cc (1.3, ch, 1, 127);
    for (int k = 0; k <= 4; ++k) // SPLASH: a FOOT, then open again within 80 ms
        s.cc (1.5 + 0.004 * k, ch, 1, 127 - (k * 127) / 4);
    for (int k = 1; k <= 6; ++k)
        s.cc (1.52 + 0.01 * k, ch, 1, (k * 100) / 6);
    s.note (1.8, 42, 70);
    for (int k = 0; k <= 20; ++k) // the pedal from channel 1
        s.cc (2.1 + 0.015 * k, 1, 1, 100 - (k * 100) / 20);
    s.note (2.5, 42, 100);
    s.cc (2.6, ch, 7, 127); // not the pedal
    s.call (2.8, [] (CymbalisProcessor& q) { q.setPedalCc (4); });
    for (int k = 0; k <= 10; ++k)
    {
        s.cc (2.85 + 0.02 * k, 3, 4, pedalCcValue ((k * 127) / 10));
        s.cc (2.86 + 0.02 * k, ch, 1, 0); // the old pedal CC: ignored now
    }
    s.note (3.0, 46, 120);
    s.note (3.2, 53, 60);
    s.run (3.8);
}

// Preset switches while the cymbal rings, during the 30 ms fade, twice in one block, to the hi-hat with the
// pedal held, and back.
void presetSwitch (Script& s)
{
    s.proc().setPreset (kNova);
    s.prepare();
    s.note (0.02, 62, 120);
    s.note (0.25, 64, 127);
    s.call (0.4, [] (CymbalisProcessor& q) { q.setPreset (kSwish); });
    s.note (0.402, 62, 110); // the new cymbal, the old one fading
    s.call (0.405, [] (CymbalisProcessor& q) { q.setPreset (kHiHat); }); // waits for the fade
    s.cc (0.41, 16, 1, 90);
    s.note (0.5, 42, 100);
    s.note (0.55, 46, 120);
    s.call (0.7, [] (CymbalisProcessor& q) {
        q.setPreset (kRaven);
        q.setPreset (kHammered); // the last one counts (24" EXTRA PAPER-THIN RIDE until 2026-12-30: its bake changed)
    });
    s.note (0.72, 60, 127);
    s.note (0.9, 64, 100);
    s.call (1.2, [] (CymbalisProcessor& q) { q.setPreset (kNova); });
    s.note (1.25, 61, 90);
    s.run (2.0);
}

// The sizzle chain on, off and on while ringing, another preset's switch while this one plays, a switch to
// a preset with its chain on, and off there.
void chain (Script& s)
{
    s.proc().setPreset (kNova);
    s.proc().setChainOn (kNova, true);
    s.prepare();
    for (int k = 0; k < 12; ++k)
        s.note (0.02 + 0.2 * k, k % 3 == 2 ? 64 : 62, 70 + 5 * k);
    s.call (0.5, [] (CymbalisProcessor& q) { q.setChainOn (kNova, false); });
    s.call (0.8, [] (CymbalisProcessor& q) { q.setChainOn (kNova, true); });
    s.call (1.0, [] (CymbalisProcessor& q) { q.setChainOn (kStine, true); });
    s.call (1.3, [] (CymbalisProcessor& q) { q.setPreset (kStine); });
    s.call (1.9, [] (CymbalisProcessor& q) { q.setChainOn (kStine, false); });
    s.call (2.1, [] (CymbalisProcessor& q) { q.setChainOn (kStine, true); });
    s.run (2.8);
}

// MIDI learn: a note on another channel passes over it, the next on the selected channel is learnt (and
// plays), a cancelled learn, a learn on the hi-hat's own notes.
void midiLearn (Script& s)
{
    s.proc().setPreset (kNova);
    s.prepare();
    s.call (0.05, [] (CymbalisProcessor& q) { q.startMidiLearn (kBow); });
    s.note (0.1, 3, 70, 100);
    s.note (0.15, 16, 70, 100);
    s.note (0.4, 70, 120);
    s.note (0.6, 62, 120); // BOW's old note: nothing
    s.call (0.8, [] (CymbalisProcessor& q) { q.startMidiLearn (kEdge); });
    s.call (0.85, [] (CymbalisProcessor& q) { q.cancelMidiLearn(); });
    s.note (0.9, 72, 100);
    s.call (1.0, [] (CymbalisProcessor& q) { q.setPreset (kHiHat); });
    s.call (1.2, [] (CymbalisProcessor& q) { q.startMidiLearn (3); });
    s.note (1.3, 75, 90);
    s.note (1.6, 75, 120);
    s.run (2.2);
}

// One note on two rows, then on three.
void sharedNote (Script& s)
{
    s.proc().setPreset (kHammered);
    s.proc().setSlotNote (kBell, 62);
    s.prepare();
    s.note (0.05, 62, 110);
    s.note (0.4, 62, 60);
    s.call (0.6, [] (CymbalisProcessor& q) { q.setSlotNote (kEdge, 62); });
    s.note (0.7, 62, 127);
    s.run (1.4);
}

// Notes on other channels pass; the channel changed; what else MIDI sends passes (velocity 0, note-off,
// short messages, sysex, aftertouch, pitch bend).
void channels (Script& s)
{
    s.proc().setPreset (kRaven);
    s.prepare();
    s.note (0.05, 1, 62, 100);
    s.note (0.1, 15, 62, 100);
    s.note (0.15, 16, 62, 100);
    s.call (0.4, [] (CymbalisProcessor& q) { q.setMidiChannel (1); });
    s.note (0.45, 16, 60, 100);
    s.note (0.5, 1, 60, 100);
    s.note (0.6, 1, 64, 0); // velocity 0: a note-off
    s.midi (0.65, juce::MidiMessage::noteOff (1, 60, (juce::uint8) 64));
    s.midi (0.7, juce::MidiMessage::programChange (1, 5));
    const juce::uint8 sysex[] = { 0x7d, 0x10, 0x20, 0x30 };
    s.midi (0.72, juce::MidiMessage::createSysExMessage (sysex, (int) sizeof sysex));
    s.midi (0.74, juce::MidiMessage::aftertouchChange (1, 62, 90));
    s.midi (0.76, juce::MidiMessage::pitchWheel (1, 9000));
    s.midi (0.78, juce::MidiMessage (0x90, 0xbe, 0xff)); // high bits set: note 62, velocity 127
    s.note (0.9, 1, 62, 80);
    s.run (1.5);
}

// prepareToPlay again while ringing: at the same rate (the ring goes on), at another (it stops), with a
// preset switch pending, and back.
void prepareAgain (Script& s, double rate, int block)
{
    const double other = rate == 44100.0 ? 96000.0 : 44100.0;
    s.proc().setPreset (kRaven);
    s.prepare();
    s.note (0.02, 62, 120);
    s.call (0.3, [rate, block] (CymbalisProcessor& q) { q.prepareToPlay (rate, block); });
    s.note (0.45, 64, 110);
    s.call (0.7, [] (CymbalisProcessor& q) { q.setPreset (kHammered); }); // 24" EXTRA PAPER-THIN RIDE until 2026-12-30
    s.call (0.7, [other, block] (CymbalisProcessor& q) { q.prepareToPlay (other, block); });
    s.note (0.8, 62, 127);
    s.call (1.1, [rate, block] (CymbalisProcessor& q) { q.prepareToPlay (rate, block); });
    s.note (1.2, 60, 100);
    s.run (1.8);
}

#if CYMBALIS_TUNING
template <typename F>
void tune (Script& s, double t, int preset, F change)
{
    s.call (t, [preset, change] (CymbalisProcessor& q) {
        auto v = q.tuning (preset);
        change (v);
        q.setTuning (preset, v);
    });
}

// Live tuning values (level, per-band ring lengths, EDGE VOICE FROM BOW, stereo width) while ringing, and a
// preset not playing tuned, then chosen.
void tuningLive (Script& s)
{
    s.proc().setPreset (kNova);
    s.prepare();
    for (int k = 0; k < 10; ++k)
        s.note (0.02 + 0.18 * k, k % 2 == 0 ? 62 : 64, 90 + 3 * k);
    tune (s, 0.3, kNova, [] (cymbalis::Tuning& t) { t.cymbal.outputGainDb += 3.0; });
    tune (s, 0.5, kNova, [] (cymbalis::Tuning& t) { t.cymbal.ringBand[5] = 1.4; t.cymbal.ringBand[12] = 0.7; });
    tune (s, 0.7, kNova, [] (cymbalis::Tuning& t) { t.cymbal.edgeVoiceFromBow = 40.0; });
    tune (s, 0.9, kNova, [] (cymbalis::Tuning& t) { t.cymbal.stereoWidth = 70.0; t.articulations[1].levelDb -= 2.0; });
    // 20" PAPER-THIN RIDE (24" EXTRA PAPER-THIN RIDE until 2026-12-30, when its bake changed)
    tune (s, 1.1, kHammered, [] (cymbalis::Tuning& t) { t.cymbal.ringBand[3] = 1.3; t.cymbal.outputGainDb -= 1.5; });
    s.call (1.3, [] (CymbalisProcessor& q) { q.setPreset (kHammered); });
    s.note (1.35, 62, 110);
    s.run (2.4);
}

// A new ring length: the cymbal rebuilt through the loader while it rings, and back to the bake's.
void tuningRing (Script& s)
{
    s.proc().setPreset (kSwish);
    s.prepare();
    for (int k = 0; k < 8; ++k)
        s.note (0.02 + 0.25 * k, 62, 100);
    tune (s, 0.6, kSwish, [] (cymbalis::Tuning& t) { t.cymbal.ringLength = 1.3; });
    tune (s, 1.3, kSwish, [&s] (cymbalis::Tuning& t) { t.cymbal.ringLength = s.proc().presetBake (kSwish)->tuning.cymbal.ringLength; });
    s.run (2.3);
}

// DOUBLETS from 0 to above (the cymbal rebuilt with its twins), changed above 0 (live), back to 0 (rebuilt
// without).
void tuningDoublets (Script& s)
{
    s.proc().setPreset (kHammered);
    s.prepare();
    for (int k = 0; k < 9; ++k)
        s.note (0.02 + 0.22 * k, k % 2 == 0 ? 62 : 60, 105);
    const auto all = [] (double pct) {
        return [pct] (cymbalis::Tuning& t) {
            for (auto& a : t.articulations)
                a.doubletsPct = pct;
        };
    };
    tune (s, 0.5, kHammered, all (60.0));
    tune (s, 1.0, kHammered, all (85.0));
    tune (s, 1.5, kHammered, all (0.0));
    s.run (2.3);
}

// HIT VARIATION with STICK SCATTER and BRIGHTNESS SPREAD on, set before the cymbal is built, then changed.
void tuningScatter (Script& s)
{
    auto& p = s.proc();
    p.setPreset (kStine);
    auto t = p.tuning (kStine);
    t.cymbal.hitVariation = true;
    t.cymbal.hitScatterIn = 1.0;
    t.cymbal.hitBrightnessSpreadDb = 1.0;
    t.cymbal.plateThicknessMm = 1.6;
    p.setTuning (kStine, t);
    s.prepare();
    for (int k = 0; k < 12; ++k)
        s.note (0.02 + 0.14 * k, k % 3 == 0 ? 60 : 62, 80 + 4 * k);
    tune (s, 0.9, kStine, [] (cymbalis::Tuning& later) { later.cymbal.hitScatterIn = 0.5; });
    s.run (2.0);
}

// SPACED STEREO and FIXED PHASES off while ringing, and on again.
void tuningStereo (Script& s)
{
    s.proc().setPreset (kStine);
    s.prepare();
    for (int k = 0; k < 10; ++k)
        s.note (0.02 + 0.17 * k, k % 2 == 0 ? 62 : 64, 110);
    tune (s, 0.4, kStine, [] (cymbalis::Tuning& t) { t.cymbal.spacedStereo = false; });
    tune (s, 0.8, kStine, [] (cymbalis::Tuning& t) { t.cymbal.fixedPhases = false; });
    tune (s, 1.3, kStine, [] (cymbalis::Tuning& t) { t.cymbal.spacedStereo = true; t.cymbal.fixedPhases = true; });
    s.run (2.0);
}
#endif

// ---- sessions

// The settings a session saves, set as the editor and host set them.
void sessionActions (CymbalisProcessor& p)
{
    p.setPreset (kRaven);
    p.setMidiChannel (9);
    p.setPedalCc (11);
    p.setSlotNote (kNova, kEdge, 77);
    p.setSlotNote (kHiHat, kBell, 50);
    p.setSlotStick (kNova, kBell, Stick::shoulder);
    p.setSlotStick (kSwish, kBow, Stick::shoulder);
    p.setSlotStick (kHiHat, 3, Stick::tip);
    p.setChainOn (kHammered, true);
    p.setChainOn (kRaven, true);
    p.setEditorSize (1200, 800);
    auto set = [&p] (const char* id, float v) {
        auto* prm = p.parameters().getParameter (id);
        prm->setValueNotifyingHost (prm->convertTo0to1 (v));
    };
    set (CymbalisProcessor::paramVolumeDb, -4.0f);
    set (CymbalisProcessor::paramPan, 0.25f);
    set (CymbalisProcessor::paramBlend1, 0.4f);
#if CYMBALIS_TUNING
    p.setEditorPage (1);
    auto t = p.tuning (kSwish);
    t.cymbal.ringLength = 1.2;
    t.cymbal.outputGainDb -= 2.0;
    t.articulations[0].brightnessDbOct = 0.5;
    p.setTuning (kSwish, t);
#endif
}

// The sessions save writes (this build's), by name.
std::vector<std::pair<std::string, juce::MemoryBlock>> savedSessions()
{
    std::vector<std::pair<std::string, juce::MemoryBlock>> out;
    const auto save = [&out] (const std::string& name, const std::function<void (CymbalisProcessor&)>& f) {
        CymbalisProcessor p;
        reinterpret_cast<juce::Thread*> (p.loader.get())->stopThread (2000);
        f (p);
        juce::MemoryBlock m;
        p.getStateInformation (m);
        out.push_back ({ name, m });
    };
    save ("fresh", [] (CymbalisProcessor&) {});
    save ("actions", sessionActions);
    save ("chain", [] (CymbalisProcessor& p) {
        p.setChainOn (kNova, true);
        p.setChainOn (kRaven, true);
        p.setPreset (kRaven);
    });
    // 20" MEDIUM NOVA RIDE's sticks, saved under the keys it had before the others had a choice (stick_BELL).
    save ("nova_sticks", [] (CymbalisProcessor& p) {
        p.setMidiChannel (3);
        for (int i : { 0, 1, 3, 4 })
            p.setSlotStick (kNova, i, p.slotStick (kNova, i) == Stick::tip ? Stick::shoulder : Stick::tip);
    });
    // 20" THIN FLAT RIDE with its sticks changed: smoke_flat_ride (below) renames it.
    save ("stine", [] (CymbalisProcessor& p) {
        p.setPreset (kStine);
        for (int i : { 0, 1, 3, 4 })
            p.setSlotStick (kStine, i, p.slotStick (kStine, i) == Stick::tip ? Stick::shoulder : Stick::tip);
        p.setChainOn (kStine, true);
    });
#if CYMBALIS_TUNING
    save ("tuned", [] (CymbalisProcessor& p) {
        p.setPreset (kSwish);
        for (int k : { kNova, kSwish, kHiHat })
        {
            auto t = p.tuning (k);
            t.cymbal.ringLength = 1.25;
            t.cymbal.outputGainDb += 1.0;
            t.articulations[1].levelDb -= 1.5;
            p.setTuning (k, t);
        }
    });
#endif
    return out;
}

// A saved session edited into the sessions of older plugins: the former preset id (smoke_flat_ride, its
// keys with it), a removed preset (konstan, with a chain switch and a stick of its own), no Pan parameter.
juce::MemoryBlock edited (const juce::MemoryBlock& saved, const std::string& edit)
{
    if (edit.empty())
        return saved;
    std::unique_ptr<juce::XmlElement> xml (XmlBinary::getXmlFromBinary (saved.getData(), (int) saved.getSize()));
    if (xml == nullptr)
        throw std::runtime_error ("a saved session did not read back");
    auto* session = xml->getChildByName ("Session");
    if (edit == "smoke_flat_ride" && session != nullptr)
    {
        auto copy = std::make_unique<juce::XmlElement> ("Session");
        for (int i = 0; i < session->getNumAttributes(); ++i)
        {
            const auto name = session->getAttributeName (i).replace ("stine_flat_ride", "smoke_flat_ride");
            copy->setAttribute (name, session->getAttributeValue (i).replace ("stine_flat_ride", "smoke_flat_ride"));
        }
        for (auto* c : session->getChildIterator())
            copy->addChildElement (new juce::XmlElement (*c));
        xml->replaceChildElement (session, copy.release());
    }
    else if (edit == "konstan" && session != nullptr)
    {
        session->setAttribute ("preset", "konstan");
        session->setAttribute ("chain_konstan", 1);
        session->setAttribute ("stick_konstan_BOW", "SHOULDER");
        session->setAttribute ("note_konstan_BOW", 40);
    }
    else if (edit == "no_pan")
    {
        for (auto* c : xml->getChildIterator())
            if (c->hasTagName ("PARAM") && c->getStringAttribute ("id") == CymbalisProcessor::paramPan)
            {
                xml->removeChildElement (c, true);
                break;
            }
    }
    juce::MemoryBlock out;
    XmlBinary::copyXmlToBinary (*xml, out);
    return out;
}

// A session loaded into a new processor, which then plays every row of its preset on its channel.
void loadAndPlay (Script& s, const juce::MemoryBlock& data)
{
    auto& p = s.proc();
    p.setStateInformation (data.getData(), (int) data.getSize());
    s.prepare();
    const int preset = p.presetIndex();
    double t = 0.02;
    for (int i = 0; i < cymbalis::kNumSlots; ++i)
        if (p.slotNote (preset, i) >= 0)
        {
            s.note (t, p.slotNote (preset, i), 110);
            t += 0.15;
        }
    s.run (t + 0.5);
}

// ---- driver

struct Case
{
    std::string name;
    std::function<void (Script&, double, int)> play;
};

std::vector<Case> cases (const std::vector<std::pair<std::string, juce::MemoryBlock>>& refSessions)
{
    std::vector<Case> c;
    for (int k = 0; k < cymbalis::kNumPresets; ++k)
        if (compared[(std::size_t) k])
            c.push_back ({ std::string ("rows/") + cymbalis::kPresets[(size_t) k].id, [k] (Script& s, double, int) { rows (s, k); } });
    c.push_back ({ "velocity", [] (Script& s, double, int) { velocity (s); } });
    c.push_back ({ "hihat_pedal", [] (Script& s, double, int) { hihatPedal (s); } });
    c.push_back ({ "preset_switch", [] (Script& s, double, int) { presetSwitch (s); } });
    c.push_back ({ "chain", [] (Script& s, double, int) { chain (s); } });
    c.push_back ({ "midi_learn", [] (Script& s, double, int) { midiLearn (s); } });
    c.push_back ({ "shared_note", [] (Script& s, double, int) { sharedNote (s); } });
    c.push_back ({ "channels", [] (Script& s, double, int) { channels (s); } });
    c.push_back ({ "prepare_again", [] (Script& s, double r, int b) { prepareAgain (s, r, b); } });
#if CYMBALIS_TUNING
    c.push_back ({ "tuning/live", [] (Script& s, double, int) { tuningLive (s); } });
    c.push_back ({ "tuning/ring_length", [] (Script& s, double, int) { tuningRing (s); } });
    c.push_back ({ "tuning/doublets", [] (Script& s, double, int) { tuningDoublets (s); } });
    c.push_back ({ "tuning/stick_scatter", [] (Script& s, double, int) { tuningScatter (s); } });
    c.push_back ({ "tuning/stereo", [] (Script& s, double, int) { tuningStereo (s); } });
#endif
    // This build's own session: the actions, saved (the case's session hash), loaded into a new processor
    // and played.
    c.push_back ({ "session/actions", [] (Script& s, double, int) {
                      sessionActions (s.proc());
                      s.prepare();
                      s.note (0.02, 62, 100);
                      s.run (0.3);
                  } });
    c.push_back ({ "session/actions_reloaded", [] (Script& s, double, int) {
                      Script saver (44100.0, 64);
                      sessionActions (saver.proc());
                      juce::MemoryBlock m;
                      saver.proc().getStateInformation (m);
                      loadAndPlay (s, m);
                  } });
    // REF's sessions, as saved and edited.
    for (const auto& [name, data] : refSessions)
    {
        std::vector<std::string> edits { "" };
        if (name == "stine")
            edits.push_back ("smoke_flat_ride");
        if (name == "actions")
        {
            edits.push_back ("konstan");
            edits.push_back ("no_pan");
        }
        for (const auto& e : edits)
        {
            const auto d = data;
            c.push_back ({ "session/ref_" + name + (e.empty() ? "" : "+" + e), [d, e] (Script& s, double, int) { loadAndPlay (s, edited (d, e)); } });
        }
    }
    return c;
}

std::vector<std::pair<std::string, juce::MemoryBlock>> readSessions (std::istream& in)
{
    std::vector<std::pair<std::string, juce::MemoryBlock>> out;
    std::string name, text;
    while (in >> name >> text)
    {
        juce::MemoryBlock m;
        m.loadFromHexString (juce::String (text));
        out.push_back ({ name, m });
    }
    return out;
}

int usage()
{
    std::fprintf (stderr, "usage: CymbalisProcessorIdentity save\n"
                          "       CymbalisProcessorIdentity presets\n"
                          "       CymbalisProcessorIdentity run [--full] [--rate SR]... [--block N]... [--case PREFIX]... [--presets IDS] < SESSIONS\n");
    return 2;
}
} // namespace

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI gui;
    if (argc < 2)
        return usage();
    const std::string mode = argv[1];
    if (mode == "save")
    {
        for (const auto& [name, data] : savedSessions())
            std::printf ("%s %s\n", name.c_str(), juce::String::toHexString (data.getData(), (int) data.getSize(), 0).toRawUTF8());
        return 0;
    }
    if (mode == "presets")
    {
        for (int k = 0; k < cymbalis::kNumPresets; ++k)
            std::printf ("%s%s", k == 0 ? "" : ",", cymbalis::kPresets[(std::size_t) k].id);
        std::printf ("\n");
        return 0;
    }
    if (mode != "run")
        return usage();
    bool full = false;
    std::vector<double> rates;
    std::vector<int> blocks;
    std::vector<std::string> only;
    for (int i = 2; i < argc; ++i)
    {
        const std::string a = argv[i];
        if (a == "--full")
            full = true;
        else if (a == "--rate" && i + 1 < argc)
            rates.push_back (std::atof (argv[++i]));
        else if (a == "--block" && i + 1 < argc)
            blocks.push_back (std::atoi (argv[++i]));
        else if (a == "--case" && i + 1 < argc)
            only.push_back (argv[++i]);
        else if (a == "--presets" && i + 1 < argc)
        {
            const std::string ids = "," + std::string (argv[++i]) + ",";
            for (int k = 0; k < cymbalis::kNumPresets; ++k)
                compared[(std::size_t) k] = ids.find ("," + std::string (cymbalis::kPresets[(std::size_t) k].id) + ",") != std::string::npos;
        }
        else
            return usage();
    }
    std::vector<std::pair<double, int>> configs;
    if (full || ! rates.empty() || ! blocks.empty())
    {
        for (double r : kRates)
            for (int b : kBlocks)
                if ((rates.empty() || std::find (rates.begin(), rates.end(), r) != rates.end())
                    && (blocks.empty() || std::find (blocks.begin(), blocks.end(), b) != blocks.end()))
                    configs.push_back ({ r, b });
    }
    else
        configs.assign (std::begin (kReduced), std::end (kReduced));

    const auto all = cases (readSessions (std::cin));
    const auto start = std::chrono::steady_clock::now();
    int count = 0;
    for (const auto& [rate, block] : configs)
        for (const auto& c : all)
        {
            if (! only.empty() && std::none_of (only.begin(), only.end(), [&c] (const std::string& o) { return c.name.rfind (o, 0) == 0; }))
                continue;
            Script s (rate, block);
            c.play (s, rate, block);
            std::printf ("%-36s %5.1f kHz %4d  %s\n", c.name.c_str(), rate / 1000.0, block, s.result().c_str());
            std::fflush (stdout);
            ++count;
        }
    const double seconds = std::chrono::duration<double> (std::chrono::steady_clock::now() - start).count();
    std::fprintf (stderr, "%d cases (%s, %s build) in %.0f s\n", count, full ? "full set" : "reduced set",
#if CYMBALIS_TUNING
                  "TUNING",
#else
                  "lean",
#endif
                  seconds);
    return 0;
}
