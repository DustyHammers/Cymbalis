// CymbalisUiTest — clicks through the Cymbalis editor inside a real plugin host (macOS).
//
//   CymbalisUiTest PLUGIN STEPS...
//
// PLUGIN is a path to Cymbalis.vst3, "AU" for the installed Cymbalis Audio Unit, or
// "AU:CODE" for an installed Audio Unit with that plugin code. The tool hosts
// the plugin with JUCE's VST3 or AU hosting code, opens its editor in a window and posts
// real mouse events (NSEvents) to that window, so they travel through the window server
// path and the plugin wrapper exactly as a host's would. After each step it reads the
// plugin's saved state through the host API and checks the result:
//
//   edge      nothing: the EDGE note of a new instance                -> note_EDGE 64
//   sticks    nothing: the sticks of a new instance, every preset     -> BELL and BOW TIP,
//             BELL2 and BOW2 SHOULDER (CENTER and CENTER2 on 20" THIN FLAT RIDE)
//   channel   click the MIDI CHANNEL box, then channel 5 in the grid  -> midiChannel 5
//   drag      drag the BOW note box up by 40 design units             -> note_BOW 67
//   reset     click the BOW note box, then RESET DEFAULT              -> note_BOW 62
//   none      click the BELL note box, then NONE                      -> note_BELL -1
//   edgereset click the EDGE note box, NONE, then again, RESET DEFAULT -> note_EDGE 64
//   list      click the BELL2 note box, then the note row below C#3   -> note_BELL2 62
//   stick     click the BELL stick box, then SHOULDER                 -> stick_BELL SHOULDER
//   preset    click the CYMBAL box, then 20" PAPER-THIN RIDE (the third) -> preset hammered_thin_ride
//   shoulder  (after preset) click the BELL stick box, then SHOULDER  -> stick_hammered_thin_ride_BELL SHOULDER
//   swish     click the CYMBAL box, then 22" SWISH (the fifth)       -> preset swish
//   raven     click the CYMBAL box, then 22" RAVEN MEDIUM-THIN RIDE (the sixth)           -> preset raven
//   paperthin click the CYMBAL box, then 24" EXTRA PAPER-THIN RIDE (the seventh) -> preset paperthin
//   azcrash   click the CYMBAL box, then 16" THIN CRASH (the eighth)       -> preset azcrash
//   crash18   click the CYMBAL box, then 18" MEDIUM-THIN CRASH (the ninth)        -> preset crash18
//   hihat     click the CYMBAL box, then 14" HI HATS (the tenth)            -> preset hihat
//   splash10  click the CYMBAL box, then 10" SPLASH (the sixteenth)     -> preset splash_10
//   splash8   click the CYMBAL box, then 8" SPLASH (the seventeenth, the last row in view) -> preset splash_8
//   splash6   click the CYMBAL box, the wheel down over its list (seventeen rows in view), then 6" SPLASH
//             (the eighteenth, scrolled into view)                    -> preset splash_6
//   china     click the CYMBAL box, the wheel down over its list, then 18" CHINA LOW
//             (the nineteenth, scrolled into view)                    -> preset china_18_low
//   thindark  click the CYMBAL box, the wheel down over its list, then 18" THIN DARK CRASH (the twentieth, the last,
//             scrolled into view)                                     -> preset thin_dark_crash_18
//   earthride click the CYMBAL box (its list opening scrolled), the wheel up over it, then 20" HEAVY EARTH RIDE
//             (the fourth, with the other 20" rides)                  -> preset heavy_earth_ride
//   ravenhats click the CYMBAL box, the wheel up over its list (it stays at the top), then 15" RAVEN HIHATS
//             (the eleventh)                                          -> preset raven_hihats_15
//   darkhats  click the CYMBAL box, then 14" THIN DARK HI HATS (the twelfth, after 15" RAVEN HIHATS)
//                                                                     -> preset thin_dark_hihats_14
//   mediumhats click the CYMBAL box, the wheel down over its list, then 14" MEDIUM-THIN HI HATS (the twenty-first)
//                                                                     -> preset medium_thin_hihats_14
//   turkhats  click the CYMBAL box, the wheel down over its list, then 14" MEDIUM TURK HI HATS (the twenty-second, the
//             last)                                                   -> preset medium_turk_hihats_14
//   hihatplay (on 14" HI HATS) MIDI through the host into the plugin, on the session's channel and
//             pedal CC: notes 42 and 46 (its rows' defaults, BOW and EDGE), each must sound;
//             the pedal open (CC 0; CC 127 closed since 2026-12-28), 46 must ring on long after a closed one has gone; the pedal
//             closed again, FOOT must sound without a note       -> played
//   hihatpedal (on 14" HI HATS, after hihatplay) the pedal CC through the host into the plugin at 0,
//             64, 127 and 0 again, each held 1 s: the hats and the pedal drawing must show that
//             opening, (127 - CC) / 127 (their accessibility descriptions, "open 0.496")
//                                                                    -> followed
//   hihatswing (on 14" HI HATS, after hihatplay) a BOW hit with the pedal closed, then one with it
//             open: a tick after each, the hats' last frame must show the hit's wobble at 0.15 of
//             its size closed and all of it open (their accessibility description: "wobble 0.150,
//             top tilt ... of ..."), and the bottom cymbal no tilt; the pedal closed again
//                                                                    -> scaled
//   pedalchannel (on 14" HI HATS, after hihatplay) MIDI CHANNEL set to 16 in its grid, then the pedal
//             CC sent on channel 1 (as a keyboard's mod wheel), sweeping 0 -> 127 -> 0 in steps:
//             after each, the hats and the pedal drawing must show its opening, and over the
//             sweep the output must start one sound, FOOT, on the close to 127 -> followed, 1 FOOT
//   pedalcc   (on 14" HI HATS) click the PEDAL box (below BOW2, y 510), then CC 7 in its grid (y 538 to
//             938); then CC 4 (the default since 2026-12-22); then the state saved with CC 7 set again
//             through the host                                       -> pedalCc 7 saved, 4 picked,
//             7 restored, and the box shows each (its accessibility description)
//   hihatrows (on 14" HI HATS) its five rows: the notes and sticks a new instance has (BELL 53, BOW 42,
//             EDGE 46, BELL2 and BOW2 none; BELL and BOW TIP, BELL2 and BOW2 SHOULDER); BOW's stick
//             box to SHOULDER and back to TIP, BELL2's to TIP and back to SHOULDER, BELL's note box
//             to NONE and RESET DEFAULT; then BELL's note through the host must sound
//                                                                    -> as expected
//   hihatlearn (on 14" HI HATS) BELL2's note box, MIDI LEARN, note 49 through the host; BOW2's, MIDI
//             LEARN, note 51; then each note must sound (BELL2 and BOW2 on SHOULDER)
//                                                                    -> learned, both sound
//   hihatsession a 14" HI HATS session saved before the bell (no BELL, BELL2 or BOW2 notes, no hi-hat
//             sticks; BOW on note 44) reopened in a new processor -> BOW on TIP and note 44, the
//             new rows at their defaults
//   blendhidden (on a preset with neither, as the stacks; 14" HI HATS until 2026-12-19, and the run no longer selects
//             one) no slider at either Blend Position control (the middle of its travel on the knob row's
//             cross-section, blendPoint; the knobs at 787 and 1087 until 2026-12-19) -> hidden
//   blendshown  (on a preset with both: 14" HI HATS since 2026-12-19, and the rides) both Blend Position controls give
//             their values -> shown
//   blendswell  (on a splash, the CYMBAL page) no slider at Blend Position 1; Blend Position 2 (EDGE SWELL,
//             docs/TUNING.md) gives its value, a drag of 40 design units out along its travel moves its parameter
//             and the value it shows, and a double-click puts it back at 0 -> 1 hidden, 2 shown and moved
//   wheel     the scroll wheel over the two knobs, the two Blend Position controls, a note box, a stick box, the CYMBAL and
//             MIDI CHANNEL boxes                                     -> state and parameters unchanged
//   panwidth  (on the CYMBAL page) a drag up 75 design units from PAN's centre, then a double-click there
//             -> the session's width 1.50 and Pan unchanged, then no width saved (100 %)
//   arcs      (on the CYMBAL page) for each of the two knobs and the two Blend Position controls: drag it 40
//             design units (a control along its travel), double-click it, automate its parameter through the
//             host, and back to its default; and
//             the same for the VELOCITY MAP window's VELOCITY SENSITIVITY slider (the window
//             opened with its button, the slider dragged 100 design units, then closed; a knob
//             under the cymbal until 2026-12-19)                     -> each moves the parameter and
//             the value the control shows (its accessibility value), which it is drawn from
//
// The TUNING page (docs/UI_SPEC.md section 6, docs/TUNING.md); these read the editor's window
// (its accessibility elements) and the page the session saves (editorPage):
//
//   tuning       click the TUNING tab                 -> the TUNING page: the panel in the page
//                                                        area, editorPage 1
//   tuningclose  click the CYMBAL tab                 -> the CYMBAL page: no panel, the knobs
//                                                        shown, editorPage 0
//   tuningpreset (on the TUNING page) click the CYMBAL box, then 20" THIN FLAT RIDE (the second)
//                                                     -> still the TUNING page, the panel showing
//                20" THIN FLAT RIDE's values (a row that names its CENTER articulation)
//   savedpage    (on the TUNING page, after dragsize: a drag on a reopened editor does nothing)
//                the state saved; the CYMBAL tab clicked, the editor closed, the state restored
//                and the editor opened again (checked in the VST3 host only, as savedsize)
//                                                     -> the TUNING page
//   tuningresize (on the TUNING page, after dragsize: in CI the drags did nothing after it;
//                checked in the VST3 host only: in the AU host a resize made from the host's side
//                does not reach the plugin's editor, though its own resizer does) the host's
//                editor resized to 1200 x 800 and back to the size and the place it had
//                                                     -> the panel's SAVE... button the same size
//                (within 2 points: scaled with the editor it would grow by a quarter), RESET ALL
//                as far from the page area's right edge: the text keeps its size and the panel
//                fits the page area
//
// and, on the TUNING page, this one reads the saved state again:
//
//   wheeltuning  the scroll wheel over the panel's sliders and numeric boxes, down its list (the
//                wheel scrolls the list)                             -> state and parameters unchanged
//
// and these, on the TUNING page, read the tuning the saved state holds for the current preset
// (its tuning file, docs/TUNING.md):
//
//   voice        click EDGE VOICE FROM BOW's slider a quarter of the way along
//                                                                    -> edge_voice_from_bow moved
//                (to between 10 and 60 %, from the bake's 0 or 100)
//   clickweights click the first articulation's STICK CLICK bow, bell and edge weight sliders a
//                quarter of the way along                            -> the three weights moved
//                (to between 0.1 and 0.6, from the bake's 0 or 1)
//   hitvariation click HIT VARIATION's switch, then its POSITION SPREAD and VELOCITY SPREAD
//                sliders halfway along                               -> the switch flipped, the
//                spreads moved (to above 0.06 and 6 %, from 0.04 and 3 %; the slider's
//                frame holds its text box too, so halfway is about 0.6 of the range)
//   hitscatter   click HIT VARIATION's STICK SCATTER, PLATE THICKNESS and BRIGHTNESS SPREAD sliders
//                halfway along                                       -> the three moved (to above 0.6 in,
//                1.3 mm and 0.6 dB/oct, from 0, 1.00 and 0); the next savetuning also checks the file's
//                cymbal block holds the three keys at the session's values
//   spacedstereo click SPACED STEREO's switch, then click it again   -> spaced_stereo true in both the
//                preset's tuning's cymbal and effective blocks (on by default), then false in both, then true
//                again (a test, always written; docs/TUNING.md, "Spaced stereo (test)"). The session stores a
//                preset's tuning only when it differs from the bake, so run it after a step that changes a value
//   velrange     click the first "Velocity range (dB at 1.0)" slider halfway along (VELOCITY RANGE, 0 to 18 dB in 0.1 dB
//                steps; docs/TUNING.md)                              -> moved, and the session's tuning holds
//                velocity_range_db on the preset's first articulation only (written only when it isn't 0); a
//                savetuning and loadtuning after it carry it through a tuning file
//   swellamount  (on a preset whose bow articulations have EDGE SWELL's values) click the first "EDGE SWELL amount
//                (at velocity 1.0)" slider halfway along (0 to 100 % in steps of 1; docs/TUNING.md, "EDGE SWELL")
//                                                                    -> moved, on whole percents, the six swell keys
//                on that articulation (written with the amount not 0); a savetuning and loadtuning after it carry them
//                through a tuning file
//   fixedphases  click FIXED PHASES' switch, then click it again     -> fixed_phases true in both blocks
//                (on by default), then false in both, then true again (always written; after a step that
//                changes a value, as spacedstereo)
//   savetuning   click SAVE...; the save panel answers a file in a temporary folder
//                                                                    -> the file holds the current tuning
//   loadtuning   (after savetuning) click RESET ALL, then LOAD...; the open panel answers that file
//                                                                    -> the tuning is the file's again
//
// The panels are not shown: in this process they answer at once (MacEvents.h).
//
//   profile      (on 22" SWISH) click NOVA SHOULDER PROFILE, the first in the list: bow_shoulder's
//                                                                    -> bow_shoulder's band gains,
//                attack gains and attack time are Nova's bow profile (ShoulderProfiles.h)
//   ptprofile    (on 24" EXTRA PAPER-THIN RIDE) click NOVA SHOULDER PROFILE on bell_shoulder's row,
//                then on bow_shoulder's                               -> bell_shoulder's band gains,
//                attack gains and attack time are Nova's bell profile, bow_shoulder's its bow profile
//   azprofile    (on 16" THIN CRASH) the same as ptprofile                 -> as ptprofile
//   c18profile   (on 18" MEDIUM-THIN CRASH) the same as ptprofile                 -> as ptprofile
//   hhprofile    (on 14" HI HATS) the same as ptprofile, on its bell_shoulder and bow_shoulder (2026-11-29)
//                                                                    -> as ptprofile
//   noprofile    (on 20" MEDIUM NOVA RIDE) look for NOVA SHOULDER PROFILE down the list -> none
//   hihattuning  (on 14" HI HATS) the list shows the values that act on it and not the others
//                (stick click weights, position spread, EDGE VOICE FROM BOW, tau_ref)
//                                                                    -> as expected
//   hihatvalues  (on 14" HI HATS) click TIP OPEN LEVEL's slider a fifth of the way along, TIP OPEN
//                TICK's at 0.65 and RING FLOOR's a fifth along        -> the three moved
//                (TIP OPEN LEVEL to 5-50 % from 60, TIP OPEN TICK to above 6 dB from 4, RING
//                FLOOR to 5-80 % from 100)
//   hihatopen    (on 14" HI HATS) click FREE RING's switch, TIP MODES' slider halfway along and MAX
//                OPEN's a fifth of the way along                      -> the three moved
//                (FREE RING on, TIP MODES above 4 dB from 0, MAX OPEN to 75-95 % from 100)
//   hihatsplash  (on 14" HI HATS) click SPLASH WINDOW's slider a quarter of the way along and SPLASH
//                REOPEN's at 0.4                                      -> the two moved
//                (SPLASH WINDOW to 90-250 ms from 150, SPLASH REOPEN to 35-65 % from 25; the
//                click's fraction is of the whole row, the slider's track a part of it: on the
//                runner 0.25 gave 160 ms and 0.6 gave 67 %)
//   nohihatvalues (on any preset but 14" HI HATS) look for TIP OPEN LEVEL, TIP OPEN TICK, RING FLOOR,
//                FREE RING, TIP MODES, MAX OPEN, SPLASH WINDOW and SPLASH REOPEN down the list
//                                                                    -> none
//   doubletrows  count the DOUBLETS rows down the whole list (2026-12-01) -> one per articulation on
//                the presets with doublet data (20" THIN FLAT RIDE, 20" PAPER-THIN RIDE, 24" EXTRA
//                PAPER-THIN RIDE: 5 each)
//   nodoublets   (on any other preset) the same                         -> none
//   doubletset   click the first DOUBLETS slider halfway along          -> moved, and the session's
//                tuning holds DOUBLETS on that articulation only (written only above 0 or where it
//                differs from the bake)
//   doubletold   (after doubletset, savetuning, loadtuning) the saved file without DOUBLETS (a file
//                from before it): RESET ALL, then LOAD... that file   -> every DOUBLETS 0 %, and the
//                session's tuning has no doublets_pct but a 0 on the articulations whose bake value is
//                above 0 (20" THIN FLAT RIDE's bow since 2026-12-05; elsewhere none, so a build from
//                before DOUBLETS loads it)
//   chain        (on a preset with a sizzle chain: 20" THIN FLAT RIDE, 20" PAPER-THIN RIDE,
//                22" SWISH, 22" RAVEN MEDIUM-THIN RIDE, 24" EXTRA PAPER-THIN RIDE, 20" MEDIUM NOVA RIDE) click CHAIN ON in the SIZZLE CHAIN group's header,
//                at the top of the list                              -> the session's
//                chain_<preset> 1 (the switch is session state, not a tuning value)
//   chainvalues  (after chain) click SIZZLE LEVEL's slider a quarter of the way along and SWING's
//                at 0.6                                              -> the two moved
//                (SIZZLE LEVEL to -17 to -5 dB from 0, SWING to above 1.4 from 1.2); savetuning
//                and loadtuning after it check they are saved and restored in a tuning file
//   chainsession (after chainvalues) the state saved; CHAIN OFF clicked and SIZZLE LEVEL's slider
//                at 0.75; the state restored                         -> the switch on and the
//                two values as saved (both changed in between; off, the session has no
//                chain_<preset>)
//   nochain      (on a preset without one) look for CHAIN ON and SIZZLE LEVEL down the list
//                                                                    -> none
//
//   opensize  (first, on a new instance) the editor's size and the session's editorWidth and
//             editorHeight: the opening size for the primary display's user area
//             (cymbalis::ui::editorOpeningWidth: 1104 x 736, smaller on a small display, never
//             below 960 x 640; UI_SPEC section 2), and the rule itself on six display sizes
//                                                                    -> as the rule
//   dragsize  (on the CYMBAL page) the editor's bottom-right resizer pressed, dragged out (read
//             with the button down), on past the minimum and released; pressed again, dragged far
//             out and released. Every press is on the corner of the editor at its opening size, as
//             the test opened it, which a small screen still shows (the runner's 1024 x 768 at
//             960 x 640); the events go to the window, so a drag can go off it. Each size is the
//             plugin's own record (the session's editorWidth and editorHeight). The state is saved
//             before and after the drags                             -> 3:2 between the limits,
//             960x640, 1536x1024
//   savedsize (after dragsize; checked in the VST3 host only, as JUCE's AU wrapper reopens the old
//             editor while its view is still alive) the editor closed, the state from before the drags restored and the
//             editor opened again; then the same with the state from after them (1536 x 1024)
//                                                                    -> the size before, the size
//             saved (a saved size wins over the opening size)
//   nova      click the CYMBAL box, then 20" MEDIUM NOVA RIDE (the first) -> preset nova_ride
//   stine     click the CYMBAL box, then 20" THIN FLAT RIDE (the second) -> preset stine_flat_ride
//   stinerows Cymbalis's processor, compiled into this tool, on 20" THIN FLAT RIDE: every row's
//             default note (its five rows, RIM on 65) with the rows that have a choice on TIP, then on
//             SHOULDER, each from silence (the processor prepared at another rate first); each hit
//             must sound                                             -> played
//   stinerim  (on 20" THIN FLAT RIDE's CYMBAL page) its five rows (RowsColumn.cpp kRimRowTop):
//             RIM's note (a new instance's: 65, note_RIM); RIM's note box (y 362) to
//             NONE and RESET DEFAULT; a click on RIM's stick box (SHOULDER, fixed) must open nothing and save
//             no stick (the session's attributes unchanged; a change to its tunings meanwhile is
//             printed, where it differs); BOW2's stick box in its place (y 288) to TIP and back to SHOULDER;
//             then note 65 through the host must sound (the rim strike)
//                                                                    -> as expected
//   smokesession a session saved with SMOKE FLAT RIDE (preset smoke_flat_ride, a SHOULDER choice
//             on its BELL and BOW rows, note_BOW 70, a SMOKE tuning) restored in a new processor
//             compiled into this tool: it opens on 20" THIN FLAT RIDE (id stine_flat_ride) with those
//             sticks and that note, without the SMOKE tuning
//                                                  -> on 20" THIN FLAT RIDE with its sticks and note
//   darkcrashsession a session saved with DARK CRASH 18" (preset konstan, removed 2026-12-05: a
//             SHOULDER choice on its BELL and BOW rows, note_BOW 70, a DARK CRASH 18" tuning, its
//             chain_konstan switch) restored in a new processor compiled into this tool: it opens
//             on the first preset, 20" MEDIUM NOVA RIDE (id nova_ride), at its own sticks, with that
//             note (the notes the cymbals share), and saves nothing of DARK CRASH 18"'s
//                                                  -> on 20" MEDIUM NOVA RIDE with the note
//
// Exit code 0 when every step passed.
//
//   CymbalisUiTest hits
//
// runs no plugin: it times Cymbalis's own processor and editor, compiled into this tool
// (HitTiming.h): processBlock while a strike every 24 ms keeps 16 hits moving the cymbal,
// with the editor closed, open at 1536 x 1024 and idle, and open with the hits; the editor's
// paint calls and the cymbal's OpenGL frames.
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_audio_utils/juce_audio_utils.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <functional>
#include <iterator>
#include <memory>
#include <vector>

