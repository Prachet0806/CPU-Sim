#pragma once

#include <cmath>
#include <cstdint>
#include <limits>
#include <string>

namespace config
{
inline bool parse_uint(const std::string& str, uint32_t& out)
{
    if (str.empty())
        return false;
    // Reject negative-looking input (stoul would wrap to a huge unsigned)
    if (str[0] == '-')
        return false;
    try
    {
        size_t pos;
        unsigned long long val = std::stoull(str, &pos);
        if (pos != str.size() || val > std::numeric_limits<uint32_t>::max())
            return false;
        out = static_cast<uint32_t>(val);
        return true;
    }
    catch (...)
    {
        return false;
    }
}

inline bool parse_uint64(const std::string& str, uint64_t& out)
{
    if (str.empty() || str[0] == '-')
        return false;
    try
    {
        size_t pos;
        const unsigned long long value = std::stoull(str, &pos);
        if (pos != str.size())
            return false;
        out = static_cast<uint64_t>(value);
        return true;
    }
    catch (...)
    {
        return false;
    }
}

inline bool parse_float(const std::string& str, float& out)
{
    try
    {
        size_t pos;
        float val = std::stof(str, &pos);
        if (pos != str.size() || !std::isfinite(val))
            return false;
        out = val;
        return true;
    }
    catch (...)
    {
        return false;
    }
}

} // namespace config
