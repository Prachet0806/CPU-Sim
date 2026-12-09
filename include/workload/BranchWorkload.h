// include/workload/BranchWorkload.h
#pragma once
#include "Workload.h"
#include <cstdint>

namespace workload
{

enum class BranchPattern
{
    LOOP,
    ALTERNATING,
    CORRELATED,
    RANDOM
};

/**
 * @brief Branch-heavy workload for exercising branch prediction.
 *
 * Generates a stream of alternating ALU and BRANCH instructions so that the
 * branch predictor, abstract misprediction penalty, and branch statistics
 * can be exercised and measured. The instruction stream does not redirect.
 *
 * Branch instructions carry a recurring static PC and a synthetic outcome.
 */
class BranchWorkload : public Workload
{
  public:
    /**
     * @brief Construct BranchWorkload.
     * @param branch_count Number of BRANCH instructions to emit (each paired
     *                     with a preceding ALU instruction)
     */
    explicit BranchWorkload(uint64_t branch_count, BranchPattern pattern = BranchPattern::LOOP);

    bool has_next() const override;
    arch::Instruction next() const override;
    void reset() override;

  private:
    BranchPattern pattern_;
    uint64_t total_instructions_;
    mutable uint64_t current_instruction_ = 0;

    arch::Instruction instruction_at(uint64_t index) const;
};

} // namespace workload