#include "HitTiming.h"
#include "PluginProcessor.h"
#include "ui/EditorSize.h"
#include "MacEvents.h"
#include "ShoulderProfiles.h"
#include "SlotTable.h"

namespace
{
// Layout constants of the editor (design units of the 1536 x 1024 artwork).
constexpr float kDesignWidth = 1536.0f, kDesignHeight = 1024.0f;

juce::String findSession (const juce::MemoryBlock& data, int depth = 0)
{
    // The state holds binary headers (zero bytes), so search the bytes, not a string.
    const char* begin = (const char*) data.getData();
    const char* end = begin + data.getSize();
    const char tag[] = "<Session ";
    const char* start = std::search (begin, end, tag, tag + sizeof (tag) - 1);
    if (start != end)
    {
        // The whole element: <Session .../>, or <Session ...> with its Tuning children.
        const char* tagEnd = std::find (start, end, '>');
        if (tagEnd == end)
            return {};
        if (tagEnd[-1] == '/')
            return juce::String::fromUTF8 (start, (int) (tagEnd + 1 - start));
        const char close[] = "</Session>";
        const char* stop = std::search (tagEnd, end, close, close + sizeof (close) - 1);
        return stop != end ? juce::String::fromUTF8 (start, (int) (stop + sizeof (close) - 1 - start)) : juce::String();
    }
    if (depth > 3)
        return {};
    // JUCE's VST3 host wraps the plugin's state in XML with base64 text (MemoryBlock encoding).
    if (auto xml = juce::AudioProcessor::getXmlFromBinary (data.getData(), (int) data.getSize()))
        for (auto* child : xml->getChildIterator())
        {
            juce::MemoryBlock inner;
            if (inner.fromBase64Encoding (child->getAllSubText().trim()))
            {
                auto s = findSession (inner, depth + 1);
                if (s.isNotEmpty())
                    return s;
            }
        }
    return {};
}

// The <Session ...> tag alone: its attributes (notes, sticks, switches), without its Tuning children.
juce::String sessionTag (const juce::String& session)
{
    return session.upToFirstOccurrenceOf (">", true, false);
}

// Where two texts first differ, with up to 160 characters either side, for the log.
juce::String firstDifference (const juce::String& a, const juce::String& b)
{
    int i = 0;
    const int n = juce::jmin (a.length(), b.length());
    while (i < n && a[i] == b[i])
        ++i;
    const int from = juce::jmax (0, i - 160);
    return "at character " + juce::String (i) + ", before: ..." + a.substring (from, i + 160) + "...\n      after:  ..."
           + b.substring (from, i + 160) + "...";
}

juce::String attribute (const juce::String& session, const juce::String& name)
{
    if (auto xml = juce::parseXML (session))
        return xml->getStringAttribute (name);
    return {};
}

// The tuning file the session holds for its current preset (a preset whose tuning differs from
// its bake's), parsed; void when it has none.
juce::var currentTuning (const juce::String& session)
{
    if (auto xml = juce::parseXML (session))
        for (auto* t : xml->getChildWithTagNameIterator ("Tuning"))
            if (t->getStringAttribute ("preset") == xml->getStringAttribute ("preset"))
                return juce::JSON::parse (t->getAllSubText());
    return {};
}

// DOUBLETS's articulations on each preset (docs/TUNING.md; every articulation of a preset whose bake has
// doublet data), in bake order.
juce::String doubletArticulations (const juce::String& preset)
{
    if (preset == "stine_flat_ride")
        return "bow, edge, center, bow_shoulder, center_shoulder, rim";
    if (preset == "hammered_thin_ride" || preset == "paperthin")
        return "bell, bow, edge, bell_shoulder, bow_shoulder";
    return {};
}

// The articulations whose DOUBLETS the preset's bake sets above 0 (20" THIN FLAT RIDE's bow at 100 % since
// 2026-12-05, its refit data version 3; every other bake has 0 %), in bake order. Back at 0 % they differ from
// the bake, so the writer saves `doublets_pct` 0 for them (docs/TUNING.md, "Tuning files").
juce::String bakeDoubletArticulations (const juce::String& preset)
{
    if (preset == "stine_flat_ride")
        return "bow";
    return {};
}

// The wheel over the preset list: each wheel step scrolls it half a row (16 of its 32-unit rows), and it stops at its
// ends, so eight steps always reach the end it scrolls toward while it can scroll at most four rows (twenty-one
// presets with seventeen rows in view). Four steps (two rows) were enough while it could scroll at most two; with
// twenty presets (since 2026-12-25) it scrolls three, and the clicks landed one row off.
const std::initializer_list<int> kWheelDown { -1, -1, -1, -1, -1, -1, -1, -1 };
const std::initializer_list<int> kWheelUp { 1, 1, 1, 1, 1, 1, 1, 1 };

int doubletRows (const juce::String& preset)
{
    const auto a = doubletArticulations (preset);
    return a.isEmpty() ? 0 : juce::StringArray::fromTokens (a, ",", "").size();
}

// 20" THIN FLAT RIDE's index in the preset table (id stine_flat_ride; docs/PORT_MAP.md, "Stine Flat Ride").
int stineIndex()
{
    for (int k = 0; k < cymbalis::kNumPresets; ++k)
        if (juce::String (cymbalis::kPresets[(size_t) k].id) == "stine_flat_ride")
            return k;
    return -1;
}

// stinerows: Cymbalis's own processor (compiled into this tool, as for the hit timing), on
// 20" THIN FLAT RIDE: each row's default note (RIM's 65 among them) on MIDI channel 16 at velocity 127, with every row
// that has a choice on TIP, then on SHOULDER. Before each hit the processor is prepared at the
// other of 48 and 44.1 kHz, which silences the cymbal (its low modes ring up to 40 s), so each
// hit starts from silence: its first 0.25 s must be finite and sound (RMS above 1e-9, and 60 dB
// above the 0.05 s of silence before it).
juce::String playStineRows()
{
    const int k = stineIndex();
    if (k < 0)
        return "no stine_flat_ride preset";
    CymbalisProcessor p;
    p.setPreset (k);
    constexpr int block = 512;
    bool at48 = true;
    double rate = 48000.0;
    p.prepareToPlay (rate, block);
    juce::AudioBuffer<float> buffer (2, block);
    auto render = [&] (double seconds, int note) {
        double sum = 0.0;
        long count = 0;
        bool finite = true;
        const int blocks = juce::roundToInt (seconds * rate / block);
        for (int b = 0; b < blocks; ++b)
        {
            juce::MidiBuffer midi;
            if (b == 0 && note >= 0)
                midi.addEvent (juce::MidiMessage::noteOn (cymbalis::kDefaultMidiChannel, note, (juce::uint8) 127), 0);
            buffer.clear();
            p.processBlock (buffer, midi);
            for (int c = 0; c < 2; ++c)
                for (int i = 0; i < block; ++i)
                {
                    const double x = buffer.getSample (c, i);
                    finite = finite && std::isfinite (x);
                    sum += x * x;
                }
            count += 2 * block;
        }
        return finite ? sum / (double) juce::jmax (1L, count) : -1.0;
    };
    auto dB = [] (double ms) { return 10.0 * std::log10 (juce::jmax (ms, 1e-30)); };
    juce::String wrong, levels;
    for (const auto stick : { cymbalis::Stick::tip, cymbalis::Stick::shoulder })
    {
        for (int slot = 0; slot < cymbalis::kNumSlots; ++slot)
            p.setSlotStick (k, slot, stick); // only the rows with a choice take it
        levels << (stick == cymbalis::Stick::tip ? "TIP:" : " SHOULDER:");
        for (int slot = 0; slot < cymbalis::kNumSlots; ++slot)
        {
            if (! cymbalis::rowPlays (k, slot))
                continue;
            const int note = p.slotNote (k, slot);
            at48 = ! at48;
            rate = at48 ? 48000.0 : 44100.0;
            p.prepareToPlay (rate, block); // a new rate stops the ring
            const double before = render (0.05, -1), hit = render (0.25, note);
            levels << " " << cymbalis::kSlots[(size_t) slot].label << " " << juce::String (dB (hit), 1) << " dB";
            if (hit < 0.0 || before < 0.0)
                wrong << " " << cymbalis::kSlots[(size_t) slot].label << " not finite;";
            else if (! (hit > 1e-9) || ! (dB (hit) - dB (before) >= 60.0))
                wrong << " " << cymbalis::kSlots[(size_t) slot].label << (stick == cymbalis::Stick::tip ? " (TIP)" : " (SHOULDER)")
                      << " does not sound;";
        }
    }
    std::printf ("      20\" THIN FLAT RIDE, every row: %s\n", levels.toRawUTF8());
    return wrong.isEmpty() ? juce::String ("played") : "not played:" + wrong;
}

// smokesession: a session saved with SMOKE FLAT RIDE, as the plugin saved it before STINE FLAT
// RIDE (now 20" THIN FLAT RIDE) took its place (preset smoke_flat_ride, its sticks under stick_smoke_flat_ride_*, a
// SHOULDER choice on its BELL and BOW rows, note_BOW changed to 70, a SMOKE tuning), given to a
// new processor (compiled into this tool): it must open on 20" THIN FLAT RIDE with those sticks and
// that note, and without the SMOKE tuning.
juce::String reopenSmokeSession()
{
    CymbalisProcessor fresh;
    juce::MemoryBlock state;
    fresh.getStateInformation (state);
    std::unique_ptr<juce::XmlElement> xml (juce::AudioProcessor::getXmlFromBinary (state.getData(), (int) state.getSize()));
    auto* session = xml != nullptr ? xml->getChildByName ("Session") : nullptr;
    if (session == nullptr)
        return "no session in a new processor's state";
    session->setAttribute ("preset", "smoke_flat_ride");
    for (int i = session->getNumAttributes(); --i >= 0;)
        if (session->getAttributeName (i).startsWith ("stick_stine_flat_ride_"))
            session->removeAttribute (session->getAttributeName (i));
    for (const char* row : { "BELL", "BOW" })
        session->setAttribute (juce::String ("stick_smoke_flat_ride_") + row, "SHOULDER");
    for (const char* row : { "BELL2", "BOW2" })
        session->setAttribute (juce::String ("stick_smoke_flat_ride_") + row, "SHOULDER");
    session->setAttribute ("note_BOW", 70);
    auto* tuning = session->createNewChildElement ("Tuning");
    tuning->setAttribute ("preset", "smoke_flat_ride");
    tuning->addTextElement (R"({"format": "cymbalis-tuning", "version": 1, "preset": "smoke_flat_ride", "bake_format_version": 1,)"
                            R"( "cymbal": {"output_gain_db": -3.0}})");
    juce::MemoryBlock smoke;
    juce::AudioProcessor::copyXmlToBinary (*xml, smoke);

    CymbalisProcessor reopened;
    reopened.setStateInformation (smoke.getData(), (int) smoke.getSize());
    juce::MemoryBlock after;
    reopened.getStateInformation (after);
    const auto now = findSession (after);
    std::unique_ptr<juce::XmlElement> s2 (juce::parseXML (now));
    if (s2 == nullptr)
        return "no session after reopening";
    juce::StringArray tunings;
    for (auto* t : s2->getChildWithTagNameIterator ("Tuning"))
        tunings.add (t->getStringAttribute ("preset"));
    const auto got = "preset " + s2->getStringAttribute ("preset") + ", BELL " + s2->getStringAttribute ("stick_stine_flat_ride_BELL")
                     + ", BOW " + s2->getStringAttribute ("stick_stine_flat_ride_BOW") + ", note_BOW "
                     + s2->getStringAttribute ("note_BOW") + ", tunings [" + tunings.joinIntoString (" ") + "]";
    std::printf ("      a SMOKE FLAT RIDE session reopened: %s\n", got.toRawUTF8());
    return got == "preset stine_flat_ride, BELL SHOULDER, BOW SHOULDER, note_BOW 70, tunings []" ? juce::String ("on 20\" THIN FLAT RIDE with its sticks and note")
                                                                                               : got;
}

// darkcrashsession: a session saved with DARK CRASH 18" (preset konstan; the preset was removed on
// 2026-12-05), with a SHOULDER choice on its BELL and BOW rows, note_BOW 70, its tuning and a chain
// switch, given to a new processor (compiled into this tool): it must open on the first preset,
// 20" MEDIUM NOVA RIDE, with its own sticks and that note, and save nothing of DARK CRASH 18"'s.
juce::String reopenDarkCrashSession()
{
    CymbalisProcessor fresh;
    juce::MemoryBlock state;
    fresh.getStateInformation (state);
    std::unique_ptr<juce::XmlElement> xml (juce::AudioProcessor::getXmlFromBinary (state.getData(), (int) state.getSize()));
    auto* session = xml != nullptr ? xml->getChildByName ("Session") : nullptr;
    if (session == nullptr)
        return "no session in a new processor's state";
    session->setAttribute ("preset", "konstan");
    for (const char* row : { "BELL", "BOW", "BELL2", "BOW2" })
        session->setAttribute (juce::String ("stick_konstan_") + row, "SHOULDER");
    session->setAttribute ("note_BOW", 70);
    session->setAttribute ("chain_konstan", 1);
    auto* tuning = session->createNewChildElement ("Tuning");
    tuning->setAttribute ("preset", "konstan");
    tuning->addTextElement (R"({"format": "cymbalis-tuning", "version": 1, "preset": "konstan", "bake_format_version": 1,)"
                            R"( "cymbal": {"output_gain_db": -3.0}})");
    juce::MemoryBlock dark;
    juce::AudioProcessor::copyXmlToBinary (*xml, dark);

    CymbalisProcessor reopened;
    reopened.setStateInformation (dark.getData(), (int) dark.getSize());
    juce::MemoryBlock after;
    reopened.getStateInformation (after);
    const auto now = findSession (after);
    std::unique_ptr<juce::XmlElement> s2 (juce::parseXML (now));
    if (s2 == nullptr)
        return "no session after reopening";
    juce::StringArray tunings, kept;
    for (auto* t : s2->getChildWithTagNameIterator ("Tuning"))
        tunings.add (t->getStringAttribute ("preset"));
    for (int i = 0; i < s2->getNumAttributes(); ++i)
        if (s2->getAttributeName (i).containsIgnoreCase ("konstan"))
            kept.add (s2->getAttributeName (i));
    const auto got = "preset " + s2->getStringAttribute ("preset") + ", BELL " + s2->getStringAttribute ("stick_BELL") + ", BOW "
                     + s2->getStringAttribute ("stick_BOW") + ", note_BOW " + s2->getStringAttribute ("note_BOW") + ", tunings ["
                     + tunings.joinIntoString (" ") + "], konstan keys [" + kept.joinIntoString (" ") + "]";
    std::printf ("      a DARK CRASH 18\" session reopened: %s\n", got.toRawUTF8());
    return got == "preset nova_ride, BELL TIP, BOW TIP, note_BOW 70, tunings [], konstan keys []"
               ? juce::String ("on 20\" MEDIUM NOVA RIDE with the note")
               : got;
}

// hihatsession: a 14" HI HATS session saved before the bell (2026-11-29): no BELL, BELL2 or BOW2 notes and no
// hi-hat sticks (its rows had no choice), BOW on note 44, reopened in a new processor.
juce::String reopenOldHiHatSession()
{
    CymbalisProcessor fresh;
    juce::MemoryBlock state;
    fresh.getStateInformation (state);
    std::unique_ptr<juce::XmlElement> xml (juce::AudioProcessor::getXmlFromBinary (state.getData(), (int) state.getSize()));
    auto* session = xml != nullptr ? xml->getChildByName ("Session") : nullptr;
    if (session == nullptr)
        return "no session in a new processor's state";
    session->setAttribute ("preset", "hihat");
    for (int i = session->getNumAttributes(); --i >= 0;)
    {
        const auto key = session->getAttributeName (i);
        if (key.startsWith ("stick_hihat_") || key == "note_hihat_BELL" || key == "note_hihat_BELL2" || key == "note_hihat_BOW2")
            session->removeAttribute (key);
    }
    session->setAttribute ("note_hihat_BOW", 44);
    juce::MemoryBlock old;
    juce::AudioProcessor::copyXmlToBinary (*xml, old);

    CymbalisProcessor reopened;
    reopened.setStateInformation (old.getData(), (int) old.getSize());
    juce::MemoryBlock after;
    reopened.getStateInformation (after);
    std::unique_ptr<juce::XmlElement> s2 (juce::parseXML (findSession (after)));
    if (s2 == nullptr)
        return "no session after reopening";
    juce::String got = "preset " + s2->getStringAttribute ("preset");
    for (const char* row : { "BELL", "BOW", "BELL2", "BOW2" })
        got << ", " << row << " " << s2->getStringAttribute (juce::String ("stick_hihat_") + row) << " "
            << s2->getStringAttribute (juce::String ("note_hihat_") + row, "-");
    got << ", EDGE " << s2->getStringAttribute ("note_hihat_EDGE");
    std::printf ("      an old 14\" HI HATS session reopened: %s\n", got.toRawUTF8());
    return got == "preset hihat, BELL TIP 53, BOW TIP 44, BELL2 SHOULDER -1, BOW2 SHOULDER -1, EDGE 46"
               ? juce::String ("BOW on TIP and note 44, the new rows at their defaults")
               : got;
}

// The temporary tuning file of savetuning and loadtuning.
juce::File tuningFile()
{
    auto dir = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("CymbalisUiTest");
    dir.createDirectory();
    return dir.getChildFile ("ui_test.tuning.json");
}

class Window final : public juce::DocumentWindow
{
public:
    Window() : DocumentWindow ("CymbalisUiTest", juce::Colours::black, 0)
    {
        setUsingNativeTitleBar (true);
    }
    void closeButtonPressed() override { juce::JUCEApplication::quit(); }
};

// arcs: a knob (UI_SPEC section 3), its host parameter, and what each action did to both. Since
// 2026-12-17 the Blend Position knobs are in the knob row, Volume (its header LEVEL) and Pan in the
// rows column.
// Since 2026-12-19 Velocity Sensitivity is a slider in the VELOCITY MAP window (inMap): the window opens over the
// cymbal (466,104, docs/UI_SPEC.md section 12) with the VELOCITY MAP  > button (199,543); its slider's track runs from
// about x 715 to x 990 at y 689 (VelocityMapWindow::kSensTop, kSensTrackRight), and it is dragged sideways.
// Since 2026-12-19 Blend Position 1 and 2 are the knob row's cross-section of the cymbal (blend 0 and 1; KnobRow.cpp):
// each a slider over its travel, whose place follows the preset's shape (blendPoint), dragged sideways; BLEND
// POSITION 1 rises to the left (out from the bell to the bow), 2 to the right (out from the bow to the edge).
// Since 2026-12-27 PAN's inside carries WIDTH (docs/UI_SPEC.md section 9): a press within 50 of its centre drags WIDTH,
// so Pan is pressed 58 below its centre, in the knob's square and outside its rings (the panwidth step checks WIDTH).
struct ArcKnob
{
    const char* name; // the parameter's name
    juce::Point<float> centre;
    bool inMap = false;
    int blend = -1;
    float pressDy = 0.0f; // where it is pressed and read, below its centre
};
constexpr float kSensX0 = 715.0f, kSensX1 = 990.0f, kSensY = 689.0f;
const ArcKnob kArcKnobs[] = { { "Velocity Sensitivity", { 0.5f * (kSensX0 + kSensX1), kSensY }, true },
                              { "Volume", { 1349.0f, 670.0f } },
                              { "Blend Position 1", {}, false, 0 },
                              { "Blend Position 2", {}, false, 1 },
                              { "Pan", { 1350.0f, 881.0f }, false, -1, 58.0f } };

// The middle of Blend Position control i's travel on the cross-section (KnobRow::travel), for preset `id`: the
// section's centre at x 768, the cymbal's radius 385 wide either side, the strike's radius as the hit display places
// it (radiusFraction: 0.6 bell at 1.0, (bell + 0.95) / 2 at 0.5, 0.97 at 0.0); BLEND POSITION 1 on the left half
// (from 1.0 to 0.5), 2 on the right (from 0.5 to 0.0); y 880, inside the controls' band (818 .. 942).
juce::Point<float> blendPoint (const juce::String& id, int i)
{
    int k = 0;
    for (int p = 0; p < cymbalis::kNumPresets; ++p)
        if (id == cymbalis::kPresets[(size_t) p].id)
            k = p;
    const auto* s = cymbalis::kPresets[(size_t) k].shape;
    const double bell = s != nullptr ? s->bell : 0.2;
    const double atBell = 0.6 * bell, atBow = 0.5 * (bell + 0.95), atEdge = 0.97;
    const double rf = i == 0 ? 0.5 * (atBell + atBow) : 0.5 * (atBow + atEdge);
    return { (float) (768.0 + (i == 0 ? -1.0 : 1.0) * rf * 385.0), 880.0f };
}

struct ArcCheck
{
    juce::AudioProcessorParameter* param = nullptr;
    bool down = false; // dragged down (from above the middle) or up
    float def = 0.0f, start = 0.0f, dragged = 0.0f, reset = 0.0f, target = 0.0f, automated = 0.0f, restored = 0.0f;
    juce::String textStart, textDragged, textReset, textAutomated, textRestored;
};

struct Step
{
    juce::String name;
    std::vector<std::function<void()>> actions; // one per tick
    juce::String key, expected;
    std::function<juce::String()> probe; // when set, the value checked instead of a state key
};
} // namespace

