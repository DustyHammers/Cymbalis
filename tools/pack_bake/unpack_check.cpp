// CymbalisUnpackCheck (cymbalis_unpack_check) — the instrument layer's unpack (shared/cymbal/BakeUnpack.h, the system zlib,
// no JUCE) against the JUCE unpack it replaces in the plugin (packed::unpack, plugin/PackedBake.h), on
// every packed preset given and on damaged copies of each: every one must give the same JSON tree
// (packed::identical: the same types, member order, strings and number bits) or the same error text.
// Also every preset's packed name (packed::packName against packed::resourceName). In memory; prints a
// line per preset; exit status 1 on any difference.
//
//   CymbalisUnpackCheck [--locks LOCKS.txt] FILE.bake.pack ...
//
// --locks: LOCKS.txt is tools/bake_lock.py's list (each bake's file name and its lock, "-" for a part delta). Each
// packed preset's lock as the plugin takes it (delta::lock, plugin/dsp/PartDelta.h) must be the same as the list's,
// a delta must be listed as a delta, and every bake on the list must be among the packed presets given: so the
// plugin and the tools agree on every lock (docs/BUILDS.md, "Part deltas").
//
// The damaged copies: cut at 0, 8, 31, 32 and 33 bytes, at half its length, 4 and 1 bytes short (the
// zlib stream's checksum cut) and one byte long; a byte flipped at the start, a quarter, half and three
// quarters of the compressed data and in each of its last four bytes (the zlib checksum); the magic
// changed; format version 2; the payload size one more, one less and above the limit; the payload
// checksum changed.
#include "BakeUnpack.h"
#include "PackedBake.h"
#include "SlotTable.h"

#include "Bake.h"
#include "PartDelta.h"

#include <cstdio>
#include <cstring>
#include <exception>
#include <fstream>
#include <iterator>
#include <map>
#include <sstream>
#include <string>
#include <vector>

namespace
{
using Bytes = std::vector<unsigned char>;

struct Outcome
{
    bool ok = false;
    cymbalis::json::Value tree;
    std::string error;
};

template <typename Unpack>
Outcome run (Unpack&& unpack)
{
    Outcome o;
    try
    {
        o.tree = unpack();
        o.ok = true;
    }
    catch (const std::exception& e)
    {
        o.error = e.what();
    }
    return o;
}

bool same (const Outcome& a, const Outcome& b)
{
    if (a.ok != b.ok)
        return false;
    return a.ok ? cymbalis::packed::identical (a.tree, b.tree) : a.error == b.error;
}

void putLittleEndian64 (Bytes& b, size_t at, unsigned long long v)
{
    for (int i = 0; i < 8; ++i)
        b[at + (size_t) i] = (unsigned char) (v >> (8 * i));
}

unsigned long long littleEndian64 (const Bytes& b, size_t at)
{
    unsigned long long v = 0;
    for (int i = 7; i >= 0; --i)
        v = (v << 8) | b[at + (size_t) i];
    return v;
}

struct Damaged
{
    std::string what;
    Bytes bytes;
};

std::vector<Damaged> damagedCopies (const Bytes& good)
{
    std::vector<Damaged> out;
    const auto cut = [&] (size_t n, const std::string& what) {
        if (n <= good.size())
            out.push_back ({ what, Bytes (good.begin(), good.begin() + (long) n) });
    };
    cut (0, "cut at 0 bytes");
    cut (8, "cut at 8 bytes");
    cut (31, "cut at 31 bytes");
    cut (32, "cut at 32 bytes");
    cut (33, "cut at 33 bytes");
    cut (good.size() / 2, "cut at half its length");
    if (good.size() >= 4)
        cut (good.size() - 4, "4 bytes short");
    if (good.size() >= 1)
        cut (good.size() - 1, "1 byte short");
    {
        Bytes b = good;
        b.push_back (0x5a);
        out.push_back ({ "1 byte long", b });
    }
    if (good.size() > 40)
    {
        const size_t start = 32, len = good.size() - start;
        const size_t at[] = { start, start + len / 4, start + len / 2, start + 3 * len / 4,
                              good.size() - 4, good.size() - 3, good.size() - 2, good.size() - 1 };
        const char* names[] = { "start", "a quarter", "half", "three quarters", "zlib checksum byte 1",
                                "zlib checksum byte 2", "zlib checksum byte 3", "zlib checksum byte 4" };
        for (size_t i = 0; i < std::size (at); ++i)
        {
            Bytes b = good;
            b[at[i]] ^= 0x41;
            out.push_back ({ std::string ("a byte flipped: ") + names[i], b });
        }
    }
    if (good.size() >= 32)
    {
        Bytes b = good;
        b[0] = 'X';
        out.push_back ({ "magic changed", b });
        b = good;
        b[8] = 2;
        out.push_back ({ "format version 2", b });
        const auto size = littleEndian64 (good, 16);
        b = good;
        putLittleEndian64 (b, 16, size + 1);
        out.push_back ({ "payload size one more", b });
        b = good;
        putLittleEndian64 (b, 16, size - 1);
        out.push_back ({ "payload size one less", b });
        b = good;
        putLittleEndian64 (b, 16, 512ull * 1024ull * 1024ull + 1ull);
        out.push_back ({ "payload size above the limit", b });
        b = good;
        b[24] ^= 0x01;
        out.push_back ({ "payload checksum changed", b });
    }
    return out;
}
} // namespace

