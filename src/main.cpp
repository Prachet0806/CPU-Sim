#include <exception>
#include <iomanip>
#include <iostream>

#include "arch/Pipeline.h"
#include "arch/Cache.h"
#include "arch/BranchPredictor.h"
#include "config/Config.h"
#include "sim/Simulator.h"
#include "workload/MatMulWorkload.h"
#include "workload/Conv1DWorkload.h"
#include "workload/BranchWorkload.h"

namespace
{
using config::SimConfig;

const char* ipc_model(const SimConfig& config)
{
    return config.front_end_flush ? "with_front_end_flush" : "effective_with_abstract_branch_penalty";
}

double branch_accuracy(const sim::SimStats& stats)
{
    return static_cast<double>(stats.branch_predictions - stats.branch_mispredicts) /
           static_cast<double>(stats.branch_predictions);
}

void print_json_output(const SimConfig& config, const sim::SimStats& stats, double ipc, bool truncated)
{
    std::cout << "{\n";
    std::cout << "  \"workload\": \""
              << (config.workload_type == SimConfig::WorkloadType::MATMUL   ? "matmul"
                  : config.workload_type == SimConfig::WorkloadType::CONV1D ? "conv1d"
                                                                            : "branch")
              << "\",\n";
    if (config.workload_type == SimConfig::WorkloadType::BRANCH)
    {
        std::cout << "  \"branch_count\": " << config.branch_count << ",\n";
        std::cout << "  \"branch_pattern\": \"" << config::name(config.branch_pattern) << "\",\n";
    }
    if (config.max_instructions != std::numeric_limits<uint64_t>::max())
    {
        std::cout << "  \"max_instructions\": " << config.max_instructions << ",\n";
    }
    if (config.max_pipeline_cycles != std::numeric_limits<uint64_t>::max())
    {
        std::cout << "  \"max_pipeline_cycles\": " << config.max_pipeline_cycles << ",\n";
    }
    std::cout << "  \"l1_cache_size\": " << config.l1_size << ",\n";
    std::cout << "  \"l1_line_size\": " << config.l1_line_size << ",\n";
    std::cout << "  \"l1_associativity\": " << config.l1_associativity << ",\n";
    std::cout << "  \"l1_hit_latency\": " << config.l1_hit_latency << ",\n";
    std::cout << "  \"l1_miss_latency\": " << config.l1_miss_latency << ",\n";
    std::cout << "  \"pipeline_stages\": " << config.pipeline_stages << ",\n";
    std::cout << "  \"pipeline_issue_width\": " << config.pipeline_issue_width << ",\n";
    std::cout << "  \"bp_accuracy\": " << config.bp_accuracy << ",\n";
    std::cout << "  \"bp_predictor\": \"" << config::name(config.bp_predictor) << "\",\n";
    std::cout << "  \"bp_mispredict_penalty\": " << config.bp_mispredict_penalty << ",\n";
    std::cout << "  \"instructions_retired\": " << stats.instructions << ",\n";
    std::cout << "  \"truncated\": " << (truncated ? "true" : "false") << ",\n";
    std::cout << "  \"total_cycles\": " << stats.cycles << ",\n";
    std::cout << "  \"ipc\": " << std::fixed << std::setprecision(2) << ipc << ",\n";
    std::cout << "  \"ipc_model\": \"" << ipc_model(config) << "\",\n";
    std::cout << "  \"cache_misses\": " << stats.cache_misses << ",\n";
    std::cout << "  \"cache_hits\": " << stats.cache_hits << ",\n";
    std::cout << "  \"cache_accesses\": " << stats.cache_accesses << ",\n";
    std::cout << "  \"branch_mispredicts\": " << stats.branch_mispredicts << ",\n";
    std::cout << "  \"branch_predictions\": " << stats.branch_predictions << ",\n";
    std::cout << "  \"branch_accuracy\": ";
    if (stats.branch_predictions != 0)
        std::cout << std::setprecision(6) << branch_accuracy(stats);
    else
        std::cout << "null";
    std::cout << "\n";
    std::cout << "}\n";
}

void progress_callback(uint64_t instructions, uint64_t cycles)
{
    std::cerr << "[PROGRESS] Instructions: " << instructions << ", Cycles: " << cycles << "\n";
}

} // namespace

