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

const char* const kLaneNames[] = { "strength", "bell1", "bell2", "swell", "pedal" };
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
    auto add = [&s] (const char* name, const std::vector<velmap::VelPoint>& pts) {
        if (! s.empty())
            s += ';';
        s += std::string (name) + "=" + curveText (pts);
    };
    if (! map.strengthIsStandard())
        add (kLaneNames[0], map.strength);
    if (! map.bell1IsFlat())
        add (kLaneNames[1], map.bell1);
    if (! map.bell2IsFlat())
        add (kLaneNames[2], map.bell2);
    if (map.swellEdited)
        add (kLaneNames[3], map.swell);
    if (! map.pedalIsStandard())
        add (kLaneNames[4], map.pedal);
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
            if (name == kLaneNames[0])
                map.strength = std::move (pts);
            else if (name == kLaneNames[1])
                map.bell1 = std::move (pts);
            else if (name == kLaneNames[2])
                map.bell2 = std::move (pts);
            else if (name == kLaneNames[3])
            {
                map.swell = std::move (pts);
                map.swellEdited = true;
            }
            else if (name == kLaneNames[4])
                map.pedal = std::move (pts);
        }
        i = end + 1;
    }
    map.sanitise();
    return map;
}

} // namespace cymbalis::velocitymap