int main (int argc, char** argv)
{
    int first = 1;
    // --locks: each bake's lock as tools/bake_lock.py lists it, by its packed name.
    std::map<std::string, std::pair<std::string, std::string>> locks; // packed name -> (bake file, lock or "-")
    std::map<std::string, bool> locksSeen;
    if (argc >= 3 && std::string (argv[1]) == "--locks")
    {
        std::ifstream list (argv[2]);
        if (! list)
        {
            std::fprintf (stderr, "CymbalisUnpackCheck: cannot read %s\n", argv[2]);
            return 2;
        }
        std::string line;
        while (std::getline (list, line))
        {
            std::istringstream fields (line);
            std::string file, lock;
            if (! (fields >> file >> lock))
                continue;
            locks[cymbalis::packed::packName (file)] = { file, lock };
            locksSeen[cymbalis::packed::packName (file)] = false;
        }
        first = 3;
    }
    if (argc <= first)
    {
        std::fprintf (stderr, "usage: CymbalisUnpackCheck [--locks LOCKS.txt] FILE.bake.pack ...\n");
        return 2;
    }
    int failures = 0;
    int locksSame = 0;

    for (int k = 0; k < cymbalis::kNumPresets; ++k)
        for (int part = 0; part < cymbalis::partCount (k); ++part) // every bake, each part's in a preset made of parts
        {
            const char* file = cymbalis::partBakeFile (k, part);
            const auto a = cymbalis::packed::packName (file);
            const auto b = cymbalis::packed::resourceName (file).toStdString();
            if (a != b)
            {
                std::printf ("%s: packed name %s, the JUCE code's %s: DIFFERENT\n", file, a.c_str(), b.c_str());
                ++failures;
            }
        }
    for (const char* name : { "nova_ride.bake.json", "x.json.json", "no_extension", "" })
        if (cymbalis::packed::packName (name) != cymbalis::packed::resourceName (name).toStdString())
        {
            std::printf ("packed name of \"%s\": DIFFERENT\n", name);
            ++failures;
        }

    for (int i = first; i < argc; ++i)
    {
        std::ifstream in (argv[i], std::ios::binary);
        const Bytes good ((std::istreambuf_iterator<char> (in)), std::istreambuf_iterator<char>());
        if (! in.good() && ! in.eof())
        {
            std::printf ("%s: cannot be read\n", argv[i]);
            ++failures;
            continue;
        }
        std::string name = argv[i];
        if (const auto slash = name.find_last_of ('/'); slash != std::string::npos)
            name = name.substr (slash + 1);

        const auto check = [&] (const Bytes& bytes, Outcome& layer) {
            layer = run ([&] { return cymbalis::packed::read (bytes.data(), bytes.size(), name); });
            const auto juce = run ([&] { return cymbalis::packed::unpack (bytes.data(), bytes.size(), name); });
            return same (layer, juce);
        };

        Outcome layer;
        const bool goodSame = check (good, layer);
        int damagedSame = 0, damagedErrors = 0;
        std::vector<std::string> different;
        if (! goodSame)
            different.push_back ("the packed preset itself");
        const auto copies = damagedCopies (good);
        for (const auto& d : copies)
        {
            Outcome o;
            if (check (d.bytes, o))
            {
                ++damagedSame;
                damagedErrors += o.ok ? 0 : 1;
            }
            else
                different.push_back (d.what);
        }
        std::printf ("%s: %zu bytes, %s; %d of %zu damaged copies the same (%d errors, %d trees)%s\n", name.c_str(), good.size(),
                     goodSame ? (layer.ok ? "the same tree" : ("the same error: " + layer.error).c_str()) : "DIFFERENT", damagedSame,
                     copies.size(), damagedErrors, damagedSame - damagedErrors, different.empty() ? "" : ": DIFFERENT");
        for (const auto& w : different)
            std::printf ("  DIFFERENT: %s\n", w.c_str());
        if (! layer.ok && goodSame)
        {
            std::printf ("  %s does not unpack\n", name.c_str());
            ++failures;
        }
        failures += (int) different.size();

        if (! locks.empty() && layer.ok)
        {
            const auto listed = locks.find (name);
            std::string mine;
            try
            {
                mine = cymbalis::delta::isDelta (layer.tree) ? "-" : cymbalis::delta::lock (layer.tree);
            }
            catch (const std::exception& e)
            {
                mine = std::string ("(") + e.what() + ")";
            }
            if (listed == locks.end())
            {
                std::printf ("  lock %s: not on the list of locks: DIFFERENT\n", mine.c_str());
                ++failures;
            }
            else
            {
                locksSeen[name] = true;
                const bool sameLock = listed->second.second == mine;
                std::printf ("  lock %s, %s's %s: %s\n", mine.c_str(), listed->second.first.c_str(), listed->second.second.c_str(),
                             sameLock ? "the same" : "DIFFERENT");
                locksSame += sameLock ? 1 : 0;
                failures += sameLock ? 0 : 1;
            }
        }
    }
    for (const auto& [packedName, seen] : locksSeen)
        if (! seen)
        {
            std::printf ("%s: on the list of locks, not among the packed presets: DIFFERENT\n", locks[packedName].first.c_str());
            ++failures;
        }
    if (! locks.empty())
        std::printf ("locks: %d of %zu the same as tools/bake_lock.py's\n", locksSame, locks.size());
    std::printf (failures == 0 ? "unpack check: every preset the same\n" : "unpack check: %d DIFFERENT\n", failures);
    return failures == 0 ? 0 : 1;
}