class UiTestApp final : public juce::JUCEApplication, private juce::Timer
{
public:
    const juce::String getApplicationName() override { return "CymbalisUiTest"; }
    const juce::String getApplicationVersion() override { return "1.0"; }

    void initialise (const juce::String&) override
    {
        auto args = getCommandLineParameterArray();
        if (args.size() == 1 && args[0] == "hits")
        {
            hitTiming = std::make_unique<HitTiming> ([this] (int code) {
                setApplicationReturnValue (code);
                quit();
            });
            return;
        }
        if (args.size() < 2)
        {
            std::printf ("usage: CymbalisUiTest PLUGIN STEPS...  or  CymbalisUiTest hits\n");
            setApplicationReturnValue (2);
            quit();
            return;
        }
        if (! load (args[0]))
        {
            setApplicationReturnValue (1);
            quit();
            return;
        }
        for (int i = 1; i < args.size(); ++i)
            addStep (args[i]);
        startTimer (350);
    }

    void shutdown() override
    {
        stopTimer();
        hitTiming.reset();
        if (plugin != nullptr)
            if (auto* ed = plugin->getActiveEditor())
            {
                window->clearContentComponent();
                delete ed;
            }
        window.reset();
        plugin.reset();
    }

private:
    bool load (const juce::String& what)
    {
        juce::AudioPluginFormatManager formats;
        formats.addDefaultFormats();
        juce::OwnedArray<juce::PluginDescription> found;
        for (auto* f : formats.getFormats())
        {
            if (what == "AU" || what.startsWith ("AU:"))
            {
                if (f->getName() != "AudioUnit")
                    continue;
                const auto code = what == "AU" ? juce::String ("Cymb") : what.fromFirstOccurrenceOf ("AU:", false, false);
                for (auto& id : f->searchPathsForPlugins ({}, false, false))
                    if (id.contains ("," + code + ","))
                        f->findAllTypesForFile (found, id);
            }
            else if (f->fileMightContainThisPluginType (what))
                f->findAllTypesForFile (found, what);
        }
        if (found.isEmpty())
        {
            std::printf ("FAIL: no Cymbalis plugin found for '%s'\n", what.toRawUTF8());
            return false;
        }
        juce::String error;
        plugin = formats.createPluginInstance (*found[0], 48000.0, 512, error);
        if (plugin == nullptr)
        {
            std::printf ("FAIL: cannot load %s: %s\n", found[0]->name.toRawUTF8(), error.toRawUTF8());
            return false;
        }
        plugin->prepareToPlay (48000.0, 512);
        std::printf ("hosting %s (%s)\n", found[0]->name.toRawUTF8(), found[0]->pluginFormatName.toRawUTF8());
        hostIsAU = found[0]->pluginFormatName == "AudioUnit";
        editor = plugin->createEditorIfNeeded();
        window = std::make_unique<Window>();
        window->setContentNonOwned (editor, true);
        window->setTopLeftPosition (80, 80);
        window->setVisible (true);
        window->toFront (true);
        const auto* display = juce::Desktop::getInstance().getDisplays().getPrimaryDisplay();
        const auto screen = display != nullptr ? display->totalArea : juce::Rectangle<int>();
        std::printf ("editor %d x %d, screen %d x %d\n", editor->getWidth(), editor->getHeight(), screen.getWidth(),
                     screen.getHeight());
        std::fflush (stdout);
        return true;
    }

    // Design point -> point in the host's editor component (the editor scales the design to
    // fit and centres it).
    juce::Point<float> at (float x, float y) const
    {
        const float w = (float) editor->getWidth(), h = (float) editor->getHeight();
        const float s = juce::jmin (w / kDesignWidth, h / kDesignHeight);
        return { (w - s * kDesignWidth) * 0.5f + x * s, (h - s * kDesignHeight) * 0.5f + y * s };
    }

    std::function<void()> click (float x, float y)
    {
        return [this, x, y] { cymbalis::uitest::click (*editor, at (x, y)); };
    }

    // The host's editor size, "WxH".
    juce::String sizeText() const
    {
        return editor == nullptr ? juce::String ("no editor") : juce::String (editor->getWidth()) + "x" + juce::String (editor->getHeight());
    }

    // The plugin's own record of its editor's size (the session's editorWidth and editorHeight,
    // set as the editor resizes), "WxH".
    juce::String sessionSizeText()
    {
        const auto session = sessionNow();
        return attribute (session, "editorWidth") + "x" + attribute (session, "editorHeight");
    }

    // The editor closed, and opened again from the plugin (as load() opens it).
    void closeEditor()
    {
        if (auto* ed = plugin->getActiveEditor())
        {
            window->clearContentComponent();
            delete ed;
        }
        editor = nullptr;
    }

    void openEditor()
    {
        editor = plugin->createEditorIfNeeded();
        window->setContentNonOwned (editor, true);
        window->setTopLeftPosition (80, 80);
        window->toFront (true);
    }

    // An action that is run again at each tick until `done` holds or `ticks` ticks have
    // passed; `*waited` gets the ticks it took. For results that arrive asynchronously (the
    // file panels' answers), so that a slow machine is waited for rather than failed.
    std::function<void()> waitUntil (std::function<bool()> done, int ticks, std::shared_ptr<int> waited)
    {
        return [this, done, ticks, waited] {
            if (! done() && ++*waited < ticks)
                --actionIndex; // this action again at the next tick
        };
    }

    // The saved session settings and every parameter's value, through the host API.
    juce::String snapshot()
    {
        juce::MemoryBlock state;
        plugin->getStateInformation (state);
        auto s = findSession (state);
        for (auto* p : plugin->getParameters())
            s << " | " << p->getName (64) << " " << juce::String (p->getValue(), 9);
        return s;
    }

    // hihatplay: MIDI into the hosted plugin through its processBlock (the test host has no
    // audio device), on the session's MIDI channel and pedal CC. Renders in blocks of 512 at
    // 48 kHz; returns "played" or what did not sound.
    juce::String playHiHat()
    {
        std::unique_ptr<juce::XmlElement> xml (juce::parseXML (sessionNow()));
        if (xml == nullptr)
            return "no session";
        const int ch = xml->getIntAttribute ("midiChannel", 16), cc = xml->getIntAttribute ("pedalCc", 4);
        const int tipNote = xml->getIntAttribute ("note_hihat_BOW", -1), edgeNote = xml->getIntAttribute ("note_hihat_EDGE", -1);
        std::printf ("      channel %d, pedal CC %d, BOW note %d, EDGE note %d\n", ch, cc, tipNote, edgeNote);
        if (tipNote != 42 || edgeNote != 46)
            return "the hi-hat's notes are " + juce::String (tipNote) + " and " + juce::String (edgeNote) + ", not 42 and 46";
        constexpr int block = 512;
        constexpr double rate = 48000.0;
        juce::AudioBuffer<float> buffer (juce::jmax (2, plugin->getTotalNumInputChannels(), plugin->getTotalNumOutputChannels()), block);
        // Mean square of `seconds` rendered after `midi` (at the first sample), both channels.
        auto render = [&] (double seconds, const juce::MidiMessage* msg) {
            double sum = 0.0;
            long count = 0;
            const int blocks = juce::roundToInt (seconds * rate / block);
            for (int b = 0; b < blocks; ++b)
            {
                juce::MidiBuffer midi;
                if (b == 0 && msg != nullptr)
                    midi.addEvent (*msg, 0);
                buffer.clear();
                plugin->processBlock (buffer, midi);
                for (int c = 0; c < 2; ++c)
                    for (int i = 0; i < block; ++i)
                        sum += double (buffer.getSample (c, i)) * buffer.getSample (c, i);
                count += 2 * block;
            }
            return sum / (double) juce::jmax (1L, count);
        };
        auto dB = [] (double ms) { return 10.0 * std::log10 (juce::jmax (ms, 1e-30)); };
        const auto tip = juce::MidiMessage::noteOn (ch, tipNote, (juce::uint8) 100);
        const auto edge = juce::MidiMessage::noteOn (ch, edgeNote, (juce::uint8) 100);
        // CC 0 open, CC 127 closed (since 2026-12-28)
        const auto open = juce::MidiMessage::controllerEvent (ch, cc, 0), shut = juce::MidiMessage::controllerEvent (ch, cc, 127);
        render (0.5, &shut); // the plugin takes the HI-HAT cymbal its loader built; the pedal closed
        const double tipMs = render (0.3, &tip);
        render (2.5, nullptr);
        const double edgeMs = render (0.3, &edge);
        render (0.7, nullptr);
        const double closedTail = render (0.5, nullptr); // 1.0 .. 1.5 s after the closed EDGE
        render (2.0, nullptr);
        render (0.1, &open);
        render (1.0, &edge);
        const double openTail = render (0.5, nullptr);   // 1.0 .. 1.5 s after the open EDGE
        render (0.5, &shut); // closes the pedal on it: choked, and FOOT
        render (2.5, nullptr);
        render (0.3, &open); // open again with nothing ringing ...
        const double footMs = render (0.2, &shut);       // ... and closed: FOOT alone
        std::printf ("      BOW (TIP) %.1f dB, EDGE closed %.1f dB, 1-1.5 s after: closed %.1f dB, open %.1f dB; FOOT %.1f dB\n",
                     dB (tipMs), dB (edgeMs), dB (closedTail), dB (openTail), dB (footMs));
        if (! (tipMs > 1e-8))
            return "BOW (TIP) is silent";
        if (! (edgeMs > 1e-8))
            return "EDGE is silent";
        if (! (openTail > 100.0 * closedTail))
            return "the open EDGE does not ring on 20 dB above the closed one";
        if (! (footMs > 1e-8))
            return "the pedal closing plays no FOOT";
        return "played";
    }

    // hihatpedal: the pedal CC at `value` through the hosted plugin's processBlock, on the
    // session's MIDI channel and pedal CC, then 1 s rendered (the engine smooths it over 10 ms).
    juce::String sendPedal (int value)
    {
        std::unique_ptr<juce::XmlElement> xml (juce::parseXML (sessionNow()));
        if (xml == nullptr)
            return "no session";
        const int ch = xml->getIntAttribute ("midiChannel", 16), cc = xml->getIntAttribute ("pedalCc", 4);
        constexpr int block = 512;
        juce::AudioBuffer<float> buffer (juce::jmax (2, plugin->getTotalNumInputChannels(), plugin->getTotalNumOutputChannels()), block);
        for (int b = 0; b < juce::roundToInt (48000.0 / block); ++b)
        {
            juce::MidiBuffer midi;
            if (b == 0)
                midi.addEvent (juce::MidiMessage::controllerEvent (ch, cc, value), 0);
            buffer.clear();
            plugin->processBlock (buffer, midi);
        }
        return {};
    }

    // hihatrows, hihatlearn: `note` (velocity 100) on the session's channel through the hosted plugin's
    // processBlock (blocks of 512 at 48 kHz), then `seconds` rendered; the mean square, both channels.
    double playNote (int note, double seconds)
    {
        std::unique_ptr<juce::XmlElement> xml (juce::parseXML (sessionNow()));
        const int ch = xml != nullptr ? xml->getIntAttribute ("midiChannel", 16) : 16;
        constexpr int block = 512;
        juce::AudioBuffer<float> buffer (juce::jmax (2, plugin->getTotalNumInputChannels(), plugin->getTotalNumOutputChannels()), block);
        double sum = 0.0;
        long count = 0;
        for (int b = 0; b < juce::roundToInt (seconds * 48000.0 / block); ++b)
        {
            juce::MidiBuffer midi;
            if (b == 0 && note >= 0)
                midi.addEvent (juce::MidiMessage::noteOn (ch, note, (juce::uint8) 100), 0);
            buffer.clear();
            plugin->processBlock (buffer, midi);
            for (int c = 0; c < 2; ++c)
                for (int i = 0; i < block; ++i)
                    sum += double (buffer.getSample (c, i)) * buffer.getSample (c, i);
            count += 2 * block;
        }
        return sum / (double) juce::jmax (1L, count);
    }

    // hihatswing: the hi-hat's BOW note (the session's), velocity 110, on the session's channel,
    // then 0.05 s rendered.
    juce::String playBow()
    {
        std::unique_ptr<juce::XmlElement> xml (juce::parseXML (sessionNow()));
        if (xml == nullptr)
            return "no session";
        const int ch = xml->getIntAttribute ("midiChannel", 16), note = xml->getIntAttribute ("note_hihat_BOW", -1);
        if (note < 0)
            return "no BOW note";
        juce::AudioBuffer<float> buffer (juce::jmax (2, plugin->getTotalNumInputChannels(), plugin->getTotalNumOutputChannels()), 512);
        for (int b = 0; b < 5; ++b)
        {
            juce::MidiBuffer midi;
            if (b == 0)
                midi.addEvent (juce::MidiMessage::noteOn (ch, note, (juce::uint8) 110), 0);
            buffer.clear();
            plugin->processBlock (buffer, midi);
        }
        return {};
    }

    // pedalchannel: the plugin's output followed block by block, counting the sounds it starts
    // (a block above -90 dB after at least 5 blocks below -110 dB) and in which step of the sweep.
    struct Onsets
    {
        int quietBlocks = 0;
        std::vector<int> steps;
        void add (const juce::AudioBuffer<float>& b, int numSamples, int step)
        {
            double sum = 0.0;
            for (int c = 0; c < 2; ++c)
                for (int i = 0; i < numSamples; ++i)
                    sum += double (b.getSample (c, i)) * b.getSample (c, i);
            const double dB = 10.0 * std::log10 (juce::jmax (sum / (2.0 * numSamples), 1e-30));
            if (dB > -90.0 && quietBlocks >= 5)
                steps.push_back (step);
            quietBlocks = dB < -110.0 ? quietBlocks + 1 : 0;
        }
    };

    // pedalchannel: the pedal CC `cc` on MIDI channel `midiChannel`, ramped from `from` to `to`
    // over 0.25 s (one value a block) and held 0.25 s (from < 0: 2 s with no CC), through the
    // hosted plugin's processBlock, its output followed by `onsets` as sweep step `step`.
    void rampPedal (int midiChannel, int cc, int from, int to, Onsets& onsets, int step)
    {
        constexpr int block = 512, ramp = 23; // 0.25 s at 48 kHz
        juce::AudioBuffer<float> buffer (juce::jmax (2, plugin->getTotalNumInputChannels(), plugin->getTotalNumOutputChannels()), block);
        const int blocks = from < 0 ? 4 * 2 * ramp : 2 * ramp;
        for (int b = 0; b < blocks; ++b)
        {
            juce::MidiBuffer midi;
            if (from >= 0 && b < ramp)
                midi.addEvent (juce::MidiMessage::controllerEvent (midiChannel, cc, (int) std::lround (from + (to - from) * (b + 1) / (double) ramp)), 0);
            buffer.clear();
            plugin->processBlock (buffer, midi);
            onsets.add (buffer, block, step);
        }
    }

    // The editor's page, as the window shows it and the session saves it: "TUNING page" (the
    // panel in the page area, editorPage 1), "CYMBAL page" (no panel, the Volume knob shown,
    // editorPage 0), or what it is instead. (The knobs lie inside the page area, where the
    // panel's own sliders are, so only the CYMBAL page reads one.)
    juce::String pageNow()
    {
        const auto panel = cymbalis::uitest::tuningPageState (*editor);
        const auto saved = attribute (sessionNow(), "editorPage");
        if (panel == "shown")
            return saved == "1" ? juce::String ("TUNING page") : "panel shown, editorPage " + saved;
        const auto knob = cymbalis::uitest::sliderText (*editor, at (kArcKnobs[1].centre.x, kArcKnobs[1].centre.y)); // Volume
        if (panel == "hidden" && ! knob.startsWith ("no ") && saved == "0")
            return "CYMBAL page";
        return "panel " + panel + ", Volume knob " + knob + ", editorPage " + saved;
    }

    // The saved session settings, through the host API.
    juce::String sessionNow()
    {
        juce::MemoryBlock state;
        plugin->getStateInformation (state);
        return findSession (state);
    }

    // Unchanged since `before`, or what changed and what failed while turning the wheel.
    juce::String unchanged()
    {
        const auto now = snapshot();
        if (wheelError.isNotEmpty())
            return "wheel failed: " + wheelError;
        return now == before ? juce::String ("unchanged") : "changed: " + now + "\n      was:     " + before;
    }

