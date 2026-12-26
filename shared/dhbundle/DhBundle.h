#pragma once

// dhbundle: data files kept once in a plugin bundle's resources folder instead of compiled into its code
// (README-bundle.md). Plain C++17, no JUCE, no dependency on the project that includes it: Cymbalis reads its
// packed presets with it, Modalis its drums' kit and the kit cymbals' presets.
//
// A plugin bundle is a folder: <name>.vst3, <name>.component (and <name>.app) on macOS, with the code in
// Contents/MacOS/<name>, one binary for every architecture (a universal binary); <name>.vst3 on Linux, with
// the code in Contents/<arch>-linux/<name>.so. The bundle's resources folder is Contents/Resources in both:
// one copy for every architecture and every format's own bundle.

#include <cstddef>
#include <cstdint>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

namespace dhbundle
{

// The resources folder of the bundle whose code holds `addressInCode` (any function or object of that
// binary: the plugin passes one of its own, so a static library linked into it finds the plugin's bundle,
// not the host's): <bundle>/Contents/Resources, without a trailing '/'. Empty when that code is not in a
// bundle (a console tool, a test), or on a platform this does not know (Windows).
std::string resourcesFolderOf (const void* addressInCode);

// The bundle folder part alone: given the path of a bundle's binary, its resources folder (as above), or empty
// when the path is not inside a bundle. resourcesFolderOf's rule, for tests.
std::string resourcesFolderForBinary (const std::string& binaryPath);

// The files of one folder, each read whole the first time it is asked for and kept, unchanged, while this
// object lives. Thread-safe. Allocates and reads files: never on an audio thread.
class FileFolder
{
public:
    // `folder`: a folder path without a trailing '/'; empty gives a folder with no files.
    explicit FileFolder (std::string folder);

    const std::string& path() const noexcept { return folder; }

    // The bytes of the file `name` in the folder (a plain file name, no folders: anything with '/' or '\\',
    // or "." or "..", is refused), with `size` set; null and size 0 when it is missing, unreadable or refused.
    // The bytes stay valid while this object lives.
    const void* find (const std::string& name, std::size_t& size);

private:
    std::string folder;
    std::mutex lock;
    std::map<std::string, std::shared_ptr<const std::vector<std::uint8_t>>> files; // null: missing
};

} // namespace dhbundle
