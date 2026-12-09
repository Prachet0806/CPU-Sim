#include "arch/Cache.h"
#include <cstdint>
#include <iostream>

int main()
{
    uint32_t sets = 0;
    uint32_t ways = 0;
    uint32_t line_size = 0;
    if (!(std::cin >> sets >> ways >> line_size))
        return 1;

    arch::Cache cache({sets * ways * line_size, line_size, ways, 2, 9});
    uint64_t address = 0;
    while (std::cin >> address)
        std::cout << cache.access(address) << '\n';
    std::cout << cache.get_hits() << ' ' << cache.get_misses() << ' ' << cache.get_accesses() << '\n';
    return std::cin.eof() ? 0 : 1;
}