    void addStep (const juce::String& name)
    {
        Step s { name, {}, {}, {}, {} };
        auto wait = [] {};
        if (name == "edge")
        {
            s.actions = { wait };
            s.key = "note_EDGE";
            s.expected = "64";
        }
        else if (name == "channel")
        {
            // The MIDI CHANNEL box (1404, 30, 110 x 36, top right; UI_SPEC section 3). Grid popup:
            // 4 x 61 wide plus 2 x 8 (260), below the box (top 66 + 3) and right-aligned with it
            // (left 1514 - 260); 4 rows of 40. Channel 5 starts the second row.
            s.actions = { click (1459.0f, 48.0f), wait, click (1254.0f + 8.0f + 30.0f, 69.0f + 8.0f + 40.0f + 20.0f), wait };
            s.key = "midiChannel";
            s.expected = "5";
        }
        else if (name == "drag")
        {
            s.actions = { [this] { cymbalis::uitest::drag (*editor, at (1457.0f, 226.0f), at (1457.0f, 186.0f)); }, wait };
            s.key = "note_BOW";
            s.expected = "67";
        }
        else if (name == "reset")
        {
            s.actions = { click (1457.0f, 226.0f), wait, click (1420.0f, menuItemY (239.0f, 1)), wait };
            s.key = "note_BOW";
            s.expected = "62";
        }
        else if (name == "none")
        {
            s.actions = { click (1457.0f, 152.0f), wait, click (1420.0f, menuItemY (165.0f, 2)), wait };
            s.key = "note_BELL";
            s.expected = "-1";
        }
        else if (name == "edgereset")
        {
            s.actions = { click (1457.0f, 300.0f), wait, click (1420.0f, menuItemY (313.0f, 2)), wait,
                          click (1457.0f, 300.0f), wait, click (1420.0f, menuItemY (313.0f, 1)), wait };
            s.key = "note_EDGE";
            s.expected = "64";
        }
        else if (name == "sticks")
        {
            // A new instance: in every preset BELL and BOW start on TIP, BELL2 and BOW2 on
            // SHOULDER (UI_SPEC section 8). 20" MEDIUM NOVA RIDE's keys have no preset id (stick_BELL). Only
            // rows with a TIP / SHOULDER choice have one (14" HI HATS' bell and bow rows since 2026-11-29).
            s.actions = { wait };
            s.key = "sticks";
            s.expected = "defaults";
            s.probe = [this] {
                juce::String wrong;
                std::unique_ptr<juce::XmlElement> xml (juce::parseXML (sessionNow()));
                if (xml == nullptr)
                    return juce::String ("no session");
                for (int k = 0; k < cymbalis::kNumPresets; ++k)
                    for (const auto& [row, slot] : { std::pair<const char*, int> { "BELL", 0 }, { "BOW", 1 }, { "BELL2", 3 }, { "BOW2", 4 } })
                    {
                        if (! cymbalis::hasStickChoice (k, slot))
                            continue;
                        const auto key = juce::String ("stick_") + (k == 0 ? juce::String() : juce::String (cymbalis::kPresets[(size_t) k].id) + "_") + row;
                        const juce::String expected = juce::String (row).endsWith ("2") ? "SHOULDER" : "TIP";
                        const auto value = xml->getStringAttribute (key, "?");
                        if (value != expected)
                            wrong << " " << key << "=" << value;
                    }
                return wrong.isEmpty() ? juce::String ("defaults") : "not the defaults:" + wrong;
            };
        }
        else if (name == "list")
        {
            s.actions = { click (1457.0f, 374.0f), wait, click (1420.0f, listRowBelowCurrentY (387.0f)), wait };
            s.key = "note_BELL2";
            s.expected = "62";
        }
        else if (name == "stick")
        {
            // The TIP / SHOULDER popup below the stick box: SHOULDER second (NOVA's BELL starts on TIP).
            s.actions = { click (1314.0f, 152.0f), wait, click (1314.0f, 165.0f + 3.0f + 8.0f + 32.0f + 16.0f), wait };
            s.key = "stick_BELL";
            s.expected = "SHOULDER";
        }
        else if (name == "shoulder")
        {
            // The TIP / SHOULDER popup below the stick box: inset 8, items 32 high; SHOULDER second.
            s.actions = { click (1314.0f, 152.0f), wait, click (1314.0f, 165.0f + 3.0f + 8.0f + 32.0f + 16.0f), wait };
            s.key = "stick_hammered_thin_ride_BELL";
            s.expected = "SHOULDER";
        }
        else if (name == "tuning" || name == "tuningclose")
        {
            // The TUNING or the CYMBAL tab (left column), clicked at its middle.
            const juce::String tab = name == "tuning" ? "TUNING" : "CYMBAL";
            s.actions = { [this, tab] { actionError = cymbalis::uitest::clickTitled (*editor, tab); }, wait, wait };
            s.key = "page";
            s.expected = name == "tuning" ? "TUNING page" : "CYMBAL page";
            s.probe = [this] { return actionError.isNotEmpty() ? actionError : pageNow(); };
        }
        else if (name == "tuningpreset")
        {
            // The CYMBAL box's list (as the "preset" step); 20" THIN FLAT RIDE is its second row. The
            // panel follows: a row only 20" THIN FLAT RIDE's panel shows, naming its CENTER entries.
            s.actions = { click (199.0f, 402.0f), wait, click (199.0f, 433.0f + 4.0f + 8.0f + 1.0f * 32.0f + 16.0f), wait, wait };
            s.key = "on the TUNING page";
            s.expected = "stine_flat_ride, TUNING page, its values";
            s.probe = [this] {
                const auto preset = attribute (sessionNow(), "preset");
                const auto page = pageNow();
                const auto row = cymbalis::uitest::tuningShows (*editor, "Bow brightness vs velocity (tau_ref): BOW, CENTER, BOW_SHOULDER, CENTER_SHOULDER, RIM");
                std::printf ("      preset %s, %s, its CENTER row: %s\n", preset.toRawUTF8(), page.toRawUTF8(), row.toRawUTF8());
                return preset == "stine_flat_ride" && page == "TUNING page" && row == "shown"
                           ? juce::String ("stine_flat_ride, TUNING page, its values")
                           : preset + ", " + page + ", CENTER row " + row;
            };
        }
        else if (name == "savedpage")
        {
            // A session saved on the TUNING page reopens on it: the state saved, the CYMBAL tab
            // clicked, the editor closed, the state restored and the editor opened again.
            auto saved = std::make_shared<juce::MemoryBlock>();
            s.actions = { [this, saved] { plugin->getStateInformation (*saved); },
                          [this] { actionError = cymbalis::uitest::clickTitled (*editor, "CYMBAL"); },
                          wait,
                          [this] { closeEditor(); },
                          [] {},
                          [this, saved] { plugin->setStateInformation (saved->getData(), (int) saved->getSize()); },
                          [] {},
                          [this] { openEditor(); },
                          wait,
                          wait };
            s.key = "reopened from a session saved on the TUNING page";
            s.expected = "TUNING page";
            s.probe = [this] {
                const auto page = actionError.isNotEmpty() ? actionError : pageNow();
                // VST3 only, as savedsize: JUCE's AU wrapper reopens the old editor (on the page it
                // was left on) while its view is still alive.
                if (hostIsAU)
                {
                    std::printf ("      not checked in the AU host (its reopened editor is the old one: %s)\n", page.toRawUTF8());
                    return juce::String ("TUNING page");
                }
                return page;
            };
        }
        else if (name == "tuningresize")
        {
            // The host's editor resized (the plugin's follows, at 3:2) and back: the panel's
            // buttons keep their size in screen points, and RESET ALL stays as far from the page
            // area's right edge, which moves with the editor.
            auto layouts = std::make_shared<juce::StringArray>();
            auto size = std::make_shared<juce::Point<int>>();
            const auto read = [this, layouts] { layouts->add (cymbalis::uitest::tuningLayout (*editor)); };
            s.actions = { [this, size] { *size = { editor->getWidth(), editor->getHeight() }; },
                          read,
                          [this] { editor->setSize (1200, 800); },
                          wait,
                          read,
                          [this, size] {
                              editor->setSize (size->x, size->y);
                              window->setTopLeftPosition (80, 80); // where the test opened it
                          },
                          wait,
                          read };
            s.key = "the panel while resizing";
            s.expected = "same text size, fits the page area";
            s.probe = [this, layouts] {
                std::printf ("      %s; at 1200 x 800: %s; back: %s (the host's editor now %s)\n", (*layouts)[0].toRawUTF8(),
                             layouts->size() > 1 ? (*layouts)[1].toRawUTF8() : "?", layouts->size() > 2 ? (*layouts)[2].toRawUTF8() : "?",
                             sizeText().toRawUTF8());
                // VST3 only: in the AU host (CI, run 45528157852) the plugin's editor did not
                // follow a resize made from the host's side (no panel where the page area would be
                // at 1200 x 800), while its own resizer works there (dragsize).
                if (hostIsAU)
                {
                    std::printf ("      not checked in the AU host (a resize from the host's side does not reach the plugin's editor)\n");
                    return juce::String ("same text size, fits the page area");
                }
                if (layouts->size() != 3)
                    return layouts->joinIntoString ("; ");
                // "page WxH, SAVE... WxH, RESET ALL N from the page's right"
                const auto pageOf = [] (const juce::String& l) { return l.fromFirstOccurrenceOf ("page ", false, false).upToFirstOccurrenceOf (",", false, false); };
                const auto saveOf = [] (const juce::String& l) {
                    const auto wh = l.fromFirstOccurrenceOf ("SAVE... ", false, false).upToFirstOccurrenceOf (",", false, false);
                    return juce::Point<int> (wh.upToFirstOccurrenceOf ("x", false, false).getIntValue(),
                                             wh.fromFirstOccurrenceOf ("x", false, false).getIntValue());
                };
                const auto sameSize = [] (juce::Point<int> p, juce::Point<int> q) {
                    return p.x > 0 && p.y > 0 && std::abs (p.x - q.x) <= 2 && std::abs (p.y - q.y) <= 2;
                };
                const auto insetOf = [] (const juce::String& l) { return l.fromFirstOccurrenceOf ("RESET ALL ", false, false).getIntValue(); };
                const auto& a = (*layouts)[0];
                const auto& b = (*layouts)[1];
                const bool ok = a.startsWith ("page ") && b.startsWith ("page ") && pageOf (a) != pageOf (b) && sameSize (saveOf (a), saveOf (b))
                                && std::abs (insetOf (a) - insetOf (b)) <= 1 && insetOf (a) >= 4 && insetOf (a) <= 12 && (*layouts)[2] == a;
                return ok ? juce::String ("same text size, fits the page area") : layouts->joinIntoString ("; ");
            };
        }
        else if (name == "wheel")
        {
            // The two knobs and the two Blend Position controls (UI_SPEC section 3), the BOW note box, the BELL stick box, the
            // CYMBAL and MIDI CHANNEL boxes.
            s.actions = { [this] {
                             before = snapshot();
                             wheelError = {};
                             const auto preset = attribute (sessionNow(), "preset");
                             const juce::Point<float> points[] = { blendPoint (preset, 0), blendPoint (preset, 1), { 1349.0f, 670.0f },
                                                                   { 1350.0f, 881.0f }, { 1457.0f, 226.0f }, { 1314.0f, 152.0f },
                                                                   { 199.0f, 402.0f },  { 1459.0f, 48.0f } };
                             for (auto p : points)
                                 wheelError += cymbalis::uitest::wheel (*editor, at (p.x, p.y));
                         },
                          wait };
            s.key = "after the wheel";
            s.expected = "unchanged";
            s.probe = [this] { return unchanged(); };
        }
        else if (name == "arcs")
        {
            // Each knob's arc is drawn from the knob's position (PageWidgets.cpp Knob::paint):
            // dragging it, double-clicking it (back to its default) and automating its parameter
            // through the host must each move both the parameter and the value the knob shows,
            // read through its accessibility element, on the CYMBAL page. Each action is read
            // back at the next tick.
            auto checks = std::make_shared<std::vector<ArcCheck>> (std::size (kArcKnobs));
            for (size_t k = 0; k < std::size (kArcKnobs); ++k)
            {
                const auto c = kArcKnobs[k];
                if (c.inMap) // open the VELOCITY MAP
                {
                    s.actions.push_back (click (199.0f, 543.0f));
                    s.actions.push_back (wait);
                }
                s.actions.push_back ([this, checks, k, c] {
                    auto& a = (*checks)[k];
                    for (auto* p : plugin->getParameters())
                        if (p->getName (64) == c.name)
                            a.param = p;
                    if (a.param == nullptr)
                        return;
                    const auto pt = c.blend >= 0 ? blendPoint (attribute (sessionNow(), "preset"), c.blend) : c.centre.translated (0.0f, c.pressDy);
                    a.def = a.param->getDefaultValue();
                    a.start = a.param->getValue();
                    a.textStart = cymbalis::uitest::sliderText (*editor, at (pt.x, pt.y));
                    a.down = a.start > 0.5f;
                    if (c.inMap) // the slider: from its thumb, 100 design units towards the middle
                    {
                        const float x = kSensX0 + (kSensX1 - kSensX0) * a.start, dx = a.down ? -100.0f : 100.0f;
                        cymbalis::uitest::drag (*editor, at (x, pt.y), at (x + dx, pt.y));
                        return;
                    }
                    if (c.blend >= 0) // a Blend Position control: from the middle of its travel, 40 design units along it
                    {
                        const float up = c.blend == 0 ? -40.0f : 40.0f;
                        cymbalis::uitest::drag (*editor, at (pt.x, pt.y), at (pt.x + (a.down ? -up : up), pt.y));
                        return;
                    }
                    const float dy = a.down ? 40.0f : -40.0f; // design units: 40 / 300 of the knob's range
                    cymbalis::uitest::drag (*editor, at (pt.x, pt.y), at (pt.x, pt.y + dy));
                });
                s.actions.push_back ([this, checks, k, c] {
                    auto& a = (*checks)[k];
                    if (a.param == nullptr)
                        return;
                    const auto pt = c.blend >= 0 ? blendPoint (attribute (sessionNow(), "preset"), c.blend) : c.centre.translated (0.0f, c.pressDy);
                    a.dragged = a.param->getValue();
                    a.textDragged = cymbalis::uitest::sliderText (*editor, at (pt.x, pt.y));
                    cymbalis::uitest::doubleClick (*editor, at (pt.x, pt.y));
                });
                s.actions.push_back ([this, checks, k, c] {
                    auto& a = (*checks)[k];
                    if (a.param == nullptr)
                        return;
                    const auto pt = c.blend >= 0 ? blendPoint (attribute (sessionNow(), "preset"), c.blend) : c.centre.translated (0.0f, c.pressDy);
                    a.reset = a.param->getValue();
                    a.textReset = cymbalis::uitest::sliderText (*editor, at (pt.x, pt.y));
                    a.target = a.def > 0.5f ? 0.25f : 0.75f;
                    a.param->setValueNotifyingHost (a.target);
                });
                s.actions.push_back ([this, checks, k, c] {
                    auto& a = (*checks)[k];
                    if (a.param == nullptr)
                        return;
                    const auto pt = c.blend >= 0 ? blendPoint (attribute (sessionNow(), "preset"), c.blend) : c.centre.translated (0.0f, c.pressDy);
                    a.automated = a.param->getValue();
                    a.textAutomated = cymbalis::uitest::sliderText (*editor, at (pt.x, pt.y));
                    a.param->setValueNotifyingHost (a.def);
                });
                s.actions.push_back ([this, checks, k, c] {
                    auto& a = (*checks)[k];
                    if (a.param == nullptr)
                        return;
                    const auto pt = c.blend >= 0 ? blendPoint (attribute (sessionNow(), "preset"), c.blend) : c.centre.translated (0.0f, c.pressDy);
                    a.restored = a.param->getValue();
                    a.textRestored = cymbalis::uitest::sliderText (*editor, at (pt.x, pt.y));
                });
                if (c.inMap) // close it again
                {
                    s.actions.push_back (click (199.0f, 543.0f));
                    s.actions.push_back (wait);
                }
            }
            s.key = "the knobs, the blend controls and the slider";
            s.expected = "followed";
            s.probe = [checks] {
                juce::String wrong;
                for (size_t k = 0; k < checks->size(); ++k)
                {
                    const auto& a = (*checks)[k];
                    const juce::String knob = kArcKnobs[k].name;
                    if (a.param == nullptr)
                    {
                        wrong << " no parameter \"" << knob << "\";";
                        continue;
                    }
                    auto shown = [] (float v, const juce::String& t) { return juce::String (v, 3) + " \"" + t + "\""; };
                    std::printf ("      %s: %s | drag %s %s | double-click %s | automation %s | back %s\n", knob.toRawUTF8(),
                                 shown (a.start, a.textStart).toRawUTF8(), a.down ? "down" : "up",
                                 shown (a.dragged, a.textDragged).toRawUTF8(), shown (a.reset, a.textReset).toRawUTF8(),
                                 shown (a.automated, a.textAutomated).toRawUTF8(), shown (a.restored, a.textRestored).toRawUTF8());
                    auto near = [] (float x, float y) { return std::abs (x - y) < 0.002f; };
                    auto readable = [] (const juce::String& t) { return t.isNotEmpty() && ! t.startsWith ("no "); };
                    if (! readable (a.textStart))
                        wrong << " " << knob << ": its value not readable (" << a.textStart << ");";
                    const float moved = a.dragged - a.start;
                    if ((a.down ? -moved : moved) < 0.05f || a.textDragged == a.textStart)
                        wrong << " " << knob << ": the drag did not move it;";
                    if (! near (a.reset, a.def) || a.textReset == a.textDragged || (near (a.start, a.def) && a.textReset != a.textStart))
                        wrong << " " << knob << ": the double-click did not return it to its default;";
                    if (! near (a.automated, a.target) || a.textAutomated == a.textReset)
                        wrong << " " << knob << ": the automation did not move it;";
                    if (! near (a.restored, a.def) || a.textRestored != a.textReset)
                        wrong << " " << knob << ": the automation back to its default did not move it back;";
                }
                return wrong.isEmpty() ? juce::String ("followed") : "not followed:" + wrong;
            };
        }
        else if (name == "panwidth")
        {
            // WIDTH inside PAN (docs/UI_SPEC.md section 9, "WIDTH"; since 2026-12-27), on the CYMBAL page: a drag up 75
            // design units from PAN's centre sets WIDTH 150 % (300 units the whole 0 .. 200 %), saved in the session as
            // width="1.50", and leaves Pan; a double-click there puts it back at 100 % (no width saved). Pan's own drag
            // and double-click, outside the rings, are the arcs step's.
            struct WidthCheck
            {
                juce::String before, dragged, reset;
                float panBefore = -1.0f, panAfter = -2.0f;
            };
            auto r = std::make_shared<WidthCheck>();
            auto panValue = [this] {
                for (auto* p : plugin->getParameters())
                    if (p->getName (64) == "Pan")
                        return p->getValue();
                return -1.0f;
            };
            s.actions.push_back ([this, r, panValue] {
                r->before = attribute (sessionNow(), "width");
                r->panBefore = panValue();
                cymbalis::uitest::drag (*editor, at (1350.0f, 881.0f), at (1350.0f, 806.0f));
            });
            s.actions.push_back ([this, r, panValue] {
                r->dragged = attribute (sessionNow(), "width");
                r->panAfter = panValue();
                cymbalis::uitest::doubleClick (*editor, at (1350.0f, 881.0f));
            });
            s.actions.push_back ([this, r] { r->reset = attribute (sessionNow(), "width"); });
            s.key = "WIDTH inside PAN";
            s.expected = "150 %, Pan left, back to 100 %";
            s.probe = [r] {
                std::printf ("      width saved: before \"%s\", after the drag \"%s\", after the double-click \"%s\"; Pan %.3f -> %.3f\n",
                             r->before.toRawUTF8(), r->dragged.toRawUTF8(), r->reset.toRawUTF8(), (double) r->panBefore, (double) r->panAfter);
                const bool ok = r->before.isEmpty() && r->dragged == "1.50" && std::abs (r->panAfter - r->panBefore) < 1.0e-6f
                                && r->reset.isEmpty();
                return ok ? juce::String ("150 %, Pan left, back to 100 %")
                          : "width \"" + r->before + "\" -> \"" + r->dragged + "\" -> \"" + r->reset + "\", Pan "
                                + juce::String (r->panBefore, 3) + " -> " + juce::String (r->panAfter, 3);
            };
        }
        else if (name == "wheeltuning")
        {
            // Down the TUNING page in steps, over the value rows' names (30 % of the width),
            // sliders (55 %) and numeric boxes (91 %); the band rows' sliders span the width. Each
            // turn scrolls the list on, so the rows under the pointer change.
            s.actions.push_back ([this] {
                before = snapshot();
                wheelError = {};
            });
            for (int i = 0; i < 16; ++i)
                s.actions.push_back ([this, i] {
                    for (float fx : { 0.3f, 0.55f, 0.91f })
                        for (float fy = 0.2f + 0.01f * (float) i; fy < 0.97f; fy += 0.16f)
                            wheelError += cymbalis::uitest::wheelTuning (*editor, fx, fy);
                });
            s.actions.push_back (wait);
            s.key = "after the wheel";
            s.expected = "unchanged";
            s.probe = [this] { return unchanged(); };
        }
        else if (name == "voice")
        {
            s.actions = { [this] { actionError = cymbalis::uitest::clickTuningSlider (*editor, "EDGE VOICE FROM BOW", 0.25f); },
                          wait, wait };
            s.key = "edge_voice_from_bow";
            s.expected = "moved";
            s.probe = [this] {
                if (actionError.isNotEmpty())
                    return actionError;
                const auto t = currentTuning (sessionNow());
                const auto& v = t["effective"]["cymbal"]["edge_voice_from_bow"];
                if (v.isVoid())
                    return juce::String ("no edge_voice_from_bow in the preset's tuning");
                std::printf ("      edge_voice_from_bow %s %%\n", v.toString().toRawUTF8());
                return (double) v > 10.0 && (double) v < 60.0 ? juce::String ("moved") : "at " + v.toString();
            };
        }
        else if (name == "clickweights")
        {
            // The first articulation's rows come first in the list (scrollToShow starts at the top).
            for (const char* row : { "STICK CLICK bow weight", "STICK CLICK bell weight", "STICK CLICK edge weight" })
            {
                s.actions.push_back ([this, row] {
                    if (actionError.isEmpty())
                        actionError = cymbalis::uitest::clickTuningSlider (*editor, row, 0.25f);
                });
                s.actions.push_back (wait);
            }
            s.actions.push_back (wait);
            s.key = "stick click weights";
            s.expected = "moved";
            s.probe = [this] {
                if (actionError.isNotEmpty())
                    return actionError;
                const auto t = currentTuning (sessionNow());
                auto* arts = t["effective"]["articulations"].getDynamicObject();
                if (arts == nullptr || arts->getProperties().isEmpty())
                    return juce::String ("no articulations in the preset's tuning");
                const auto first = arts->getProperties().getName (0).toString();
                const auto& a = arts->getProperties().getValueAt (0);
                juce::String values;
                bool moved = true;
                for (const char* key : { "stick_bow_weight", "stick_bell_weight", "stick_edge_weight" })
                {
                    const auto& v = a[key];
                    values << " " << key << " " << v.toString();
                    moved = moved && ! v.isVoid() && (double) v > 0.1 && (double) v < 0.6;
                }
                std::printf ("      %s:%s\n", first.toRawUTF8(), values.toRawUTF8());
                return moved ? juce::String ("moved") : first + ":" + values;
            };
        }
        else if (name == "hitvariation")
        {
            s.actions = { [this] {
                             hitBefore = currentTuning (sessionNow())["effective"]["cymbal"]["hit_variation"];
                             actionError = cymbalis::uitest::clickTuningButton (*editor, "HIT VARIATION (off: every strike plays as without it)", true);
                         },
                          wait,
                          [this] {
                              if (actionError.isEmpty())
                                  actionError = cymbalis::uitest::clickTuningSlider (*editor, "POSITION SPREAD", 0.5f);
                          },
                          wait,
                          [this] {
                              if (actionError.isEmpty())
                                  actionError = cymbalis::uitest::clickTuningSlider (*editor, "VELOCITY SPREAD", 0.5f);
                          },
                          wait, wait };
            s.key = "hit variation";
            s.expected = "moved";
            s.probe = [this] {
                if (actionError.isNotEmpty())
                    return actionError;
                if (! hitBefore.isBool())
                    return juce::String ("no hit_variation in the preset's tuning before the clicks");
                const auto c = currentTuning (sessionNow())["effective"]["cymbal"];
                const auto& on = c["hit_variation"];
                const auto& ps = c["hit_position_spread"];
                const auto& vs = c["hit_velocity_spread_pct"];
                const auto values = "hit_variation " + hitBefore.toString() + " -> " + on.toString() + ", hit_position_spread "
                                    + ps.toString() + ", hit_velocity_spread_pct " + vs.toString();
                std::printf ("      %s\n", values.toRawUTF8());
                const bool moved = on.isBool() && (bool) on != (bool) hitBefore && ! ps.isVoid() && (double) ps > 0.06
                                   && (double) ps <= 0.15 && ! vs.isVoid() && (double) vs > 6.0 && (double) vs <= 15.0;
                return moved ? juce::String ("moved") : values;
            };
        }
        else if (name == "hitscatter")
        {
            static constexpr const char* keys[] = { "hit_scatter_in", "plate_thickness_mm", "hit_brightness_spread_db" };
            s.actions = { [this] { actionError = cymbalis::uitest::clickTuningSlider (*editor, "STICK SCATTER", 0.5f); },
                          wait,
                          [this] {
                              if (actionError.isEmpty())
                                  actionError = cymbalis::uitest::clickTuningSlider (*editor, "PLATE THICKNESS", 0.5f);
                          },
                          wait,
                          [this] {
                              if (actionError.isEmpty())
                                  actionError = cymbalis::uitest::clickTuningSlider (*editor, "BRIGHTNESS SPREAD", 0.5f);
                          },
                          wait, wait };
            s.key = "hit scatter";
            s.expected = "moved";
            s.probe = [this] {
                scatterSaved = juce::var();
                if (actionError.isNotEmpty())
                    return actionError;
                const auto c = currentTuning (sessionNow())["effective"]["cymbal"];
                juce::String values;
                for (const char* key : keys)
                    values << " " << key << " " << c[key].toString();
                std::printf ("     %s\n", values.toRawUTF8());
                const double lo[] = { 0.6, 1.3, 0.6 }, hi[] = { 2.0, 3.0, 2.0 };
                bool moved = true;
                for (int i = 0; i < 3; ++i)
                    moved = moved && ! c[keys[i]].isVoid() && (double) c[keys[i]] > lo[i] && (double) c[keys[i]] <= hi[i];
                if (! moved)
                    return values.trimStart();
                auto* want = new juce::DynamicObject(); // for the next savetuning: the file's cymbal block holds these
                for (const char* key : keys)
                    want->setProperty (key, c[key]);
                scatterSaved = juce::var (want);
                return juce::String ("moved");
            };
        }
        else if (name == "velrange")
        {
            // VELOCITY RANGE: the first row (the preset's first articulation) halfway along. The session's tuning then holds
            // velocity_range_db on that articulation only, on a 0.1 dB step: the writer leaves it out where it is 0.
            s.actions = { [this] { actionError = cymbalis::uitest::clickTuningSlider (*editor, "Velocity range", 0.5f); }, wait, wait };
            s.key = "VELOCITY RANGE";
            s.expected = "moved, on the first articulation only";
            s.probe = [this] {
                if (actionError.isNotEmpty())
                    return actionError;
                const auto t = currentTuning (sessionNow()); // held here: arts points into it
                auto* arts = t["effective"]["articulations"].getDynamicObject();
                if (arts == nullptr || arts->getProperties().isEmpty())
                    return juce::String ("no tuning in the session");
                const auto firstArticulation = arts->getProperties().getName (0).toString();
                juce::StringArray with;
                double first = -1.0;
                for (const auto& p : arts->getProperties())
                    if (const auto& v = p.value["velocity_range_db"]; ! v.isVoid())
                    {
                        with.add (p.name.toString());
                        if (first < 0.0)
                            first = (double) v;
                    }
                std::printf ("      %s: VELOCITY RANGE on %s; the first %.2f dB\n", attribute (sessionNow(), "preset").toRawUTF8(),
                             with.joinIntoString (", ").toRawUTF8(), first);
                if (with.joinIntoString (", ") != firstArticulation)
                    return "on " + with.joinIntoString (", ");
                if (std::abs (first * 10.0 - std::round (first * 10.0)) > 1e-6)
                    return "not on a 0.1 dB step: " + juce::String (first, 6);
                return first > 3.0 && first < 15.0 ? juce::String ("moved, on the first articulation only") : "the first at " + juce::String (first);
            };
        }
        else if (name == "swellamount")
        {
            // EDGE SWELL amount: the first row (the first articulation with the swell) halfway along, from the bake's 100 %.
            // The session's tuning then holds the six keys on every articulation whose amount isn't 0, that one's amount
            // moved to a whole percent.
            s.actions = { [this] { actionError = cymbalis::uitest::clickTuningSlider (*editor, "EDGE SWELL amount", 0.5f); }, wait, wait };
            s.key = "EDGE SWELL amount";
            s.expected = "moved, on whole percents, with its six keys";
            s.probe = [this] {
                if (actionError.isNotEmpty())
                    return actionError;
                const auto t = currentTuning (sessionNow());
                auto* arts = t["effective"]["articulations"].getDynamicObject();
                if (arts == nullptr || arts->getProperties().isEmpty())
                    return juce::String ("no tuning in the session");
                const char* const keys[] = { cymbalis::kSwellAmountKey, cymbalis::kSwellFromKey, cymbalis::kSwellStartKey,
                                             cymbalis::kSwellEndKey,    cymbalis::kSwellLevelKey, cymbalis::kSwellCapKey };
                juce::StringArray moved, all;
                juce::String wrong;
                for (const auto& p : arts->getProperties())
                {
                    const auto& amount = p.value[keys[0]];
                    if (amount.isVoid())
                        continue;
                    all.add (p.name.toString() + " " + juce::String ((double) amount, 0) + " %");
                    for (const char* k : keys)
                        if (p.value[k].isVoid())
                            wrong << " " << p.name.toString() << " without " << k << ";";
                    const double a = (double) amount;
                    if (std::abs (a - std::round (a)) > 1e-9)
                        wrong << " " << p.name.toString() << " at " << juce::String (a, 6) << " %;";
                    if (std::abs (a - 100.0) > 1e-9)
                        moved.add (p.name.toString());
                }
                std::printf ("      %s: EDGE SWELL amount on %s\n", attribute (sessionNow(), "preset").toRawUTF8(),
                             all.joinIntoString (", ").toRawUTF8());
                if (wrong.isNotEmpty())
                    return wrong.trim();
                if (moved.size() != 1)
                    return "moved on " + juce::String (moved.size()) + " articulations (" + all.joinIntoString (", ") + ")";
                const double a = (double) arts->getProperty (moved[0])[keys[0]];
                return a > 20.0 && a < 90.0 ? juce::String ("moved, on whole percents, with its six keys") : moved[0] + " at " + juce::String (a) + " %";
            };
        }
        else if (name == "blendswell")
        {
            // On a splash (UI_SPEC section 3): Blend Position 1 hidden, Blend Position 2 (EDGE SWELL) shown. Its drag and
            // double-click must each move the parameter and the value the knob shows, as the arcs step does.
            auto st = std::make_shared<ArcCheck>();
            const auto two = kArcKnobs[3];
            const auto point = [this] (int i) { return blendPoint (attribute (sessionNow(), "preset"), i); };
            s.actions = { [this, st, two, point] {
                             for (auto* p : plugin->getParameters())
                                 if (p->getName (64) == two.name)
                                     st->param = p;
                             if (st->param == nullptr)
                                 return;
                             const auto pt = point (1);
                             st->def = st->param->getDefaultValue();
                             st->start = st->param->getValue();
                             st->textStart = cymbalis::uitest::sliderText (*editor, at (pt.x, pt.y));
                             cymbalis::uitest::drag (*editor, at (pt.x, pt.y), at (pt.x + 40.0f, pt.y)); // out towards the edge
                         },
                          [this, st, point] {
                              if (st->param == nullptr)
                                  return;
                              const auto pt = point (1);
                              st->dragged = st->param->getValue();
                              st->textDragged = cymbalis::uitest::sliderText (*editor, at (pt.x, pt.y));
                              cymbalis::uitest::doubleClick (*editor, at (pt.x, pt.y));
                          },
                          [this, st, point] {
                              if (st->param == nullptr)
                                  return;
                              st->reset = st->param->getValue();
                              st->textReset = cymbalis::uitest::sliderText (*editor, at (point (1).x, point (1).y));
                          } };
            s.key = "Blend Position knobs on a splash";
            s.expected = "1 hidden, 2 shown and moved";
            s.probe = [this, st] {
                const auto p1 = blendPoint (attribute (sessionNow(), "preset"), 0);
                const auto one = cymbalis::uitest::sliderText (*editor, at (p1.x, p1.y));
                std::printf ("      %s: Blend Position 1 \"%s\"; 2 %.3f \"%s\", dragged %.3f \"%s\", double-click %.3f \"%s\"\n",
                             attribute (sessionNow(), "preset").toRawUTF8(), one.toRawUTF8(), st->start, st->textStart.toRawUTF8(),
                             st->dragged, st->textDragged.toRawUTF8(), st->reset, st->textReset.toRawUTF8());
                if (one != "no slider at the point")
                    return "Blend Position 1: " + one;
                if (st->param == nullptr)
                    return juce::String ("no parameter \"Blend Position 2\"");
                if (st->textStart.isEmpty() || st->textStart.startsWith ("no "))
                    return "Blend Position 2: " + st->textStart;
                if (st->dragged - st->start < 0.05f || st->textDragged == st->textStart)
                    return "the drag did not move it (" + juce::String (st->start, 3) + " to " + juce::String (st->dragged, 3) + ")";
                if (std::abs (st->reset - st->def) > 0.002f || st->textReset == st->textDragged)
                    return "the double-click left it at " + juce::String (st->reset, 3);
                return juce::String ("1 hidden, 2 shown and moved");
            };
        }
        else if (name == "spacedstereo")
        {
            // SPACED STEREO (a test): its key in the preset's tuning, in both blocks: "absent", "on", "off", or what each holds.
            auto spacedNow = [this] {
                const auto t = currentTuning (sessionNow());
                if (t.isVoid()) // the preset as baked: the session stores no tuning for it
                    return juce::String ("no stored tuning");
                const auto& c = t["cymbal"][cymbalis::kSpacedStereoKey];
                const auto& e = t["effective"]["cymbal"][cymbalis::kSpacedStereoKey];
                if (c.isVoid() && e.isVoid())
                    return juce::String ("absent");
                if (c.isBool() && (bool) c && e.isBool() && (bool) e)
                    return juce::String ("on");
                if (c.isBool() && ! (bool) c && e.isBool() && ! (bool) e)
                    return juce::String ("off");
                return "cymbal " + (c.isVoid() ? juce::String ("absent") : c.toString()) + " / effective "
                       + (e.isVoid() ? juce::String ("absent") : e.toString());
            };
            static const juce::String row = "SPACED STEREO (Test: each tone gets a fixed left/right phase difference set by the "
                                            "cymbal's size, as a spaced pair of mics hears it; levels stay. Default on; off = the old behaviour.)";
            s.actions = { [this, spacedNow] {
                             spacedSeen = spacedNow();
                             actionError = cymbalis::uitest::clickTuningButton (*editor, row, true);
                         },
                          wait, wait,
                          [this, spacedNow] {
                              spacedSeen += ", " + spacedNow();
                              if (actionError.isEmpty())
                                  actionError = cymbalis::uitest::clickTuningButton (*editor, row, true);
                          },
                          wait, wait };
            s.key = "spaced stereo";
            s.expected = "on, off, on";
            s.probe = [this, spacedNow] {
                if (actionError.isNotEmpty())
                    return actionError;
                return spacedSeen + ", " + spacedNow();
            };
        }
        else if (name == "fixedphases")
        {
            // FIXED PHASES (a test): its key in the preset's tuning, both blocks: "absent", "on", "off", or what each holds.
            auto fixedNow = [this] {
                const auto t = currentTuning (sessionNow());
                if (t.isVoid()) // the preset as baked: the session stores no tuning for it
                    return juce::String ("no stored tuning");
                const auto& c = t["cymbal"][cymbalis::kFixedPhasesKey];
                const auto& e = t["effective"]["cymbal"][cymbalis::kFixedPhasesKey];
                if (c.isVoid() && e.isVoid())
                    return juce::String ("absent");
                if (c.isBool() && (bool) c && e.isBool() && (bool) e)
                    return juce::String ("on");
                if (c.isBool() && ! (bool) c && e.isBool() && ! (bool) e)
                    return juce::String ("off");
                return "cymbal " + (c.isVoid() ? juce::String ("absent") : c.toString()) + " / effective "
                       + (e.isVoid() ? juce::String ("absent") : e.toString());
            };
            static const juce::String row = "FIXED PHASES (Test: every strike starts each mode at the same phase, so repeated "
                                            "hits keep their stereo image. Default on; off = the old behaviour.)";
            s.actions = { [this, fixedNow] {
                             fixedSeen = fixedNow();
                             actionError = cymbalis::uitest::clickTuningButton (*editor, row, true);
                         },
                          wait, wait,
                          [this, fixedNow] {
                              fixedSeen += ", " + fixedNow();
                              if (actionError.isEmpty())
                                  actionError = cymbalis::uitest::clickTuningButton (*editor, row, true);
                          },
                          wait, wait };
            s.key = "fixed phases";
            s.expected = "on, off, on";
            s.probe = [this, fixedNow] {
                if (actionError.isNotEmpty())
                    return actionError;
                return fixedSeen + ", " + fixedNow();
            };
        }
        else if (name == "profile")
        {
            s.actions = { [this] { actionError = cymbalis::uitest::clickTuningButton (*editor, "NOVA SHOULDER PROFILE", true); },
                          wait, wait };
            s.key = "bow_shoulder";
            s.expected = "bow profile";
            s.probe = [this] {
                if (actionError.isNotEmpty())
                    return actionError;
                const auto a = currentTuning (sessionNow())["effective"]["articulations"]["bow_shoulder"];
                const auto& p = cymbalis::tuning::kNovaShoulderBow;
                auto same = [] (const juce::var& v, const std::array<double, cymbalis::kExcitationBands>& want) {
                    const auto* arr = v.getArray();
                    if (arr == nullptr || arr->size() != (int) want.size())
                        return false;
                    for (int j = 0; j < arr->size(); ++j)
                        if (std::abs ((double) (*arr)[j] - want[(size_t) j]) > 1e-9)
                            return false;
                    return true;
                };
                const bool bands = same (a["band_gains_db"], p.bandDb), attack = same (a["attack_band_gains_db"], p.attackDb),
                           soft = same (a["attack_band_gains_db_soft"], p.attackDb);
                const bool time = ! a["attack_time_ms"].isVoid() && std::abs ((double) a["attack_time_ms"] - p.attackMs) < 1e-9;
                std::printf ("      bow_shoulder: band gains %s, attack gains %s / %s, attack time %s ms\n", bands ? "bow profile" : "other",
                             attack ? "bow profile" : "other", soft ? "bow profile" : "other", a["attack_time_ms"].toString().toRawUTF8());
                return bands && attack && soft && time ? juce::String ("bow profile") : juce::String ("not the bow profile");
            };
        }
        else if (name == "ptprofile" || name == "azprofile" || name == "c18profile" || name == "hhprofile")
        {
            s.actions = { [this] {
                             actionError = cymbalis::uitest::clickTuningButtonBeside (*editor, "Band gains, attack gains and time: Nova's bell",
                                                                                      "NOVA SHOULDER PROFILE");
                         },
                          wait,
                          [this] {
                              if (actionError.isEmpty())
                                  actionError = cymbalis::uitest::clickTuningButtonBeside (*editor, "Band gains, attack gains and time: Nova's bow",
                                                                                           "NOVA SHOULDER PROFILE");
                          },
                          wait, wait };
            s.key = "bell_shoulder, bow_shoulder";
            s.expected = "bell and bow profiles";
            s.probe = [this] {
                if (actionError.isNotEmpty())
                    return actionError;
                const auto arts = currentTuning (sessionNow())["effective"]["articulations"];
                auto same = [] (const juce::var& v, const std::array<double, cymbalis::kExcitationBands>& want) {
                    const auto* arr = v.getArray();
                    if (arr == nullptr || arr->size() != (int) want.size())
                        return false;
                    for (int j = 0; j < arr->size(); ++j)
                        if (std::abs ((double) (*arr)[j] - want[(size_t) j]) > 1e-9)
                            return false;
                    return true;
                };
                auto has = [&] (const char* id, const cymbalis::tuning::NovaShoulderProfile& p) {
                    const auto a = arts[id];
                    const bool bands = same (a["band_gains_db"], p.bandDb), attack = same (a["attack_band_gains_db"], p.attackDb),
                               soft = same (a["attack_band_gains_db_soft"], p.attackDb);
                    const bool time = ! a["attack_time_ms"].isVoid() && std::abs ((double) a["attack_time_ms"] - p.attackMs) < 1e-9;
                    std::printf ("      %s: band gains %s, attack gains %s / %s, attack time %s ms\n", id, bands ? p.name : "other",
                                 attack ? p.name : "other", soft ? p.name : "other", a["attack_time_ms"].toString().toRawUTF8());
                    return bands && attack && soft && time;
                };
                const bool bell = has ("bell_shoulder", cymbalis::tuning::kNovaShoulderBell);
                const bool bow = has ("bow_shoulder", cymbalis::tuning::kNovaShoulderBow);
                return bell && bow ? juce::String ("bell and bow profiles") : juce::String ("not the profiles");
            };
        }
        else if (name == "noprofile")
        {
            s.actions = { [this] { actionError = cymbalis::uitest::tuningShows (*editor, "NOVA SHOULDER PROFILE"); }, wait };
            s.key = "NOVA SHOULDER PROFILE";
            s.expected = "none";
            s.probe = [this] { return actionError; };
        }
        else if (name == "savetuning")
        {
            // The panel answers asynchronously: wait for the file (up to about 10 s), with the
            // stand-in panels in place until then.
            auto waited = std::make_shared<int> (0);
            s.actions = { [this] {
                             tuningFile().deleteFile();
                             cymbalis::uitest::answerFilePanels (tuningFile());
                             actionError = cymbalis::uitest::clickTuningButton (*editor, "SAVE...", false);
                         },
                          waitUntil ([this] { return actionError.isNotEmpty() || tuningFile().existsAsFile(); }, 30, waited), wait };
            s.key = "tuning file";
            s.expected = "saved";
            s.probe = [this, waited] {
                cymbalis::uitest::endFilePanels();
                std::printf ("      the file after %d tick(s) of 350 ms\n", *waited);
                if (actionError.isNotEmpty())
                    return actionError;
                if (! tuningFile().existsAsFile())
                    return juce::String ("no file written");
                const auto saved = juce::JSON::parse (tuningFile());
                const auto now = currentTuning (sessionNow());
                if (now.isVoid() || saved["preset"] != now["preset"]
                    || juce::JSON::toString (saved["effective"]) != juce::JSON::toString (now["effective"]))
                    return juce::String ("the file differs from the session's tuning");
                if (auto* want = scatterSaved.getDynamicObject()) // after hitscatter: its three keys in the file
                {
                    const auto c = saved["cymbal"];
                    for (const auto& p : want->getProperties())
                    {
                        std::printf ("      file %s %s\n", p.name.toString().toRawUTF8(), c[p.name].toString().toRawUTF8());
                        if (c[p.name].isVoid() || std::abs ((double) c[p.name] - (double) p.value) > 1e-9)
                            return "the file's cymbal block has " + p.name.toString() + " " + c[p.name].toString() + ", not "
                                   + p.value.toString();
                    }
                    scatterSaved = juce::var();
                }
                return juce::String ("saved");
            };
        }
        else if (name == "loadtuning")
        {
            // As savetuning: wait for the file's tuning to arrive (up to about 10 s).
            auto waited = std::make_shared<int> (0);
            auto loaded = [this] {
                const auto now = currentTuning (sessionNow());
                return ! now.isVoid()
                       && juce::JSON::toString (juce::JSON::parse (tuningFile())["effective"]) == juce::JSON::toString (now["effective"]);
            };
            s.actions = { [this] { actionError = cymbalis::uitest::clickTuningButton (*editor, "RESET ALL", false); },
                          wait,
                          [this] {
                              // RESET ALL: the preset's tuning is its bake's again, so the session has none.
                              if (actionError.isEmpty() && ! currentTuning (sessionNow()).isVoid())
                                  actionError = "RESET ALL left the preset's tuning";
                              if (actionError.isNotEmpty())
                                  return;
                              cymbalis::uitest::answerFilePanels (tuningFile());
                              actionError = cymbalis::uitest::clickTuningButton (*editor, "LOAD...", false);
                          },
                          waitUntil ([this, loaded] { return actionError.isNotEmpty() || loaded(); }, 30, waited), wait };
            s.key = "tuning";
            s.expected = "loaded";
            s.probe = [this, waited] {
                cymbalis::uitest::endFilePanels();
                std::printf ("      the tuning after %d tick(s) of 350 ms\n", *waited);
                if (actionError.isNotEmpty())
                    return actionError;
                const auto saved = juce::JSON::parse (tuningFile());
                const auto now = currentTuning (sessionNow());
                if (now.isVoid() || juce::JSON::toString (saved["effective"]) != juce::JSON::toString (now["effective"]))
                    return juce::String ("the session's tuning is not the file's");
                return juce::String ("loaded");
            };
        }
        else if (name == "nova" || name == "stine")
        {
            // The list below the CYMBAL box; 20" MEDIUM NOVA RIDE is its first row, 20" THIN FLAT RIDE
            // its second.
            const float row = name == "nova" ? 0.0f : 1.0f;
            s.actions = { click (199.0f, 402.0f), wait, click (199.0f, 433.0f + 4.0f + 8.0f + row * 32.0f + 16.0f), wait };
            s.key = "preset";
            s.expected = name == "nova" ? "nova_ride" : "stine_flat_ride";
        }
        else if (name == "preset")
        {
            // List below the CYMBAL box (61, 371, 277 x 62): 4 units down, inset 8, rows of 32 (40 until 2026-12-15).
            s.actions = { click (199.0f, 402.0f), wait, click (199.0f, 433.0f + 4.0f + 8.0f + 2.0f * 32.0f + 16.0f), wait };
            s.key = "preset";
            s.expected = "hammered_thin_ride";
        }
        else if (name == "swish")
        {
            // The same list; 22" SWISH is its fifth row (fourth until 20" HEAVY EARTH RIDE joined the 20" rides, 2026-12-22).
            s.actions = { click (199.0f, 402.0f), wait, click (199.0f, 433.0f + 4.0f + 8.0f + 4.0f * 32.0f + 16.0f), wait };
            s.key = "preset";
            s.expected = "swish";
        }
        else if (name == "raven")
        {
            // The same list; 22" RAVEN MEDIUM-THIN RIDE is its sixth row (fifth until 2026-12-22).
            s.actions = { click (199.0f, 402.0f), wait, click (199.0f, 433.0f + 4.0f + 8.0f + 5.0f * 32.0f + 16.0f), wait };
            s.key = "preset";
            s.expected = "raven";
        }
        else if (name == "hihat")
        {
            // The same list; 14" HI HATS is its tenth row (ninth until 2026-12-22).
            s.actions = { click (199.0f, 402.0f), wait, click (199.0f, 433.0f + 4.0f + 8.0f + 9.0f * 32.0f + 16.0f), wait };
            s.key = "preset";
            s.expected = "hihat";
        }
        else if (name == "opensize")
        {
            s.actions = { wait };
            s.key = "editor size";
            s.expected = "as the rule";
            s.probe = [this] {
                // The rule (user area -> opening width) on displays from small to large.
                struct Case { int areaWidth, areaHeight, width; };
                const Case cases[] = { { 2560, 1415, 1104 }, { 1680, 1050, 1104 }, { 1512, 945, 1104 },
                                       { 1440, 875, 1013 }, { 1100, 1200, 1060 }, { 1024, 743, 960 } };
                for (const auto& c : cases)
                {
                    const int w = cymbalis::ui::editorOpeningWidth (c.areaWidth, c.areaHeight, 1536);
                    if (w != c.width)
                        return "the rule gives " + juce::String (w) + " for a " + juce::String (c.areaWidth) + " x "
                               + juce::String (c.areaHeight) + " user area, not " + juce::String (c.width);
                }
                const auto* d = juce::Desktop::getInstance().getDisplays().getPrimaryDisplay();
                if (d == nullptr)
                    return juce::String ("no primary display");
                const int w = cymbalis::ui::editorOpeningWidth (d->userArea.getWidth(), d->userArea.getHeight(), 1536);
                const auto expected = juce::String (w) + "x" + juce::String (cymbalis::ui::editorHeightFor (w));
                const auto session = sessionNow();
                const auto saved = attribute (session, "editorWidth") + "x" + attribute (session, "editorHeight");
                std::printf ("      user area %d x %d: expected %s; the editor %s, the session %s\n", d->userArea.getWidth(),
                             d->userArea.getHeight(), expected.toRawUTF8(), sizeText().toRawUTF8(), saved.toRawUTF8());
                // The session holds the size once the editor has been resized; an editor that opens at the
                // minimum (a small screen's opening size) already has it from its resize limits, so its
                // session holds none yet (0 x 0: the opening size again).
                return sizeText() == expected && (saved == expected || saved == "0x0")
                           ? juce::String ("as the rule")
                           : "the editor " + sizeText() + ", the session " + saved + ", not " + expected;
            };
        }
        else if (name == "dragsize")
        {
            // Every drag is on the editor as the test opened it, pressed on its corner at the opening
            // size, which a small screen still shows (the runner's 1024 x 768 at 960 x 640): an editor
            // dragged larger runs off it, so the second press comes after the first drag has ended at
            // the minimum. Each size is the plugin's own record of its editor (the session's
            // editorWidth and editorHeight, set as it resizes), the same in either host.
            auto sizes = std::make_shared<juce::StringArray>();
            auto corner = std::make_shared<juce::Point<float>>();
            const auto read = [this, sizes] { sizes->add (sessionSizeText()); };
            const auto pressCorner = [this, corner] {
                *corner = { (float) editor->getWidth() - 4.0f, (float) editor->getHeight() - 4.0f };
                cymbalis::uitest::press (*editor, *corner);
            };
            const auto dragBy = [this, corner] (juce::Point<float> fromBy, juce::Point<float> toBy) {
                return [this, corner, fromBy, toBy] { cymbalis::uitest::dragTo (*editor, *corner + fromBy, *corner + toBy); };
            };
            const auto releaseAt = [this, corner] (juce::Point<float> by) {
                return [this, corner, by] { cymbalis::uitest::release (*editor, *corner + by); };
            };
            s.actions = { [this] {
                              plugin->getStateInformation (*sizeBefore);
                              sizeBeforeText = sizeText();
                          },
                          pressCorner, dragBy ({ 0.0f, 0.0f }, { 150.0f, 100.0f }), wait, read,
                          dragBy ({ 150.0f, 100.0f }, { -300.0f, -200.0f }), releaseAt ({ -300.0f, -200.0f }), wait, read,
                          pressCorner, dragBy ({ 0.0f, 0.0f }, { 1200.0f, 800.0f }), releaseAt ({ 1200.0f, 800.0f }), wait, read,
                          [this] {
                              plugin->getStateInformation (*sizeSaved);
                              sizeSavedText = sessionSizeText();
                          } };
            s.key = "editor size while dragging";
            s.expected = "3:2 between the limits, 960x640, 1536x1024";
            s.probe = [this, sizes] {
                const auto all = sizes->joinIntoString (", ");
                std::printf ("      the plugin's editor: dragged out (button down) %s; on past the minimum, released %s; "
                             "pressed again, dragged far out, released %s; the host's editor now %s\n",
                             (*sizes)[0].toRawUTF8(), (*sizes)[1].toRawUTF8(), (*sizes)[2].toRawUTF8(), sizeText().toRawUTF8());
                const auto between = [] (const juce::String& wh) {
                    const int w = wh.upToFirstOccurrenceOf ("x", false, false).getIntValue();
                    const int h = wh.fromFirstOccurrenceOf ("x", false, false).getIntValue();
                    return w > 960 && w < 1536 && std::abs (2 * w - 3 * h) <= 2;
                };
                return sizes->size() == 3 && between ((*sizes)[0]) && (*sizes)[1] == "960x640" && (*sizes)[2] == "1536x1024"
                           ? juce::String ("3:2 between the limits, 960x640, 1536x1024")
                           : all;
            };
        }
        else if (name == "savedsize")
        {
            // After dragsize, which saved the state before its drags and after them (the editor at
            // 1536 x 1024): the editor closed, the state before restored and the editor opened again
            // (the size before), then the same with the state after (1536 x 1024: a saved size wins
            // over the opening size).
            auto seen = std::make_shared<juce::StringArray>();
            const auto reopenWith = [this] (std::shared_ptr<juce::MemoryBlock> state) {
                return std::vector<std::function<void()>> { [this] { closeEditor(); }, [] {},
                                                            [this, state] { plugin->setStateInformation (state->getData(), (int) state->getSize()); },
                                                            [] {}, [this] { openEditor(); }, [] {}, [] {} };
            };
            for (auto& a : reopenWith (sizeBefore))
                s.actions.push_back (a);
            s.actions.push_back ([this, seen] { seen->add (sizeText()); });
            for (auto& a : reopenWith (sizeSaved))
                s.actions.push_back (a);
            s.key = "editor reopened from the state before and after the drags";
            s.expected = "the size before, the size saved";
            s.probe = [this, seen] {
                seen->add (sizeText());
                // VST3 only. JUCE's AU wrapper gets the editor with createEditorIfNeeded(), which
                // returns the plugin's editor while it still exists, and the AU's old view (and
                // with it the old editor) outlives a close and reopen this quick: the reopened
                // editor is the old one, at its old size. VST3 builds a new editor, as a host
                // opening a saved session does; the size it opens at is the same code in both.
                if (hostIsAU)
                {
                    std::printf ("      not checked in the AU host (its reopened editor is the old one: %s, %s)\n", (*seen)[0].toRawUTF8(),
                                 seen->size() > 1 ? (*seen)[1].toRawUTF8() : "?");
                    return juce::String ("the size before, the size saved");
                }
                std::printf ("      the host's editor before the drags %s, the plugin's after them %s; reopened from the state before "
                             "%s, from the state after %s\n",
                             sizeBeforeText.toRawUTF8(), sizeSavedText.toRawUTF8(), (*seen)[0].toRawUTF8(),
                             seen->size() > 1 ? (*seen)[1].toRawUTF8() : "?");
                return seen->size() == 2 && sizeSavedText != sizeBeforeText && (*seen)[0] == sizeBeforeText && (*seen)[1] == sizeSavedText
                           ? juce::String ("the size before, the size saved")
                           : seen->joinIntoString (", ") + " (before " + sizeBeforeText + ", saved " + sizeSavedText + ")";
            };
        }
        else if (name == "stinerim")
        {
            // 20" THIN FLAT RIDE's five rows (RowsColumn.cpp kRimRowTop: CENTER 140, BOW 214, BOW2 288,
            // RIM 362, EDGE 436 since 2026-12-21, 80 apart from 140 until then; six rows 64 apart, RIM at 332 and CENTER2 at 396, until 2026-12-19): stick
            // boxes at x 1314, note boxes at x 1457, each 12 below its row's top; popups as in hihatrows.
            auto seen = std::make_shared<juce::StringArray>();
            const auto look = [this, seen] (const char* key) {
                return [this, seen, key] { seen->add (juce::String (key) + " " + attribute (sessionNow(), key)); };
            };
            const auto stickItem = [this] (float rowTop, int item) { return click (1314.0f, rowTop + 25.0f + 3.0f + 8.0f + 32.0f * (float) item + 16.0f); };
            auto stateBefore = std::make_shared<juce::String>();
            s.actions = { look ("note_RIM"),
                          click (1457.0f, 374.0f), wait, click (1420.0f, menuItemY (387.0f, 2)), wait, look ("note_RIM"),
                          click (1457.0f, 374.0f), wait, click (1420.0f, menuItemY (387.0f, 1)), wait, look ("note_RIM"),
                          [this, stateBefore] { *stateBefore = sessionNow(); },
                          // A popup opened here would take the next click (on BOW2's stick box) to close it,
                          // and BOW2 would not change.
                          click (1314.0f, 374.0f), wait,
                          [this, seen, stateBefore] {
                              // The stick box can only change the session's own attributes (its sticks
                              // and notes); a change to its Tuning children meanwhile is printed, with
                              // any other change, where the two first differ.
                              const auto now = sessionNow();
                              const bool same = sessionTag (now) == sessionTag (*stateBefore);
                              if (now != *stateBefore)
                                  std::printf ("      the session changed across the click on RIM's stick box (%s):\n      %s\n",
                                               same ? "its tunings, not its sticks or notes" : "its attributes",
                                               firstDifference (*stateBefore, now).toRawUTF8());
                              seen->add (same && ! now.contains ("stick_stine_flat_ride_RIM") ? "RIM stick nothing" : "RIM stick changed the state");
                          },
                          click (1314.0f, 300.0f), wait, stickItem (288.0f, 0), wait, look ("stick_stine_flat_ride_BOW2"),
                          click (1314.0f, 300.0f), wait, stickItem (288.0f, 1), wait, look ("stick_stine_flat_ride_BOW2"),
                          [this, seen] {
                              const double ms = playNote (65, 0.5);
                              seen->add (ms > 1e-8 ? "RIM sounds" : "RIM silent");
                              playNote (-1, 2.0);
                          } };
            s.key = "20\" THIN FLAT RIDE rows";
            s.expected = "as expected";
            s.probe = [seen] {
                const auto got = seen->joinIntoString (", ");
                std::printf ("      %s\n", got.toRawUTF8());
                return got == "note_RIM 65, note_RIM -1, note_RIM 65, RIM stick nothing, stick_stine_flat_ride_BOW2 TIP, "
                              "stick_stine_flat_ride_BOW2 SHOULDER, RIM sounds"
                           ? juce::String ("as expected")
                           : got;
            };
        }
        else if (name == "stinerows")
        {
            s.actions = { wait };
            s.key = "20\" THIN FLAT RIDE rows";
            s.expected = "played";
            s.probe = [] { return playStineRows(); };
        }
        else if (name == "darkcrashsession")
        {
            s.actions = { wait };
            s.key = "DARK CRASH 18\" session";
            s.expected = "on 20\" MEDIUM NOVA RIDE with the note";
            s.probe = [] { return reopenDarkCrashSession(); };
        }
        else if (name == "smokesession")
        {
            s.actions = { wait };
            s.key = "SMOKE FLAT RIDE session";
            s.expected = "on 20\" THIN FLAT RIDE with its sticks and note";
            s.probe = [] { return reopenSmokeSession(); };
        }
        else if (name == "hihatplay")
        {
            s.actions = { wait };
            s.key = "hi-hat";
            s.expected = "played";
            s.probe = [this] { return playHiHat(); };
        }
        else if (name == "hihatpedal")
        {
            // Each value held, then read a tick later: the editor follows the pedal on its timer.
            auto seen = std::make_shared<std::vector<std::pair<int, juce::String>>>();
            for (int value : { 0, 64, 127, 0 })
            {
                s.actions.push_back ([this, value] {
                    if (actionError.isEmpty())
                        actionError = sendPedal (value);
                });
                s.actions.push_back ([this, seen, value] {
                    seen->push_back ({ value, cymbalis::uitest::elementText (*editor, "HI-HAT") + " | "
                                                  + cymbalis::uitest::elementText (*editor, "HI-HAT PEDAL") });
                });
            }
            s.key = "hats and pedal";
            s.expected = "followed";
            s.probe = [this, seen] {
                if (actionError.isNotEmpty())
                    return actionError;
                juce::String wrong;
                for (const auto& [value, text] : *seen)
                {
                    std::printf ("      pedal CC %d: hats | pedal: %s\n", value, text.toRawUTF8());
                    const auto parts = juce::StringArray::fromTokens (text, "|", "");
                    bool ok = parts.size() == 2;
                    for (const auto& part : parts)
                    {
                        const auto t = part.trim();
                        ok = ok && t.startsWith ("open ") && std::abs (t.fromFirstOccurrenceOf ("open ", false, false).getDoubleValue() - (127 - value) / 127.0) <= 0.01;
                    }
                    if (! ok)
                        wrong << " CC " << value << ": " << text << ";";
                }
                return wrong.isEmpty() ? juce::String ("followed") : "not followed:" + wrong;
            };
        }
        else if (name == "hihatswing")
        {
            // Each hit read a tick after it (the hats draw a frame at 30 Hz while a hit moves them).
            auto seen = std::make_shared<juce::StringArray>();
            const auto read = [this, seen] { seen->add (cymbalis::uitest::elementText (*editor, "HI-HAT")); };
            const auto act = [this] (std::function<juce::String()> f) {
                return [this, f] {
                    if (actionError.isEmpty())
                        actionError = f();
                };
            };
            s.actions = { act ([this] { return sendPedal (127); }), act ([this] { return playBow(); }), read, // closed
                          act ([this] { return sendPedal (0); }), act ([this] { return playBow(); }), read,   // open
                          act ([this] { return sendPedal (127); }), wait };
            s.key = "hi-hat wobble";
            s.expected = "scaled";
            s.probe = [this, seen] {
                if (actionError.isNotEmpty())
                    return actionError;
                juce::String wrong;
                const double expectShare[] = { 0.15, 1.0 };
                for (int k = 0; k < 2; ++k)
                {
                    const auto text = (*seen)[k];
                    std::printf ("      %s: %s\n", k == 0 ? "closed" : "open", text.toRawUTF8());
                    const auto num = [&text] (const char* after) {
                        return text.fromFirstOccurrenceOf (after, false, false).getDoubleValue();
                    };
                    const double share = num ("wobble "), drawn = num ("top tilt "), full = num (" of "), bottom = num ("bottom tilt ");
                    const bool ok = std::abs (share - expectShare[k]) < 0.005 && full > 1e-5 && std::abs (drawn - share * full) <= 0.02 * full + 1e-6
                                    && bottom <= 0.0 && text.contains ("bottom tilt ");
                    if (! ok)
                        wrong << (k == 0 ? " closed: " : " open: ") << text << ";";
                }
                return wrong.isEmpty() ? juce::String ("scaled") : "not as expected:" + wrong;
            };
        }
        else if (name == "pedalchannel")
        {
            // MIDI CHANNEL 16: the grid's last item (4 rows of 4, items 61 x 40, inset 8, its left
            // 1514 - 260 = 1254, its top 69). Then the pedal CC (the session's: CC 4, the default since
            // 2026-12-22, before pedalcc) on channel 1, 2 s of quiet first, then each step ramped and held; a tick
            // later the hats and the pedal are read (the editor follows on its timer).
            auto onsets = std::make_shared<Onsets>();
            auto seen = std::make_shared<std::vector<std::pair<int, juce::String>>>();
            auto setup = std::make_shared<juce::String>();
            auto cc = std::make_shared<int> (4);
            s.actions = { click (1459.0f, 48.0f), wait, click (1254.0f + 8.0f + 3.0f * 61.0f + 30.5f, 69.0f + 8.0f + 3.0f * 40.0f + 20.0f), wait,
                          [this, onsets, setup, cc] {
                              std::unique_ptr<juce::XmlElement> xml (juce::parseXML (sessionNow()));
                              const int ch = xml != nullptr ? xml->getIntAttribute ("midiChannel", -1) : -1;
                              *cc = xml != nullptr ? xml->getIntAttribute ("pedalCc", -1) : -1;
                              *setup = "MIDI CHANNEL " + juce::String (ch) + ", pedal CC " + juce::String (*cc) + " on channel 1";
                              rampPedal (1, *cc, -1, 0, *onsets, 0);
                          } };
            const int sweep[] = { 32, 64, 96, 127, 96, 64, 32, 0 };
            for (size_t k = 0; k < std::size (sweep); ++k)
            {
                const int from = k == 0 ? 0 : sweep[k - 1], to = sweep[k];
                s.actions.push_back ([this, onsets, cc, from, to, k] { rampPedal (1, *cc, from, to, *onsets, (int) k + 1); });
                s.actions.push_back ([this, seen, to] {
                    seen->push_back ({ to, cymbalis::uitest::elementText (*editor, "HI-HAT") + " | "
                                               + cymbalis::uitest::elementText (*editor, "HI-HAT PEDAL") });
                });
            }
            s.actions.push_back ([this, onsets, cc] { rampPedal (1, *cc, -1, 0, *onsets, 9); });
            s.key = "pedal CC on channel 1";
            s.expected = "followed, 1 FOOT";
            s.probe = [seen, onsets, setup] {
                std::printf ("      %s\n", setup->toRawUTF8());
                juce::String wrong;
                if (*setup != "MIDI CHANNEL 16, pedal CC 4 on channel 1")
                    wrong << " " << *setup << ";";
                for (const auto& [value, text] : *seen)
                {
                    std::printf ("      CC %d: hats | pedal: %s\n", value, text.toRawUTF8());
                    const auto parts = juce::StringArray::fromTokens (text, "|", "");
                    bool ok = parts.size() == 2;
                    for (const auto& part : parts)
                    {
                        const auto t = part.trim();
                        ok = ok && t.startsWith ("open ") && std::abs (t.fromFirstOccurrenceOf ("open ", false, false).getDoubleValue() - (127 - value) / 127.0) <= 0.01;
                    }
                    if (! ok)
                        wrong << " CC " << value << ": " << text << ";";
                }
                juce::String at;
                for (int step : onsets->steps)
                    at << " " << step;
                std::printf ("      sounds started in sweep step(s):%s (4: the close to 127)\n", at.isEmpty() ? " none" : at.toRawUTF8());
                if (onsets->steps.size() != 1 || onsets->steps[0] != 4)
                    wrong << " FOOT: " << (int) onsets->steps.size() << " sound(s), in step(s)" << (at.isEmpty() ? juce::String (" none") : at) << ";";
                return wrong.isEmpty() ? juce::String ("followed, 1 FOOT") : "not as expected:" + wrong;
            };
        }
        else if (name == "pedalcc")
        {
            // The PEDAL box (RowsColumn.cpp kPedalBox: 1265, 510, 99 x 25, below BOW2). Its grid: 8 a
            // row, items 40 x 24, inset 8, 3 below the box (top 538), its left at x 1196 (clear of the
            // cymbal area). CC n is item n - 1.
            const auto item = [this] (int cc) {
                const int i = cc - 1;
                return click (1196.0f + 8.0f + 40.0f * (float) (i % 8) + 20.0f, 538.0f + 8.0f + 24.0f * (float) (i / 8) + 12.0f);
            };
            auto saved = std::make_shared<juce::MemoryBlock>();
            auto seen = std::make_shared<juce::StringArray>();
            const auto look = [this, seen] {
                seen->add (attribute (sessionNow(), "pedalCc") + " (" + cymbalis::uitest::elementText (*editor, "PEDAL CC") + ")");
            };
            s.actions = { click (1314.0f, 522.0f), wait, item (7), wait,
                          [this, saved, look] {
                              look();
                              plugin->getStateInformation (*saved);
                          },
                          click (1314.0f, 522.0f), wait, item (4), wait,
                          [this, saved, look] {
                              look();
                              plugin->setStateInformation (saved->getData(), (int) saved->getSize());
                          },
                          wait, look, wait };
            s.key = "pedal CC";
            s.expected = "7 (CC 7), 4 (CC 4), 7 (CC 7)";
            s.probe = [seen] { return seen->joinIntoString (", "); };
        }
        else if (name == "hihatrows")
        {
            // 14" HI HATS' five rows in the cymbals' places (RowsColumn.cpp kRowTop 140 ... 436, 74 apart): stick boxes
            // at x 1314, note boxes at x 1457, each 12 below its row's top. A stick popup's items are 32
            // high from 3 + 8 below the box (TIP first); a note box's menu items 34 high (MIDI LEARN,
            // RESET DEFAULT, NONE).
            auto seen = std::make_shared<juce::StringArray>();
            const auto look = [this, seen] (const char* key) {
                return [this, seen, key] { seen->add (juce::String (key).fromFirstOccurrenceOf ("_hihat_", false, false) + " "
                                                      + attribute (sessionNow(), key)); };
            };
            const auto stickItem = [this] (float rowTop, int item) { return click (1314.0f, rowTop + 25.0f + 3.0f + 8.0f + 32.0f * (float) item + 16.0f); };
            s.actions = { [this, seen] {
                              for (const char* row : { "BELL", "BOW", "EDGE", "BELL2", "BOW2" })
                                  seen->add (juce::String (row) + " " + attribute (sessionNow(), juce::String ("note_hihat_") + row) + "/"
                                             + attribute (sessionNow(), juce::String ("stick_hihat_") + row));
                          },
                          click (1314.0f, 226.0f), wait, stickItem (214.0f, 1), wait, look ("stick_hihat_BOW"),
                          click (1314.0f, 226.0f), wait, stickItem (214.0f, 0), wait, look ("stick_hihat_BOW"),
                          click (1314.0f, 374.0f), wait, stickItem (362.0f, 0), wait, look ("stick_hihat_BELL2"),
                          click (1314.0f, 374.0f), wait, stickItem (362.0f, 1), wait, look ("stick_hihat_BELL2"),
                          click (1457.0f, 152.0f), wait, click (1420.0f, menuItemY (165.0f, 2)), wait, look ("note_hihat_BELL"),
                          click (1457.0f, 152.0f), wait, click (1420.0f, menuItemY (165.0f, 1)), wait, look ("note_hihat_BELL"),
                          [this, seen] {
                              const double ms = playNote (53, 0.5);
                              seen->add (ms > 1e-8 ? "BELL sounds" : "BELL silent");
                              playNote (-1, 2.0);
                          } };
            s.key = "14\" HI HATS rows";
            s.expected = "BELL 53/TIP, BOW 42/TIP, EDGE 46/, BELL2 -1/SHOULDER, BOW2 -1/SHOULDER, BOW SHOULDER, BOW TIP, BELL2 TIP, BELL2 SHOULDER, "
                         "BELL -1, BELL 53, BELL sounds";
            s.probe = [seen] { return seen->joinIntoString (", "); };
        }
        else if (name == "hihatlearn")
        {
            // MIDI LEARN (the first item of a note box's menu) on BELL2 and BOW2, the note sent through the host.
            auto seen = std::make_shared<juce::StringArray>();
            const auto learn = [this, seen] (const char* key, int note) {
                return [this, seen, key, note] {
                    playNote (note, 0.2);
                    playNote (-1, 0.5);
                    seen->add (juce::String (key).fromFirstOccurrenceOf ("_hihat_", false, false) + " " + attribute (sessionNow(), key));
                };
            };
            s.actions = { click (1457.0f, 374.0f), wait, click (1420.0f, menuItemY (387.0f, 0)), wait, learn ("note_hihat_BELL2", 49), wait,
                          click (1457.0f, 448.0f), wait, click (1420.0f, menuItemY (461.0f, 0)), wait, learn ("note_hihat_BOW2", 51), wait,
                          [this, seen] {
                              playNote (-1, 2.0);
                              const double bell2 = playNote (49, 0.5);
                              playNote (-1, 2.0);
                              const double bow2 = playNote (51, 0.5);
                              seen->add (bell2 > 1e-8 && bow2 > 1e-8 ? "both sound" : "silent: BELL2 " + juce::String (bell2) + ", BOW2 " + juce::String (bow2));
                          } };
            s.key = "MIDI LEARN on BELL2 and BOW2";
            s.expected = "BELL2 49, BOW2 51, both sound";
            s.probe = [seen] { return seen->joinIntoString (", "); };
        }
        else if (name == "hihatsession")
        {
            s.actions = { wait };
            s.key = "an old 14\" HI HATS session";
            s.expected = "BOW on TIP and note 44, the new rows at their defaults";
            s.probe = [] { return reopenOldHiHatSession(); };
        }
        else if (name == "blendhidden" || name == "blendshown")
        {
            // The Blend Position controls (UI_SPEC section 3): hidden where a preset has neither (the stacks), so no
            // slider at their points; where it has both (the rides, 14" HI HATS since 2026-12-19) each gives its value.
            s.actions = { wait };
            s.key = "Blend Position knobs";
            s.expected = name == "blendhidden" ? "hidden" : "shown";
            s.probe = [this] {
                const auto preset = attribute (sessionNow(), "preset");
                const auto p1 = blendPoint (preset, 0), p2 = blendPoint (preset, 1);
                const auto one = cymbalis::uitest::sliderText (*editor, at (p1.x, p1.y));
                const auto two = cymbalis::uitest::sliderText (*editor, at (p2.x, p2.y));
                const auto none = [] (const juce::String& t) { return t == "no slider at the point"; };
                if (none (one) && none (two))
                    return juce::String ("hidden");
                if (! none (one) && ! none (two) && ! one.startsWith ("no ") && ! two.startsWith ("no "))
                    return juce::String ("shown");
                return "Blend Position 1: " + one + ", 2: " + two;
            };
        }
        else if (name == "hihattuning")
        {
            s.actions = { wait };
            s.key = "hi-hat tuning";
            s.expected = "as expected";
            s.probe = [this] {
                const std::pair<const char*, const char*> rows[] = {
                    { "STICK CLICK gain (0 = none)", "shown" },
                    { "Kept onset (ring length acts after it): TIP, EDGE, FOOT, SPLASH, BELL, BELL_SHOULDER, BOW_SHOULDER", "shown" },
                    { "VELOCITY SPREAD", "shown" },
                    { "TIP OPEN LEVEL (share of the closed tip/edge gap an open tip drops at full opening): TIP, BELL, BELL_SHOULDER, BOW_SHOULDER",
                      "shown" },
                    { "TIP OPEN TICK (the tip's stick click raised at full opening): TIP, BELL, BELL_SHOULDER, BOW_SHOULDER", "shown" },
                    { "RING FLOOR (each band's decay rate at least this share of the median; 0 = off)", "shown" },
                    { "FREE RING (the fully open hats as a single free cymbal)", "shown" },
                    { "TIP MODES (an open tip favours the modes a tip strike favours; 0 = off): TIP, BELL, BELL_SHOULDER, BOW_SHOULDER", "shown" },
                    { "MAX OPEN (the openness the pedal reaches at CC 127)", "shown" },
                    { "SPLASH WINDOW (after a FOOT, how long the pedal has to reopen for a splash)", "shown" },
                    { "SPLASH REOPEN (the opening that plays the splash)", "shown" },
                    { "STICK CLICK bow weight", "none" },
                    { "POSITION SPREAD (0 edge, 0.5 bow, 1 bell)", "none" },
                    { "Bow brightness vs velocity (tau_ref): TIP, BELL, BELL_SHOULDER, BOW_SHOULDER", "none" },
                    { "EDGE VOICE FROM BOW (0: the edge's own modes, 100: its long-ringing modes take the bow's): EDGE, FOOT, SPLASH",
                      "none" },
                };
                for (const auto& r : rows)
                {
                    const auto got = cymbalis::uitest::tuningShows (*editor, r.first);
                    std::printf ("      \"%s\": %s\n", r.first, got.toRawUTF8());
                    if (got != r.second)
                        return juce::String (r.first) + ": " + got + " (expected " + r.second + ")";
                }
                return juce::String ("as expected");
            };
        }
        else if (name == "hihatvalues")
        {
            s.actions = { [this] { actionError = cymbalis::uitest::clickTuningSlider (*editor, "TIP OPEN LEVEL", 0.2f); },
                          wait,
                          [this] {
                              if (actionError.isEmpty())
                                  actionError = cymbalis::uitest::clickTuningSlider (*editor, "TIP OPEN TICK", 0.65f);
                          },
                          wait,
                          [this] {
                              if (actionError.isEmpty())
                                  actionError = cymbalis::uitest::clickTuningSlider (*editor, "RING FLOOR", 0.2f);
                          },
                          wait, wait };
            s.key = "hi-hat values";
            s.expected = "moved";
            s.probe = [this] {
                if (actionError.isNotEmpty())
                    return actionError;
                const auto c = currentTuning (sessionNow())["effective"]["cymbal"];
                const auto& level = c["hh_tip_open_level"];
                const auto& tick = c["hh_tip_open_tick_db"];
                const auto& floor = c["hh_ring_floor"];
                const auto values = "hh_tip_open_level " + level.toString() + ", hh_tip_open_tick_db " + tick.toString() + ", hh_ring_floor "
                                    + floor.toString();
                std::printf ("      %s\n", values.toRawUTF8());
                const bool moved = ! level.isVoid() && (double) level >= 5.0 && (double) level <= 50.0 && ! tick.isVoid() && (double) tick > 6.0
                                   && (double) tick <= 12.0 && ! floor.isVoid() && (double) floor >= 5.0 && (double) floor <= 80.0;
                return moved ? juce::String ("moved") : values;
            };
        }
        else if (name == "hihatopen")
        {
            s.actions = { [this] {
                             actionError = cymbalis::uitest::clickTuningButton (*editor, "FREE RING (the fully open hats as a single free cymbal)", true);
                         },
                          wait,
                          [this] {
                              if (actionError.isEmpty())
                                  actionError = cymbalis::uitest::clickTuningSlider (*editor, "TIP MODES", 0.5f);
                          },
                          wait,
                          [this] {
                              if (actionError.isEmpty())
                                  actionError = cymbalis::uitest::clickTuningSlider (*editor, "MAX OPEN", 0.2f);
                          },
                          wait, wait };
            s.key = "hi-hat open options";
            s.expected = "moved";
            s.probe = [this] {
                if (actionError.isNotEmpty())
                    return actionError;
                const auto c = currentTuning (sessionNow())["effective"]["cymbal"];
                const auto& freeRing = c["hh_free_ring"];
                const auto& modes = c["hh_tip_modes_db"];
                const auto& maxOpen = c["hh_max_open"];
                const auto values = "hh_free_ring " + freeRing.toString() + ", hh_tip_modes_db " + modes.toString() + ", hh_max_open "
                                    + maxOpen.toString();
                std::printf ("      %s\n", values.toRawUTF8());
                const bool moved = freeRing.isBool() && (bool) freeRing && ! modes.isVoid() && (double) modes > 4.0 && (double) modes <= 20.0
                                   && ! maxOpen.isVoid() && (double) maxOpen >= 75.0 && (double) maxOpen <= 95.0;
                return moved ? juce::String ("moved") : values;
            };
        }
        else if (name == "hihatsplash")
        {
            // The foot splash's two values (docs/TUNING.md): SPLASH WINDOW and SPLASH REOPEN moved
            // with the mouse; savetuning and loadtuning after it check they are saved and restored.
            s.actions = { [this] { actionError = cymbalis::uitest::clickTuningSlider (*editor, "SPLASH WINDOW", 0.25f); },
                          wait,
                          [this] {
                              if (actionError.isEmpty())
                                  actionError = cymbalis::uitest::clickTuningSlider (*editor, "SPLASH REOPEN", 0.4f);
                          },
                          wait, wait };
            s.key = "hi-hat splash values";
            s.expected = "moved";
            s.probe = [this] {
                if (actionError.isNotEmpty())
                    return actionError;
                const auto c = currentTuning (sessionNow())["effective"]["cymbal"];
                const auto& windowMs = c["hh_splash_window_ms"];
                const auto& reopenPct = c["hh_splash_reopen"];
                const auto values = "hh_splash_window_ms " + windowMs.toString() + ", hh_splash_reopen " + reopenPct.toString();
                std::printf ("      %s\n", values.toRawUTF8());
                const bool moved = ! windowMs.isVoid() && (double) windowMs >= 90.0 && (double) windowMs <= 250.0 && (double) windowMs != 150.0
                                   && ! reopenPct.isVoid() && (double) reopenPct >= 35.0 && (double) reopenPct <= 65.0;
                return moved ? juce::String ("moved") : values;
            };
        }
        else if (name == "nohihatvalues")
        {
            s.actions = { [this] {
                             for (const char* row : { "TIP OPEN LEVEL", "TIP OPEN TICK", "RING FLOOR", "FREE RING", "TIP MODES", "MAX OPEN",
                                                      "SPLASH WINDOW", "SPLASH REOPEN" })
                             {
                                 const auto got = cymbalis::uitest::tuningShows (*editor, row);
                                 std::printf ("      \"%s\": %s\n", row, got.toRawUTF8());
                                 if (got != "none")
                                 {
                                     actionError = juce::String (row) + ": " + got;
                                     return;
                                 }
                             }
                             actionError = "none";
                         },
                          wait };
            s.key = "hi-hat values";
            s.expected = "none";
            s.probe = [this] { return actionError; };
        }
        else if (name == "doubletrows" || name == "nodoublets")
        {
            // DOUBLETS (docs/TUNING.md) on every articulation of a preset with doublet data and nowhere else:
            // its rows counted down the whole list.
            auto count = std::make_shared<int> (-1);
            s.actions = { [this, count] { *count = cymbalis::uitest::tuningCount (*editor, "DOUBLETS", actionError); }, wait };
            s.key = "DOUBLETS rows";
            s.expected = name == "nodoublets" ? "none" : "the preset's";
            s.probe = [this, count] {
                if (actionError.isNotEmpty())
                    return actionError;
                const auto preset = attribute (sessionNow(), "preset");
                const int want = doubletRows (preset);
                std::printf ("      %s: %d DOUBLETS rows, %d expected\n", preset.toRawUTF8(), *count, want);
                if (*count != want)
                    return juce::String (*count) + " rows on " + preset;
                return want == 0 ? juce::String ("none") : juce::String ("the preset's");
            };
        }
        else if (name == "doubletset")
        {
            // The first DOUBLETS row (the preset's first articulation) halfway along; the session's tuning then
            // holds the value on that articulation only, moved from the bake's (0 %, but 100 % on 20" THIN FLAT
            // RIDE's bow since 2026-12-05; on the runner the click gives 135.7 %): the writer leaves DOUBLETS out
            // where it is 0 % and the bake's is too.
            s.actions = { [this] { actionError = cymbalis::uitest::clickTuningSlider (*editor, "DOUBLETS", 0.5f); }, wait, wait };
            s.key = "DOUBLETS";
            s.expected = "moved, on the first articulation only";
            s.probe = [this] {
                if (actionError.isNotEmpty())
                    return actionError;
                const auto preset = attribute (sessionNow(), "preset");
                const auto t = currentTuning (sessionNow()); // held here: arts points into it
                auto* arts = t["effective"]["articulations"].getDynamicObject();
                if (arts == nullptr)
                    return juce::String ("no tuning in the session");
                juce::StringArray with;
                double first = -1.0;
                for (const auto& p : arts->getProperties())
                {
                    const auto& v = p.value["doublets_pct"];
                    if (v.isVoid())
                        continue;
                    with.add (p.name.toString());
                    if (first < 0.0)
                        first = (double) v;
                }
                std::printf ("      %s: DOUBLETS on %s; the first %.1f %%\n", preset.toRawUTF8(), with.joinIntoString (", ").toRawUTF8(), first);
                const auto firstArticulation = juce::StringArray::fromTokens (doubletArticulations (preset), ",", "")[0].trim();
                if (firstArticulation.isEmpty() || with.joinIntoString (", ") != firstArticulation)
                    return "on " + with.joinIntoString (", ");
                return first > 20.0 && first < 180.0 ? juce::String ("moved, on the first articulation only") : "the first at " + juce::String (first);
            };
        }
        else if (name == "doubletold")
        {
            // (after savetuning) the saved file without DOUBLETS, as a file from before it: RESET ALL, LOAD...,
            // every DOUBLETS back at 0 %, and none written in the session's tuning (as a build from before DOUBLETS
            // reads it) but a 0 on an articulation whose bake value is above 0 (bakeDoubletArticulations): there
            // 0 % differs from the bake, and the writer saves it.
            auto waited = std::make_shared<int> (0);
            const auto old = tuningFile().getSiblingFile ("ui_test_old.tuning.json");
            s.actions = { [this, old] {
                             auto v = juce::JSON::parse (tuningFile());
                             for (const auto* part : { "articulations", "effective" })
                             {
                                 auto* arts = (juce::String (part) == "effective" ? v["effective"]["articulations"] : v[part]).getDynamicObject();
                                 if (arts != nullptr)
                                     for (const auto& p : arts->getProperties())
                                         if (auto* a = p.value.getDynamicObject())
                                             a->removeProperty ("doublets_pct");
                             }
                             old.replaceWithText (juce::JSON::toString (v));
                             actionError = cymbalis::uitest::clickTuningButton (*editor, "RESET ALL", false);
                         },
                          wait,
                          [this, old] {
                              if (actionError.isNotEmpty())
                                  return;
                              cymbalis::uitest::answerFilePanels (old);
                              actionError = cymbalis::uitest::clickTuningButton (*editor, "LOAD...", false);
                          },
                          waitUntil ([this, old] {
                              const auto now = currentTuning (sessionNow());
                              return actionError.isNotEmpty()
                                     || (! now.isVoid()
                                         && juce::JSON::toString (now["effective"]["cymbal"])
                                                == juce::JSON::toString (juce::JSON::parse (old)["effective"]["cymbal"]));
                          }, 30, waited), wait };
            s.key = "DOUBLETS";
            s.expected = "0 %";
            s.probe = [this, waited] {
                cymbalis::uitest::endFilePanels();
                if (actionError.isNotEmpty())
                    return actionError;
                const auto t = currentTuning (sessionNow());
                const auto preset = attribute (sessionNow(), "preset");
                const auto atZero = juce::StringArray::fromTokens (bakeDoubletArticulations (preset), ",", "");
                juce::StringArray written;
                for (const auto* part : { "articulations", "effective" })
                    if (auto* arts = (juce::String (part) == "effective" ? t["effective"]["articulations"] : t[part]).getDynamicObject())
                        for (const auto& p : arts->getProperties())
                            if (const auto& v = p.value["doublets_pct"]; ! v.isVoid())
                            {
                                if ((double) v != 0.0)
                                    return p.name.toString() + " at " + v.toString() + " %";
                                if (! atZero.contains (p.name.toString().trim()))
                                    return juce::String ("doublets_pct written at 0 % on ") + p.name.toString();
                                written.addIfNotAlreadyThere (p.name.toString());
                            }
                for (const auto& a : atZero)
                    if (a.trim().isNotEmpty() && ! written.contains (a.trim()))
                        return a.trim() + " at 0 % not written (its bake has it above 0)";
                std::printf ("      after %d tick(s): %s\n", *waited,
                             t.isVoid() ? "the bake's tuning (nothing else in the file)"
                             : written.isEmpty() ? "the file's tuning, every DOUBLETS 0 %, no doublets_pct in it"
                                                 : ("the file's tuning, every DOUBLETS 0 %, doublets_pct 0 written on " + written.joinIntoString (", ")
                                                    + " only (above 0 in its bake)").toRawUTF8());
                return juce::String ("0 %");
            };
        }
        else if (name == "chain")
        {
            s.actions = { [this] { actionError = cymbalis::uitest::clickTuningButton (*editor, "CHAIN ON", true); }, wait, wait };
            s.key = "chain switch";
            s.expected = "on";
            s.probe = [this] {
                if (actionError.isNotEmpty())
                    return actionError;
                const auto session = sessionNow();
                const auto key = "chain_" + attribute (session, "preset");
                const auto on = attribute (session, key);
                std::printf ("      %s %s\n", key.toRawUTF8(), on.toRawUTF8());
                return on == "1" ? juce::String ("on") : key + " " + (on.isEmpty() ? juce::String ("missing") : on);
            };
        }
        else if (name == "chainvalues")
        {
            // Two of the sizzle chain's values (docs/TUNING.md) moved with the mouse; savetuning
            // and loadtuning after it check they are saved and restored.
            s.actions = { [this] { actionError = cymbalis::uitest::clickTuningSlider (*editor, "SIZZLE LEVEL", 0.25f); },
                          wait,
                          [this] {
                              if (actionError.isEmpty())
                                  actionError = cymbalis::uitest::clickTuningSlider (*editor, "SWING", 0.6f);
                          },
                          wait, wait };
            s.key = "sizzle chain values";
            s.expected = "moved";
            s.probe = [this] {
                if (actionError.isNotEmpty())
                    return actionError;
                const auto c = currentTuning (sessionNow())["effective"]["cymbal"];
                const auto& level = c["chain_level_db"];
                const auto& swing = c["chain_swing"];
                const auto values = "chain_level_db " + level.toString() + ", chain_swing " + swing.toString();
                std::printf ("      %s\n", values.toRawUTF8());
                const bool moved = ! level.isVoid() && (double) level >= -17.0 && (double) level <= -5.0 && ! swing.isVoid()
                                   && (double) swing > 1.4 && (double) swing <= 3.0;
                return moved ? juce::String ("moved") : values;
            };
        }
        else if (name == "chainsession")
        {
            // The switch and the two values saved with the session and restored from it: the state
            // saved, the switch turned off and SIZZLE LEVEL moved, the state restored.
            auto saved = std::make_shared<juce::MemoryBlock>();
            auto savedValues = std::make_shared<juce::String>();
            auto between = std::make_shared<juce::String>();
            auto read = [this] {
                const auto session = sessionNow();
                const auto c = currentTuning (session)["effective"]["cymbal"];
                return "chain_" + attribute (session, "preset") + " " + attribute (session, "chain_" + attribute (session, "preset"))
                       + ", chain_level_db " + c["chain_level_db"].toString() + ", chain_swing " + c["chain_swing"].toString();
            };
            s.actions = { [this, saved, savedValues, read] {
                             plugin->getStateInformation (*saved);
                             *savedValues = read();
                             actionError = cymbalis::uitest::clickTuningButton (*editor, "CHAIN OFF", true);
                         },
                          wait,
                          [this] {
                              if (actionError.isEmpty())
                                  actionError = cymbalis::uitest::clickTuningSlider (*editor, "SIZZLE LEVEL", 0.75f);
                          },
                          wait,
                          [this, saved, between, read] {
                              *between = read();
                              plugin->setStateInformation (saved->getData(), (int) saved->getSize());
                          },
                          wait, wait };
            s.key = "sizzle chain from the session";
            s.expected = "restored";
            s.probe = [this, savedValues, between, read] {
                if (actionError.isNotEmpty())
                    return actionError;
                const auto now = read();
                std::printf ("      saved: %s\n      between: %s\n      restored: %s\n", savedValues->toRawUTF8(), between->toRawUTF8(),
                             now.toRawUTF8());
                // The switch: the first value. The session writes chain_<preset> only while it is on
                // ("1"), so off reads empty.
                auto sw = [] (const juce::String& r) { return r.upToFirstOccurrenceOf (",", false, false).fromLastOccurrenceOf (" ", false, false); };
                const bool changed = sw (*between) != "1" && *between != *savedValues;
                return now == *savedValues && sw (*savedValues) == "1" && changed ? juce::String ("restored")
                                                                        : "restored " + now + ", saved " + *savedValues + ", between " + *between;
            };
        }
        else if (name == "nochain")
        {
            s.actions = { [this] {
                             for (const char* row : { "CHAIN ON", "SIZZLE LEVEL" })
                             {
                                 const auto got = cymbalis::uitest::tuningShows (*editor, row);
                                 std::printf ("      \"%s\": %s\n", row, got.toRawUTF8());
                                 if (got != "none")
                                 {
                                     actionError = juce::String (row) + ": " + got;
                                     return;
                                 }
                             }
                             actionError = "none";
                         },
                          wait };
            s.key = "sizzle chain";
            s.expected = "none";
            s.probe = [this] { return actionError; };
        }
        else if (name == "paperthin")
        {
            // The same list; 24" EXTRA PAPER-THIN RIDE is its sixth row.
            s.actions = { click (199.0f, 402.0f), wait, click (199.0f, 433.0f + 4.0f + 8.0f + 6.0f * 32.0f + 16.0f), wait };
            s.key = "preset";
            s.expected = "paperthin";
        }
        else if (name == "azcrash")
        {
            // The same list; 16" THIN CRASH is its seventh row.
            s.actions = { click (199.0f, 402.0f), wait, click (199.0f, 433.0f + 4.0f + 8.0f + 7.0f * 32.0f + 16.0f), wait };
            s.key = "preset";
            s.expected = "azcrash";
        }
        else if (name == "crash18")
        {
            // The same list; 18" MEDIUM-THIN CRASH is its eighth row.
            s.actions = { click (199.0f, 402.0f), wait, click (199.0f, 433.0f + 4.0f + 8.0f + 8.0f * 32.0f + 16.0f), wait };
            s.key = "preset";
            s.expected = "crash18";
        }
        else if (name == "splash10" || name == "splash8")
        {
            // The same list; 10" SPLASH and 8" SPLASH are its sixteenth and seventeenth rows (thirteenth and fourteenth
            // until 15" RAVEN HIHATS, 2026-12-19; one row up until 20" HEAVY EARTH RIDE joined the 20" rides, 2026-12-22,
            // and another until 14" THIN DARK HI HATS joined the hi-hats, 2026-12-25): 8" SPLASH the last row in view. The
            // list opens at the top (the current preset, 14" HI HATS or 10" SPLASH, in the first seventeen rows).
            const float row = name == "splash10" ? 15.0f : 16.0f;
            s.actions = { click (199.0f, 402.0f), wait, click (199.0f, 433.0f + 4.0f + 8.0f + row * 32.0f + 16.0f), wait };
            s.key = "preset";
            s.expected = name == "splash10" ? "splash_10" : "splash_8";
        }
        else if (name == "splash6")
        {
            // The same list; 6" SPLASH is its eighteenth row since 14" THIN DARK HI HATS joined the hi-hats (2026-12-25;
            // the seventeenth, the last in view, until then), below the seventeen in view: the list opens at the top (8"
            // SPLASH current, or 20" THIN FLAT RIDE the second time), the wheel scrolls it down (kWheelDown; it stops
            // five rows down since 14" MEDIUM TURK HI HATS made the list twenty-two rows, 2026-12-30; four from 2026-12-29,
            // three until then), and 6" SPLASH is the thirteenth row in view (the fourteenth from 2026-12-29, the fifteenth
            // until then).
            s.actions = { click (199.0f, 402.0f), wait,
                          [this] { actionError = cymbalis::uitest::wheelSteps (*editor, at (199.0f, 433.0f + 4.0f + 8.0f + 8.0f * 32.0f + 16.0f), kWheelDown); },
                          wait, click (199.0f, 433.0f + 4.0f + 8.0f + 12.0f * 32.0f + 16.0f), wait };
            s.key = "preset";
            s.expected = "splash_6";
            s.probe = [this] { return actionError.isNotEmpty() ? "the wheel failed: " + actionError : attribute (sessionNow(), "preset"); };
        }
        else if (name == "china")
        {
            // The same list; 18" CHINA LOW is its nineteenth row (since 2026-12-25; the eighteenth from 2026-12-22, the
            // seventeenth, the last in view, until then): opening one row down (6" SPLASH, the eighteenth, current, the
            // last row in view), the wheel scrolls the list down (kWheelDown; it stops five rows down since 2026-12-30, four
            // from 2026-12-29, three until then), and it is the fourteenth row in view (the fifteenth from 2026-12-29, the
            // sixteenth until then).
            s.actions = { click (199.0f, 402.0f), wait,
                          [this] { actionError = cymbalis::uitest::wheelSteps (*editor, at (199.0f, 433.0f + 4.0f + 8.0f + 8.0f * 32.0f + 16.0f), kWheelDown); },
                          wait, click (199.0f, 433.0f + 4.0f + 8.0f + 13.0f * 32.0f + 16.0f), wait };
            s.key = "preset";
            s.expected = "china_18_low";
            s.probe = [this] { return actionError.isNotEmpty() ? "the wheel failed: " + actionError : attribute (sessionNow(), "preset"); };
        }
        else if (name == "thindark")
        {
            // The same list; 18" THIN DARK CRASH is its twentieth row, the last (since 2026-12-25; the nineteenth from
            // 2026-12-22, the eighteenth until then): seventeen rows are in view (since 2026-12-19), so the wheel scrolls
            // the list down (kWheelDown; it stops five rows down since 14" MEDIUM TURK HI HATS, 2026-12-30, four since 14"
            // MEDIUM-THIN HI HATS, 2026-12-29, three until then), and it is the fifteenth row in view, the last but two
            // (the last but one from 2026-12-29, the last until then).
            s.actions = { click (199.0f, 402.0f), wait,
                          [this] { actionError = cymbalis::uitest::wheelSteps (*editor, at (199.0f, 433.0f + 4.0f + 8.0f + 8.0f * 32.0f + 16.0f), kWheelDown); },
                          wait, click (199.0f, 433.0f + 4.0f + 8.0f + 14.0f * 32.0f + 16.0f), wait };
            s.key = "preset";
            s.expected = "thin_dark_crash_18";
            s.probe = [this] { return actionError.isNotEmpty() ? "the wheel failed: " + actionError : attribute (sessionNow(), "preset"); };
        }
        else if (name == "earthride")
        {
            // The same list, opening scrolled three rows down (two until 2026-12-25; 18" THIN DARK CRASH, the current
            // preset, in view): the wheel scrolls it back up (kWheelUp; it stops at the top), and 20" HEAVY EARTH RIDE is
            // its fourth row, with the
            // other 20" rides (since 2026-12-22; the last row until then).
            s.actions = { click (199.0f, 402.0f), wait,
                          [this] { actionError = cymbalis::uitest::wheelSteps (*editor, at (199.0f, 433.0f + 4.0f + 8.0f + 8.0f * 32.0f + 16.0f), kWheelUp); },
                          wait, click (199.0f, 433.0f + 4.0f + 8.0f + 3.0f * 32.0f + 16.0f), wait };
            s.key = "preset";
            s.expected = "heavy_earth_ride";
            s.probe = [this] { return actionError.isNotEmpty() ? "the wheel failed: " + actionError : attribute (sessionNow(), "preset"); };
        }
        else if (name == "ravenhats")
        {
            // The same list, opening at the top (20" HEAVY EARTH RIDE current, since 2026-12-22; scrolled one row down,
            // 18" THIN DARK CRASH current, until then): the wheel up (kWheelUp) leaves it at the top, and 15" RAVEN
            // HIHATS is its eleventh row (tenth until 2026-12-22).
            s.actions = { click (199.0f, 402.0f), wait,
                          [this] { actionError = cymbalis::uitest::wheelSteps (*editor, at (199.0f, 433.0f + 4.0f + 8.0f + 8.0f * 32.0f + 16.0f), kWheelUp); },
                          wait, click (199.0f, 433.0f + 4.0f + 8.0f + 10.0f * 32.0f + 16.0f), wait };
            s.key = "preset";
            s.expected = "raven_hihats_15";
            s.probe = [this] { return actionError.isNotEmpty() ? "the wheel failed: " + actionError : attribute (sessionNow(), "preset"); };
        }
        else if (name == "darkhats")
        {
            // The same list, opening at the top (15" RAVEN HIHATS current): 14" THIN DARK HI HATS is its twelfth row,
            // after the other hi-hats (since 2026-12-25).
            s.actions = { click (199.0f, 402.0f), wait, click (199.0f, 433.0f + 4.0f + 8.0f + 11.0f * 32.0f + 16.0f), wait };
            s.key = "preset";
            s.expected = "thin_dark_hihats_14";
        }
        else if (name == "mediumhats")
        {
            // The same list, opening at the top (14" THIN DARK HI HATS current): the wheel scrolls it down (kWheelDown; it
            // stops five rows down since 2026-12-30, four until then), and 14" MEDIUM-THIN HI HATS, the twenty-first row
            // (since 2026-12-29), is the sixteenth row in view (the last until 2026-12-30).
            s.actions = { click (199.0f, 402.0f), wait,
                          [this] { actionError = cymbalis::uitest::wheelSteps (*editor, at (199.0f, 433.0f + 4.0f + 8.0f + 8.0f * 32.0f + 16.0f), kWheelDown); },
                          wait, click (199.0f, 433.0f + 4.0f + 8.0f + 15.0f * 32.0f + 16.0f), wait };
            s.key = "preset";
            s.expected = "medium_thin_hihats_14";
            s.probe = [this] { return actionError.isNotEmpty() ? "the wheel failed: " + actionError : attribute (sessionNow(), "preset"); };
        }
        else if (name == "turkhats")
        {
            // The same list, opening four rows down (14" MEDIUM-THIN HI HATS current, the last row in view): the wheel
            // scrolls it down (kWheelDown; it stops five rows down), and 14" MEDIUM TURK HI HATS, the twenty-second row, the
            // last (since 2026-12-30), is the last row in view. The next step, ravenhats, takes the list back to the top
            // (the wheel up), where tuningpreset finds 20" THIN FLAT RIDE.
            s.actions = { click (199.0f, 402.0f), wait,
                          [this] { actionError = cymbalis::uitest::wheelSteps (*editor, at (199.0f, 433.0f + 4.0f + 8.0f + 8.0f * 32.0f + 16.0f), kWheelDown); },
                          wait, click (199.0f, 433.0f + 4.0f + 8.0f + 16.0f * 32.0f + 16.0f), wait };
            s.key = "preset";
            s.expected = "medium_turk_hihats_14";
            s.probe = [this] { return actionError.isNotEmpty() ? "the wheel failed: " + actionError : attribute (sessionNow(), "preset"); };
        }
        else
        {
            std::printf ("unknown step %s\n", name.toRawUTF8());
            return;
        }
        steps.push_back (s);
    }

