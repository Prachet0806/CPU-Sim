#include "workload/BranchWorkload.h"

#include <limits>
#include <stdexcept>

namespace workload
{
namespace
{
// One reproducible bit per index using SplitMix64's unsigned mixing function.
bool random_outcome(uint64_t index)
{
    uint64_t value = index + 0x9E3779B97F4A7C15ULL + 2026;
    value = (value ^ (value >> 30)) * 0xBF58476D1CE4E5B9ULL;
    value = (value ^ (value >> 27)) * 0x94D049BB133111EBULL;
    return ((value ^ (value >> 31)) & 1) != 0;
}
} // namespace

BranchWorkload::BranchWorkload(uint64_t branch_count, BranchPattern pattern) : pattern_(pattern), total_instructions_(0)
{
    if (branch_count > std::numeric_limits<uint64_t>::max() / 2)
        throw std::invalid_argument("Branch count exceeds representable instruction count");
    total_instructions_ = branch_count * 2;
}

bool BranchWorkload::has_next() const { return current_instruction_ < total_instructions_; }

arch::Instruction BranchWorkload::instruction_at(uint64_t index) const
{
    if (index % 2 == 0)
        return {arch::InstrType::ALU, 0, 0};

    const uint64_t branch = index / 2;
    uint64_t pc = 0x100;
    bool taken = false;
    switch (pattern_)
    {
    case BranchPattern::LOOP:
        taken = branch % 8 != 7;
        break;
    case BranchPattern::ALTERNATING:
        taken = branch % 2 == 0;
        break;
    case BranchPattern::CORRELATED:
        // Four static branches A/B/C/D. C repeats A; D repeats B.
        pc += 4 * (branch % 4);
        taken = random_outcome(branch % 4 < 2 ? branch : branch - 2);
        break;
    case BranchPattern::RANDOM:
        taken = random_outcome(branch);
        break;
    }
    return {arch::InstrType::BRANCH, 0, 0, taken, pc};
}

arch::Instruction BranchWorkload::next() const
{
    return has_next() ? instruction_at(current_instruction_++) : arch::Instruction{arch::InstrType::ALU, 0, 0};
}

void BranchWorkload::reset() { current_instruction_ = 0; }

} // namespace workload
