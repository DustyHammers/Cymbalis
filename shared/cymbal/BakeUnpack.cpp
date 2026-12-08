#include "BakeUnpack.h"

#include "Bake.h"

#include <zlib.h>

#include <algorithm>
#include <cstdint>
#include <cstring>
#include <utility>
#include <vector>

namespace cymbalis::packed
{

namespace
{
// Format 1 (plugin/PackedBake.h): the same constants as the packer's.
constexpr char kMagic[8] = { 'C', 'Y', 'M', 'B', 'P', 'A', 'C', 'K' };
constexpr std::uint32_t kFormatVersion = 1;
constexpr std::size_t kHeaderSize = 32;
constexpr std::uint64_t kMaxPayload = 512u * 1024u * 1024u; // far above any bake

enum Tag : std::uint8_t
{
    tagNull = 0,
    tagFalse = 1,
    tagTrue = 2,
    tagNumber = 3,
    tagString = 4,
    tagArray = 5,
    tagObject = 6,
    tagF64Array = 7, // an array of numbers only
    tagI32Array = 8  // an array of numbers that are all exactly int32
};

std::uint32_t littleEndian32 (const std::uint8_t* p) noexcept
{
    return (std::uint32_t) p[0] | ((std::uint32_t) p[1] << 8) | ((std::uint32_t) p[2] << 16) | ((std::uint32_t) p[3] << 24);
}

std::uint64_t littleEndian64 (const std::uint8_t* p) noexcept
{
    return (std::uint64_t) littleEndian32 (p) | ((std::uint64_t) littleEndian32 (p + 4) << 32);
}

std::uint64_t fnv1a64 (const void* data, std::size_t size) noexcept
{
    std::uint64_t h = 0xcbf29ce484222325ULL;
    const auto* p = static_cast<const std::uint8_t*> (data);
    for (std::size_t i = 0; i < size; ++i)
    {
        h ^= p[i];
        h *= 0x100000001b3ULL;
    }
    return h;
}

// Inflates the zlib stream into `out` and returns how many bytes it counted, the way the JUCE unpack
// does (packed::unpack in plugin/PackedBake.cpp reading through juce::GZIPDecompressorInputStream, zlib
// format): reads of at most 1 MB until `out` is full or a read gives nothing; within a read, input
// taken 32 KB at a time, as the stream reads its source; the stream's end, the end of the input or a
// dictionary ends it, and damage ends it without counting what the failing call wrote. So the same
// bytes decompress to the same count, damaged or not, and unpack to the same tree or the same error.
class ZlibReader
{
public:
    ZlibReader (const std::uint8_t* in, std::size_t inSize) : source (in), sourceLeft (inSize)
    {
        valid = inflateInit (&zs) == Z_OK;
    }
    ~ZlibReader()
    {
        if (valid)
            inflateEnd (&zs);
    }
    ZlibReader (const ZlibReader&) = delete;
    ZlibReader& operator= (const ZlibReader&) = delete;

    // GZIPDecompressorInputStream::read
    int read (std::uint8_t* dest, int howMany)
    {
        if (howMany <= 0 || eof)
            return 0;
        int numRead = 0;
        while (! error)
        {
            const int n = nextBlock (dest, (unsigned) howMany);
            if (n == 0)
            {
                if (finished || needsDictionary || ! valid)
                {
                    eof = true;
                    return numRead;
                }
                if (dataSize == 0)
                {
                    const std::size_t take = std::min<std::size_t> (sourceLeft, kInputChunk);
                    if (take == 0)
                    {
                        eof = true;
                        return numRead;
                    }
                    data = source;
                    dataSize = take;
                    source += take;
                    sourceLeft -= take;
                }
            }
            else
            {
                numRead += n;
                howMany -= n;
                dest += n;
                if (howMany <= 0)
                    return numRead;
            }
        }
        return 0;
    }

private:
    static constexpr std::size_t kInputChunk = 32768; // GZIPDecompressHelper::gzipDecompBufferSize

    // GZIPDecompressHelper::doNextBlock
    int nextBlock (std::uint8_t* dest, unsigned destSize)
    {
        if (! valid || data == nullptr || finished)
            return 0;
        zs.next_in = const_cast<Bytef*> (reinterpret_cast<const Bytef*> (data));
        zs.avail_in = (uInt) dataSize;
        zs.next_out = reinterpret_cast<Bytef*> (dest);
        zs.avail_out = (uInt) destSize;
        switch (inflate (&zs, Z_PARTIAL_FLUSH))
        {
            case Z_STREAM_END:
                finished = true;
                [[fallthrough]];
            case Z_OK:
                data += dataSize - zs.avail_in;
                dataSize = zs.avail_in;
                return (int) (destSize - zs.avail_out);
            case Z_NEED_DICT:
                needsDictionary = true;
                data += dataSize - zs.avail_in;
                dataSize = zs.avail_in;
                break;
            case Z_DATA_ERROR:
            case Z_MEM_ERROR:
                error = true;
                break;
            default: break;
        }
        return 0;
    }

