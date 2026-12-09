#pragma once

#include <cstddef>
#include <cstdint>
#include <iosfwd>
#include <limits>
#include <string>
#include <string_view>

#include "arch/BranchPredictor.h"
#include "workload/BranchWorkload.h"

namespace config
{
inline constexpr std::size_t max_config_bytes = 1024 * 1024;

struct SimConfig
{
    // Hardware config
    uint32_t l1_size = 32 * 1024;
    uint32_t l1_line_size = 64;
    uint32_t l1_associativity = 8;
    uint32_t l1_hit_latency = 4;
    uint32_t l1_miss_latency = 100;

    uint32_t pipeline_stages = 5;
    uint32_t pipeline_issue_width = 1;

    float bp_accuracy = 0.95f;
    uint32_t bp_mispredict_penalty = 15;
    arch::PredictorKind bp_predictor = arch::PredictorKind::PROBABILISTIC;
    bool front_end_flush = false;

    // Workload config
    enum class WorkloadType
    {
        MATMUL,
        CONV1D,
        BRANCH
    } workload_type = WorkloadType::MATMUL;
    uint32_t matmul_n = 64;
    uint32_t conv1d_input_len = 1000;
    uint32_t conv1d_kernel_size = 3;
    uint32_t branch_count = 1000;
    workload::BranchPattern branch_pattern = workload::BranchPattern::LOOP;
    uint64_t max_instructions = std::numeric_limits<uint64_t>::max();
    uint64_t max_pipeline_cycles = std::numeric_limits<uint64_t>::max();

    // Output config
    bool json_output = false;
    bool show_progress = false;
    uint64_t progress_interval = 1000000;
};

enum class CliResult
{
    RUN,
    EXIT_SUCCESSFULLY,
    ERROR
};

CliResult parse_cli(int argc, char* argv[], SimConfig& config);
bool parse_config(const std::string& content, SimConfig& config, std::ostream& errors);
std::string_view name(arch::PredictorKind predictor);
std::string_view name(workload::BranchPattern pattern);
bool parse_predictor(std::string_view text, arch::PredictorKind& predictor);
bool parse_branch_pattern(std::string_view text, workload::BranchPattern& pattern);
} // namespace config