    // Note menu 3 units below a note box whose bottom is boxBottom (PageWidgets.h, NoteMenu):
    // inset 8, three actions 34 high, a gap of 8, then rows 26 high; the current note is the
    // 5th visible row.
    static float menuItemY (float boxBottom, int item) { return boxBottom + 3.0f + 8.0f + 34.0f * (float) item + 17.0f; }
    static float listRowBelowCurrentY (float boxBottom) { return boxBottom + 3.0f + 8.0f + 3.0f * 34.0f + 8.0f + 5.0f * 26.0f + 13.0f; }

    void timerCallback() override
    {
        if (stepIndex >= (int) steps.size())
        {
            stopTimer();
            for (const auto& f : failures)
                std::printf ("failed: %s\n", f.toRawUTF8());
            std::printf ("%d of %d steps passed\n", passed, (int) steps.size());
            setApplicationReturnValue (passed == (int) steps.size() ? 0 : 1);
            quit();
            return;
        }
        // A window that click() moved aside for the previous tick's click goes back to where
        // it was (MacEvents.h).
        cymbalis::uitest::putBack();
        auto& step = steps[(size_t) stepIndex];
        if (actionIndex == 0)
            actionError = {};
        if (actionIndex < (int) step.actions.size())
        {
            step.actions[(size_t) actionIndex++]();
            return;
        }
        juce::MemoryBlock state;
        plugin->getStateInformation (state);
        const auto session = findSession (state);
        const auto value = step.probe ? step.probe() : attribute (session, step.key);
        const bool ok = value == step.expected;
        passed += ok ? 1 : 0;
        std::printf ("%s: %s %s = %s (expected %s)\n", ok ? "PASS" : "FAIL", step.name.toRawUTF8(), step.key.toRawUTF8(),
                     value.isEmpty() ? "?" : value.toRawUTF8(), step.expected.toRawUTF8());
        if (! ok)
        {
            // The session without its Tuning elements (each preset's tuning file, long), so that
            // the step's lines stay near the end of the log.
            juce::String brief = session;
            if (auto x = juce::parseXML (session))
            {
                while (auto* t = x->getChildByName ("Tuning"))
                    x->removeChildElement (t, true);
                brief = x->toString (juce::XmlElement::TextFormat().singleLine().withoutHeader());
            }
            std::printf ("      session (without its tunings): %s\n", brief.toRawUTF8());
            failures.add (step.name + " " + step.key + " = " + (value.isEmpty() ? juce::String ("?") : value) + " (expected "
                          + step.expected + ")");
        }
        std::fflush (stdout);
        ++stepIndex;
        actionIndex = 0;
    }

