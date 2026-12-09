// include/arch/BranchPredictor.h
#pragma once
#include <cstdint>
#include <random>
#include <array>
#include "arch/Pipeline.h"

namespace arch
{

enum class PredictorKind
{
    PROBABILISTIC,
    STATIC_TAKEN,
    BIMODAL,
    GSHARE
};

/**
 * @brief Configuration parameters for the branch predictor.
 */
struct BranchPredictorConfig
{
    float accuracy = 0.0f;                  ///< Prediction accuracy (0.0 to 1.0)
    uint32_t mispredict_penalty_cycles = 0; ///< Penalty in cycles on misprediction
    PredictorKind kind = PredictorKind::PROBABILISTIC;
};

/**
 * @brief Direction predictors and legacy seeded accuracy model.
 */
class BranchPredictor : public BranchPredictorInterface
{
  public:
    /**
     * @brief Construct branch predictor with given configuration.
     * @param cfg Branch predictor configuration
     */
    explicit BranchPredictor(const BranchPredictorConfig& cfg);

    // Prevent copying and moving (RNG state should not be duplicated)
    BranchPredictor(const BranchPredictor&) = delete;
    BranchPredictor& operator=(const BranchPredictor&) = delete;
    BranchPredictor(BranchPredictor&&) = delete;
    BranchPredictor& operator=(BranchPredictor&&) = delete;

    /**
     * @brief Predict branch outcome.
     * @param pc Program counter of the branch instruction
     * @return Penalty cycles (0 if correct, mispredict_penalty_cycles if mispredicted)
     */
    uint32_t predict(uint64_t pc) override;
    std::optional<BranchDirection> predict_direction(uint64_t pc) const override;
    BranchResolution resolve(uint64_t pc, bool taken, std::optional<BranchDirection> prediction) override;
    uint64_t total_predictions() const { return total_predictions_; }
    uint64_t mispredictions() const { return mispredictions_; }

  private:
    static constexpr size_t table_size_ = 256;
    std::array<uint8_t, table_size_> counters_;
    size_t history_ = 0;
    BranchResolution record(bool mispredicted);
    BranchPredictorConfig config_;
    uint64_t total_predictions_ = 0;
    uint64_t mispredictions_ = 0;
    std::mt19937 rng_;
    std::uniform_real_distribution<float> dist_;
};

} // namespace arch
