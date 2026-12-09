// src/arch/BranchPredictor.cpp
#include "arch/BranchPredictor.h"
#include <cmath>
#include <stdexcept>

namespace arch
{

BranchPredictor::BranchPredictor(const BranchPredictorConfig& cfg) : config_(cfg), rng_(12345), dist_(0.0f, 1.0f)
{
    if (!std::isfinite(cfg.accuracy) || cfg.accuracy < 0.0f || cfg.accuracy > 1.0f)
    {
        throw std::invalid_argument("Branch prediction accuracy must be in [0, 1]");
    }
    counters_.fill(1); // Weakly not taken.
}

BranchResolution BranchPredictor::record(bool mispredicted)
{
    ++total_predictions_;
    if (mispredicted)
        ++mispredictions_;
    return {mispredicted, mispredicted ? config_.mispredict_penalty_cycles : 0U};
}

uint32_t BranchPredictor::predict(uint64_t pc)
{
    // The legacy API has no outcome; use its historical probabilistic behavior.
    return resolve(pc, false, std::nullopt).penalty;
}

std::optional<BranchDirection> BranchPredictor::predict_direction(uint64_t pc) const
{
    if (config_.kind == PredictorKind::PROBABILISTIC)
        return std::nullopt;
    if (config_.kind == PredictorKind::STATIC_TAKEN)
        return BranchDirection{true, 0};

    size_t index = static_cast<size_t>((pc >> 2) & (table_size_ - 1));
    if (config_.kind == PredictorKind::GSHARE)
        index ^= history_;
    return BranchDirection{counters_[index] >= 2, index};
}

BranchResolution BranchPredictor::resolve(uint64_t, bool taken, std::optional<BranchDirection> prediction)
{
    if (!prediction)
        return record(config_.accuracy == 0.0f || (config_.accuracy < 1.0f && dist_(rng_) > config_.accuracy));

    if (config_.kind == PredictorKind::BIMODAL || config_.kind == PredictorKind::GSHARE)
    {
        auto& counter = counters_.at(prediction->index);
        if (taken && counter < 3)
            ++counter;
        else if (!taken && counter > 0)
            --counter;
    }
    if (config_.kind == PredictorKind::GSHARE)
        history_ = ((history_ << 1) | static_cast<size_t>(taken)) & (table_size_ - 1);
    return record(prediction->taken != taken);
}

} // namespace arch