    std::unique_ptr<HitTiming> hitTiming;
    std::unique_ptr<juce::AudioPluginInstance> plugin;
    juce::AudioProcessorEditor* editor = nullptr;
    std::unique_ptr<Window> window;
    std::vector<Step> steps;
    int stepIndex = 0, actionIndex = 0, passed = 0;
    juce::String before, wheelError; // the wheel steps
    juce::String actionError;        // what failed in the current step's actions
    // dragsize: the state (and the editor size) before its drags and after them, for savedsize.
    std::shared_ptr<juce::MemoryBlock> sizeBefore = std::make_shared<juce::MemoryBlock>(),
                                       sizeSaved = std::make_shared<juce::MemoryBlock>();
    juce::String sizeBeforeText, sizeSavedText;
    bool hostIsAU = false; // the plugin is hosted as an AU (savedsize checks VST3 only)
    juce::var hitBefore;             // hitvariation: the switch before the click
    juce::var scatterSaved;          // hitscatter: its three keys and values, for the next savetuning
    juce::String fixedSeen;          // fixedphases: fixed_phases before and after the first click
    juce::String spacedSeen;         // spacedstereo: spaced_stereo before and after the first click
    juce::StringArray failures;      // the failed steps, listed again at the end
};

START_JUCE_APPLICATION (UiTestApp)