    z_stream zs {};
    const std::uint8_t* source;
    std::size_t sourceLeft;
    const std::uint8_t* data = nullptr;
    std::size_t dataSize = 0;
    bool valid = false, finished = false, needsDictionary = false, error = false, eof = false;
};

std::size_t inflateInto (const std::uint8_t* in, std::size_t inSize, std::vector<std::uint8_t>& out)
{
    ZlibReader zlib (in, inSize);
    std::size_t got = 0;
    while (got < out.size())
    {
        const int n = zlib.read (out.data() + got, (int) std::min<std::size_t> (out.size() - got, 1 << 20));
        if (n <= 0)
            break;
        got += (std::size_t) n;
    }
    return got;
}

// Reads the payload, every read checked against its end.
class Reader
{
public:
    Reader (const std::uint8_t* data, std::size_t size, const std::string& n) : p (data), end (data + size), name (n) {}

    json::Value value (int depth)
    {
        if (depth > 64)
            damaged ("nesting too deep");
        const auto tag = byte();
        switch (tag)
        {
            case tagNull: return json::Value::makeNull();
            case tagFalse: return json::Value::makeBool (false);
            case tagTrue: return json::Value::makeBool (true);
            case tagNumber: return json::Value::makeNumber (f64());
            case tagString: return json::Value::makeString (text());
            case tagArray:
            {
                const auto n = count (1);
                std::vector<json::Value> items;
                items.reserve (n);
                for (std::size_t i = 0; i < n; ++i)
                    items.push_back (value (depth + 1));
                return json::Value::makeArray (std::move (items));
            }
            case tagObject:
            {
                const auto n = count (5);
                std::vector<std::pair<std::string, json::Value>> members;
                members.reserve (n);
                for (std::size_t i = 0; i < n; ++i)
                {
                    auto key = text();
                    members.emplace_back (std::move (key), value (depth + 1));
                }
                return json::Value::makeObject (std::move (members));
            }
            case tagF64Array:
            case tagI32Array:
            {
                const bool ints = tag == tagI32Array;
                const auto n = count (ints ? 4 : 8);
                std::vector<json::Value> items;
                items.reserve (n);
                for (std::size_t i = 0; i < n; ++i)
                    items.push_back (json::Value::makeNumber (ints ? (double) i32() : f64()));
                return json::Value::makeArray (std::move (items));
            }
            default: damaged ("unknown tag");
        }
    }

    bool atEnd() const { return p == end; }

    [[noreturn]] void damaged (const char* what) const
    {
        throw BakeError (name + ": the packed preset is damaged (" + what + ")");
    }

private:
    const std::uint8_t* need (std::size_t n)
    {
        if ((std::size_t) (end - p) < n)
            damaged ("truncated");
        const auto* at = p;
        p += n;
        return at;
    }
    std::uint8_t byte() { return *need (1); }
    std::uint32_t u32() { return littleEndian32 (need (4)); }
    std::int32_t i32() { return (std::int32_t) u32(); }
    double f64()
    {
        const std::uint64_t u = littleEndian64 (need (8));
        double x;
        std::memcpy (&x, &u, sizeof x);
        return x;
    }
    // A count of items at least `minBytes` each: more than the rest of the payload holds
    // means damage, not a huge allocation.
    std::size_t count (std::size_t minBytes)
    {
        const std::size_t n = u32();
        if (n > (std::size_t) (end - p) / minBytes)
            damaged ("bad count");
        return n;
    }
    std::string text()
    {
        const std::size_t n = count (1);
        const auto* s = need (n);
        return std::string (reinterpret_cast<const char*> (s), n);
    }

    const std::uint8_t* p;
    const std::uint8_t* const end;
    const std::string& name;
};
} // namespace

std::string packName (const std::string& bakeFile)
{
    const auto i = bakeFile.rfind (".json");
    return (i == std::string::npos ? bakeFile : bakeFile.substr (0, i)) + ".pack";
}

json::Value read (const void* data, std::size_t size, const std::string& name)
{
    const auto* bytes = static_cast<const std::uint8_t*> (data);
    if (data == nullptr || size < kHeaderSize || std::memcmp (bytes, kMagic, sizeof kMagic) != 0)
        throw BakeError (name + ": not a packed preset");
    const auto version = littleEndian32 (bytes + 8);
    if (version != kFormatVersion)
        throw BakeError (name + ": packed preset format " + std::to_string (version) + ", this plugin reads format "
                         + std::to_string (kFormatVersion));
    const auto payloadSize = littleEndian64 (bytes + 16);
    const auto checksum = littleEndian64 (bytes + 24);
    if (payloadSize > kMaxPayload)
        throw BakeError (name + ": the packed preset is damaged (bad size)");

    std::vector<std::uint8_t> payload ((std::size_t) payloadSize);
    if (inflateInto (bytes + kHeaderSize, size - kHeaderSize, payload) != payload.size())
        throw BakeError (name + ": the packed preset is damaged (it does not decompress to its size)");
    if (fnv1a64 (payload.data(), payload.size()) != checksum)
        throw BakeError (name + ": the packed preset fails its checksum");

    Reader reader (payload.data(), payload.size(), name);
    auto root = reader.value (0);
    if (! reader.atEnd())
        reader.damaged ("data after the end");
    return root;
}

} // namespace cymbalis::packed
