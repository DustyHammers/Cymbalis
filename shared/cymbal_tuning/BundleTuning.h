#pragma once

// Tuning files in the plugin bundle (docs/TUNING.md, "Tuning files in the bundle"; 2026-12-26): a file the TUNING
// page saved (SAVE...), put in the bundle's Contents/Resources/tuning folder under its default name,
// <preset id>.tuning.json, is that preset's tuning in every new instance and in every session that has none of
// its own: over the bake, under a session's. The same in Cymbalis and in Modalis's kit cymbals, so a file tuned in
// Cymbalis plays the same in both. Read when the plugin starts, never on the audio thread. Tuning code only
// (CYMBALIS_TUNING): it needs the instrument's setTuning and the session's tuning.
//
// How an owner uses it:
//   1. read() once, after the preset library, from the bundle's tuning folder (dhbundle::FileFolder::find, or any
//      lookup by file name);
//   2. applyTo() each instrument it makes (a new instance plays the files' tuning);
//   3. fillMissing() on each session's state before cymbalis::session::apply, so a session without a preset's
//      tuning takes the file's instead of the bake's, and one with its own keeps that.

#include "CymbalInstrument.h"
#include "PresetLibrary.h"
#include "SessionState.h"
#include "SlotTable.h"
#include "Tuning.h"

#include <array>
#include <cstddef>
#include <functional>
#include <optional>
#include <string>
#include <vector>

namespace cymbalis::bundle_tuning
{

// The bundle's folder for them: Contents/Resources/tuning.
constexpr const char* kFolderName = "tuning";

// The file a preset's tuning is read from: its id and ".tuning.json", the TUNING page's default name for it.
std::string fileName (int preset);

// A file's bytes by its name (the name only, no folder), or nullptr when there is none. dhbundle::FileFolder::find
// fits.
using FileLookup = std::function<const void* (const std::string& name, std::size_t& size)>;

struct Set
{
    // Per preset and part (partCount; part 0 for a preset of one bake): the file's tuning (the bake's values, then
    // the file's), where its preset had a file that was read.
    std::vector<std::array<std::optional<Tuning>, kMaxParts>> tuning =
        std::vector<std::array<std::optional<Tuning>, kMaxParts>> ((std::size_t) kNumPresets);
    std::vector<std::string> applied; // the files read, by name
    std::vector<std::string> refused; // "<file>: <why>": a file that was refused (its preset plays its bake)

    bool any() const noexcept { return ! applied.empty(); }
    const std::optional<Tuning>& at (int preset, int part) const { return tuning[(std::size_t) preset][(std::size_t) part]; }
};

// Reads every preset's file from `lookup`, checked exactly as the TUNING page's LOAD... checks it (its format, its
// preset, its bake's format version, every value and its range): a file that fails is refused and its preset keeps
// its bake's tuning; the others are unaffected. A preset that failed to load is passed over.
Set read (const FileLookup& lookup, const PresetLibrary& library);

// Sets the files' tuning on an instrument (CymbalInstrument::setTuning, off the audio thread).
void applyTo (const Set& set, CymbalInstrument& instrument);

// Gives a session's state the files' tuning where it has none of its own for that preset (no part of it given).
void fillMissing (const Set& set, SessionState& state);

} // namespace cymbalis::bundle_tuning
