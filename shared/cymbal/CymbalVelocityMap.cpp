#include "CymbalVelocityMap.h"

#include <cmath>
#include <cstdlib>

namespace cymbalis::velocitymap
{

namespace
{
// A value with at most four decimals, written and read without the C locale's help (a host may set any).
std::string number (float v)
{
    const long long q = std::llround ((double) v * 10000.0);
    const long long a = q < 0 ? -q : q;
    std::string s = (q < 0 ? "-" : "") + std::to_string (a / 10000);
    const long long frac = a % 10000;
    if (frac != 0)
    {
        std::string f = std::to_string (frac);
        f = std::string (4 - f.size(), '0') + f;
        while (! f.empty() && f.back() == '0')
            f.pop_back();
        s += "." + f;
    }
    return s;
}

bool readNumber (const std::string& t, size_t& i, float& out)
{
    size_t k = i;
    bool neg = false;
    if (k < t.size() && (t[k] == '-' || t[k] == '+'))
        neg = t[k++] == '-';
    double v = 0.0;
    bool any = false;
    while (k < t.size() && t[k] >= '0' && t[k] <= '9')
    {
        v = v * 10.0 + (t[k++] - '0');
        any = true;
    }
    if (k < t.size() && t[k] == '.')
    {
        ++k;
        double scale = 0.1;
        while (k < t.size() && t[k] >= '0' && t[k] <= '9')
        {
            v += (t[k++] - '0') * scale;
            scale *= 0.1;
            any = true;
        }
    }
    if (! any)
        return false;
    out = (float) (neg ? -v : v);
    i = k;
    return true;
}

const char* const kLaneNames[] = { "strength", "bell1", "bell2", "swell", "pedal", "foot", "splash" };

// A row's lane name: "strength_2".
std::string rowLane (const char* lane, int slot) { return std::string (lane) + "_" + std::to_string (slot); }

// "strength_2" -> 2 for lane "strength"; -1 when the name isn't that lane's with a slot.
int rowOf (const std::string& name, const char* lane)
{
    const std::string prefix = std::string (lane) + "_";
    if (name.size() != prefix.size() + 1 || name.compare (0, prefix.size(), prefix) != 0)
        return -1;
    const int slot = name.back() - '0';
    return slot >= 0 && slot < kNumSlots ? slot : -1;
}
} // namespace

std::string curveText (const std::vector<velmap::VelPoint>& pts)
{
    std::string s;
    for (const auto& p : pts)
    {
        if (! s.empty())
            s += ' ';
        s += number (p.x) + ":" + number (p.y);
    }
    return s;
}

std::vector<velmap::VelPoint> parseCurve (const std::string& text)
{
    std::vector<velmap::VelPoint> pts;
    size_t i = 0;
    while (i < text.size())
    {
        while (i < text.size() && text[i] == ' ')
            ++i;
        if (i >= text.size())
            break;
        float x = 0.0f, y = 0.0f;
        if (readNumber (text, i, x) && i < text.size() && text[i] == ':' && readNumber (text, ++i, y))
            pts.push_back ({ x, y });
        while (i < text.size() && text[i] != ' ')
            ++i; // past anything it couldn't read
    }
    return pts;
}

std::string toText (const CymbalVelocityMap& map)
{
    std::string s;
    auto add = [&s] (const std::string& name, const std::vector<velmap::VelPoint>& pts) {
        if (! s.empty())
            s += ';';
        s += name + "=" + curveText (pts);
    };
    for (int slot = 0; slot < kNumSlots; ++slot)
        if (! map.strengthIsStandard (slot))
            add (rowLane (kLaneNames[0], slot), map.strength[(size_t) slot]);
    if (! map.bell1IsFlat())
        add (kLaneNames[1], map.bell1);
    if (! map.bell2IsFlat())
        add (kLaneNames[2], map.bell2);
    for (int i = 0; i < 2; ++i)
        if (map.swellEdited[(size_t) i])
            add (rowLane (kLaneNames[3], CymbalVelocityMap::kSwellSlots[i]), map.swell[(size_t) i]);
    if (! map.pedalIsStandard())
        add (kLaneNames[4], map.pedal);
    if (! map.footIsStandard())
        add (kLaneNames[5], map.foot);
    if (! map.splashIsStandard())
        add (kLaneNames[6], map.splash);
    return s;
}

CymbalVelocityMap fromText (const std::string& text)
{
    CymbalVelocityMap map;
    size_t i = 0;
    while (i < text.size())
    {
        size_t end = text.find (';', i);
        if (end == std::string::npos)
            end = text.size();
        const std::string part = text.substr (i, end - i);
        const size_t eq = part.find ('=');
        if (eq != std::string::npos)
        {
            const std::string name = part.substr (0, eq);
            auto pts = parseCurve (part.substr (eq + 1));
            if (name == kLaneNames[0]) // before 2026-12-27: one curve for every row
                map.strength.fill (pts);
            else if (const int row = rowOf (name, kLaneNames[0]); row >= 0)
                map.strength[(size_t) row] = std::move (pts);
            else if (name == kLaneNames[1])
                map.bell1 = std::move (pts);
            else if (name == kLaneNames[2])
                map.bell2 = std::move (pts);
            else if (name == kLaneNames[3]) // before 2026-12-27: one curve for both bow rows
            {
                map.swell.fill (pts);
                map.swellEdited.fill (true);
            }
            else if (const int bow = CymbalVelocityMap::swellIndex (rowOf (name, kLaneNames[3])); bow >= 0)
            {
                map.swell[(size_t) bow] = std::move (pts);
                map.swellEdited[(size_t) bow] = true;
            }
            else if (name == kLaneNames[4])
                map.pedal = std::move (pts);
            else if (name == kLaneNames[5])
                map.foot = std::move (pts);
            else if (name == kLaneNames[6])
                map.splash = std::move (pts);
        }
        i = end + 1;
    }
    map.sanitise();
    return map;
}

} // namespace cymbalis::velocitymap
