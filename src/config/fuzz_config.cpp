#include "Config.h"

#include <cstddef>
#include <cstdint>
#include <ostream>
#include <string>

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size)
{
    if (size > config::max_config_bytes)
        return 0;

    config::SimConfig config;
    std::ostream discard(nullptr);
    const std::string content(reinterpret_cast<const char*>(data), size);
    config::parse_config(content, config, discard);
    return 0;
}