int main(int argc, char* argv[])
{
    SimConfig config;
    const auto cli_result = config::parse_cli(argc, argv, config);
    if (cli_result != config::CliResult::RUN)
        return cli_result == config::CliResult::ERROR ? 1 : 0;

    // Create hardware components
    arch::PipelineConfig pipe_cfg{config.pipeline_stages, config.pipeline_issue_width, config.front_end_flush};
    arch::CacheConfig cache_cfg{config.l1_size, config.l1_line_size, config.l1_associativity, config.l1_hit_latency,
                                config.l1_miss_latency};
    arch::BranchPredictorConfig bp_cfg{config.bp_accuracy, config.bp_mispredict_penalty, config.bp_predictor};

    arch::Pipeline pipeline(pipe_cfg);
    arch::Cache cache(cache_cfg);
    arch::BranchPredictor bp(bp_cfg);

    // Create workload
    workload::MatMulWorkload matmul_workload(config.matmul_n);
    workload::Conv1DWorkload conv1d_workload(config.conv1d_input_len, config.conv1d_kernel_size);
    workload::BranchWorkload branch_workload(config.branch_count, config.branch_pattern);
    workload::Workload& workload =
        (config.workload_type == SimConfig::WorkloadType::MATMUL)   ? static_cast<workload::Workload&>(matmul_workload)
        : (config.workload_type == SimConfig::WorkloadType::CONV1D) ? static_cast<workload::Workload&>(conv1d_workload)
                                                                    : static_cast<workload::Workload&>(branch_workload);

    // Run simulation
    sim::Simulator simulator(pipeline, cache, bp);

    if (config.show_progress)
    {
        simulator.set_progress_callback(progress_callback, config.progress_interval);
    }

    sim::SimStats stats;
    try
    {
        stats = simulator.run(workload, config.max_instructions, config.max_pipeline_cycles);
    }
    catch (const std::exception& error)
    {
        std::cerr << "Error: " << error.what() << "\n";
        return 1;
    }
    const bool truncated = workload.has_next();

    // Report results
    double ipc = stats.cycles > 0 ? static_cast<double>(stats.instructions) / static_cast<double>(stats.cycles) : 0.0;

    if (config.json_output)
    {
        print_json_output(config, stats, ipc, truncated);
    }
    else
    {
        std::cout << "\n[SIMULATION COMPLETE]\n";
        std::cout << "Workload:             "
                  << (config.workload_type == SimConfig::WorkloadType::MATMUL   ? "Matrix Multiplication"
                      : config.workload_type == SimConfig::WorkloadType::CONV1D ? "Conv1D"
                                                                                : "Branch")
                  << "\n";
        if (config.workload_type == SimConfig::WorkloadType::MATMUL)
        {
            std::cout << "Matrix Size (N):      " << config.matmul_n << "\n";
        }
        else if (config.workload_type == SimConfig::WorkloadType::CONV1D)
        {
            std::cout << "Input Length:         " << config.conv1d_input_len << "\n";
            std::cout << "Kernel Size:          " << config.conv1d_kernel_size << "\n";
        }
        else
        {
            std::cout << "Branch Count:         " << config.branch_count << "\n";
            std::cout << "Branch Pattern:       " << config::name(config.branch_pattern) << "\n";
        }
        std::cout << "L1 Cache Size:        " << config.l1_size << " Bytes\n";
        std::cout << "L1 Line Size:         " << config.l1_line_size << " Bytes\n";
        std::cout << "L1 Associativity:     " << config.l1_associativity << "-way\n";
        std::cout << "Pipeline Stages:      " << config.pipeline_stages << "\n";
        std::cout << "Issue Width:          " << config.pipeline_issue_width << "\n";
        std::cout << "Branch Predictor:     " << config::name(config.bp_predictor) << "\n";
        if (config.bp_predictor == arch::PredictorKind::PROBABILISTIC)
            std::cout << "Configured Accuracy:  " << config.bp_accuracy << "\n";
        std::cout << "BP Mispredict Penalty:" << config.bp_mispredict_penalty << " cycles\n";
        std::cout << "--------------------------------\n";
        std::cout << "Instructions Retired: " << stats.instructions << "\n";
        std::cout << "Truncated:           " << (truncated ? "Yes" : "No") << "\n";
        std::cout << "Total Cycles:         " << stats.cycles << "\n";
        std::cout << "Effective IPC:        " << std::fixed << std::setprecision(2) << ipc << "\n";
        std::cout << "IPC Model:            " << ipc_model(config) << "\n";
        if (config.max_instructions != std::numeric_limits<uint64_t>::max())
        {
            std::cout << "Instruction Limit:    " << config.max_instructions << "\n";
        }
        if (config.max_pipeline_cycles != std::numeric_limits<uint64_t>::max())
        {
            std::cout << "Pipeline Cycle Limit: " << config.max_pipeline_cycles << "\n";
        }
        std::cout << "--------------------------------\n";
        std::cout << "Cache Accesses:       " << stats.cache_accesses << "\n";
        std::cout << "Cache Hits:           " << stats.cache_hits << "\n";
        std::cout << "Cache Misses:         " << stats.cache_misses << "\n";
        std::cout << "Branch Predictions:   " << stats.branch_predictions << "\n";
        std::cout << "Branch Mispredicts:   " << stats.branch_mispredicts << "\n";
        if (stats.branch_predictions != 0)
            std::cout << "Branch Accuracy:      " << 100.0 * branch_accuracy(stats) << "%\n";
        std::cout << "--------------------------------\n";
    }

    return 0;
}
