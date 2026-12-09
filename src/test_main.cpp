#include <cstdint>
#include <cstdlib>
#include <iostream>
#include <limits>
#include <optional>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#include "arch/BranchPredictor.h"
#include "arch/Cache.h"
#include "arch/Pipeline.h"
#include "sim/Simulator.h"
#include "workload/BranchWorkload.h"
#include "workload/Conv1DWorkload.h"
#include "workload/MatMulWorkload.h"

#define CHECK(condition)                                                                                               \
    do                                                                                                                 \
    {                                                                                                                  \
        if (!(condition))                                                                                              \
        {                                                                                                              \
            std::cerr << "[FAIL] " << __func__ << " line " << __LINE__ << ": " #condition "\n";                        \
            std::exit(1);                                                                                              \
        }                                                                                                              \
    } while (false)

class CountingCache : public arch::CacheInterface
{
  public:
    explicit CountingCache(uint32_t latency = 10) : latency_(latency) {}
    uint32_t access(uint64_t) override
    {
        ++accesses;
        ++this_cycle;
        if (this_cycle > max_in_cycle)
            max_in_cycle = this_cycle;
        start_cycles.push_back(current_cycle);
        return latency_;
    }
    void new_cycle(uint32_t cycle = 0)
    {
        this_cycle = 0;
        current_cycle = cycle;
    }
    uint32_t accesses = 0;
    uint32_t this_cycle = 0;
    uint32_t max_in_cycle = 0;
    uint32_t current_cycle = 0;
    std::vector<uint32_t> start_cycles;

  private:
    uint32_t latency_;
};

class FixedPenaltyPredictor : public arch::BranchPredictorInterface
{
  public:
    uint32_t predict(uint64_t) override
    {
        ++predictions;
        return 7;
    }
    uint32_t predictions = 0;
};

class SequenceWorkload : public workload::Workload
{
  public:
    explicit SequenceWorkload(std::vector<arch::Instruction> instructions) : instructions_(std::move(instructions)) {}
    bool has_next() const override { return next_ < instructions_.size(); }
    arch::Instruction next() const override { return instructions_[next_++]; }
    void reset() override { next_ = 0; }

  private:
    std::vector<arch::Instruction> instructions_;
    mutable size_t next_ = 0;
};

void test_cache()
{
    arch::Cache cache({128, 64, 1, 1, 10});
    CHECK(cache.access(0) == 10);
    CHECK(cache.access(0) == 1);
    CHECK(cache.access(0x1000) == 10);
    CHECK(cache.access(0) == 10);
    CHECK(cache.get_accesses() == 4);
    arch::Cache associative({128, 64, 2, 1, 10});
    CHECK(associative.access(0) == 10);
    CHECK(associative.access(64) == 10);
    CHECK(associative.access(0) == 1);
    CHECK(associative.access(128) == 10); // Evicts the older line at 64.
    CHECK(associative.access(0) == 1);
    CHECK(associative.access(64) == 10);
    bool rejected = false;
    try
    {
        arch::Cache invalid({128, 0, 1, 1, 10});
    }
    catch (const std::invalid_argument&)
    {
        rejected = true;
    }
    CHECK(rejected);
}

void test_hand_computed_cache_traces()
{
    const auto trace =
        [](arch::CacheConfig config, const std::vector<uint64_t>& addresses, const std::string& outcomes, uint64_t hits)
    {
        arch::Cache cache(config);
        CHECK(addresses.size() == outcomes.size());
        for (size_t i = 0; i < addresses.size(); ++i)
        {
            CHECK(cache.access(addresses[i]) == (outcomes[i] == 'H' ? config.hit_latency : config.miss_latency));
        }
        CHECK(cache.get_hits() == hits);
        CHECK(cache.get_misses() == addresses.size() - hits);
        CHECK(cache.get_accesses() == addresses.size());
    };

    // Both sides of a line boundary, including the last byte in a line.
    trace({32, 16, 1, 2, 9}, {0, 15, 16, 31, 1, 32}, "MHMHHM", 3);
    // Set 0 conflicts; the line in set 1 survives.
    trace({32, 16, 1, 2, 9}, {0, 16, 32, 16, 0, 32}, "MMMHMM", 1);
    // Refresh A before bringing in C; B is the victim.
    trace({32, 16, 2, 2, 9}, {0, 16, 0, 32, 0, 16}, "MMHMHM", 2);
    // Touching the current MRU twice leaves the other ranks unchanged.
    trace({64, 16, 4, 2, 9}, {0, 16, 32, 48, 48, 49, 64, 16, 0}, "MMMMHHMHM", 3);
    // Promote an interior rank in a full set, then evict the two oldest lines.
    trace({64, 16, 4, 2, 9}, {0, 16, 32, 48, 16, 64, 80, 16, 32}, "MMMMHMMHM", 2);
    // An access to set 1 cannot refresh or evict any way in set 0.
    trace({64, 16, 2, 2, 9}, {0, 32, 16, 48, 0, 80, 64, 0, 32}, "MMMMHMMHM", 2);
    // High tag bits distinguish these lines even though both select set 0.
    trace({32, 16, 1, 2, 9}, {0, 1ULL << 63, (1ULL << 63) + 15, 0, 15}, "MMHMH", 2);
}

void test_hand_derived_pipeline_cycles()
{
    using arch::InstrType;
    const auto run = [](std::vector<arch::Instruction> instructions, uint32_t width)
    {
        const auto count = instructions.size();
        SequenceWorkload workload(std::move(instructions));
        arch::Pipeline pipeline({5, width});
        arch::Cache cache({64, 16, 2, 2, 5});
        arch::BranchPredictor predictor({1.0f, 7});
        sim::Simulator simulator(pipeline, cache, predictor);
        const auto stats = simulator.run(workload);
        CHECK(stats.instructions == count);
        return stats;
    };
    // Three issue groups at width 2, plus four cycles to drain.
    CHECK(run(std::vector<arch::Instruction>(5, {InstrType::ALU, 0, 0}), 2).cycles == 7);
    // Execute occupies cycles 3 through 6, then Memory and Writeback.
    CHECK(run({{InstrType::ALU, 3, 0}}, 1).cycles == 8);
    // Miss occupies Memory in cycles 4-8. Same-line hit uses cycles 9-10.
    const auto loads = run({{InstrType::LOAD, 0, 0}, {InstrType::LOAD, 0, 15}}, 2);
    CHECK(loads.cycles == 11);
    CHECK(loads.cache_hits == 1 && loads.cache_misses == 1);
    // Same-address load waits for the store to retire in cycle 9, then enters
    // Memory in cycle 10, completes in 11, and retires in 12.
    const auto raw = run({{InstrType::STORE, 0, 0}, {InstrType::LOAD, 0, 0}}, 2);
    CHECK(raw.cycles == 12);
    CHECK(raw.raw_hazard_stalls == 6);
}

void test_pipeline_admission_and_port()
{
    arch::Pipeline pipeline({5, 2});
    CountingCache cache;
    pipeline.set_cache_interface(&cache);
    const std::vector<arch::Instruction> loads = {{arch::InstrType::LOAD, 0, 0x1000},
                                                  {arch::InstrType::LOAD, 0, 0x2000}};
    CHECK(pipeline.available_fetch_slots() == 2);
    CHECK(pipeline.push_instructions(loads, {0, 4}) == 2);
    CHECK(pipeline.available_fetch_slots() == 0);
    CHECK(pipeline.push_instructions({{arch::InstrType::ALU, 0, 0}}, {8}) == 0);
    uint32_t retired = 0;
    for (int cycle = 0; cycle < 100 && !pipeline.empty(); ++cycle)
    {
        cache.new_cycle();
        retired += pipeline.cycle();
    }
    CHECK(pipeline.empty());
    CHECK(retired == 2);
    CHECK(cache.accesses == 2);
    CHECK(cache.max_in_cycle == 1);
    CHECK(cache.start_cycles.size() == 2);
}

void test_blocking_cache_and_exact_latency()
{
    for (uint32_t latency : {1U, 2U, 10U})
    {
        arch::Pipeline pipeline({5, 2});
        CountingCache cache(latency);
        pipeline.set_cache_interface(&cache);
        CHECK(pipeline.push_instructions({{arch::InstrType::LOAD, 0, 0x1000}}, {0}) == 1);
        uint32_t retired = 0;
        uint32_t cycles = 0;
        while (!pipeline.empty() && cycles < 100)
        {
            cache.new_cycle(cycles);
            retired += pipeline.cycle();
            ++cycles;
        }
        CHECK(pipeline.empty());
        CHECK(retired == 1);
        CHECK(cache.start_cycles.size() == 1);
        CHECK(cache.start_cycles[0] == 3);
        CHECK(cycles == latency + 4);
    }

    arch::Pipeline pipeline({5, 2});
    CountingCache cache(10);
    pipeline.set_cache_interface(&cache);
    CHECK(pipeline.push_instructions({{arch::InstrType::LOAD, 0, 0x1000}, {arch::InstrType::LOAD, 0, 0x2000}},
                                     {0, 4}) == 2);
    uint32_t retired = 0;
    for (uint32_t cycle = 0; cycle < 100 && !pipeline.empty(); ++cycle)
    {
        cache.new_cycle(cycle);
        retired += pipeline.cycle();
    }
    CHECK(pipeline.empty());
    CHECK(retired == 2);
    CHECK(cache.start_cycles.size() == 2);
    CHECK(cache.start_cycles[1] - cache.start_cycles[0] == 10);
    CHECK(cache.max_in_cycle == 1);
}

void test_cache_hit_miss_timing_and_flush()
{
    arch::Pipeline pipeline({5, 1});
    arch::Cache cache({1024, 64, 1, 1, 10});
    arch::BranchPredictor predictor({1.0f, 0});
    sim::Simulator simulator(pipeline, cache, predictor);
    SequenceWorkload workload({{arch::InstrType::LOAD, 0, 0x1000}});
    const auto miss = simulator.run(workload);
    CHECK(miss.cache_misses == 1);
    CHECK(miss.cycles == 14);
    workload.reset();
    const auto hit = simulator.run(workload);
    CHECK(hit.cache_hits == 1);
    CHECK(hit.cycles == 5);

    CountingCache blocking(10);
    pipeline.set_cache_interface(&blocking);
    CHECK(pipeline.push_instructions({{arch::InstrType::LOAD, 0, 0x2000}}, {0}) == 1);
    for (uint32_t cycle = 0; cycle < 4; ++cycle)
    {
        blocking.new_cycle(cycle);
        CHECK(pipeline.cycle() == 0);
    }
    CHECK(blocking.accesses == 1);
    pipeline.flush();
    CHECK(pipeline.empty());
    CHECK(pipeline.push_instructions({{arch::InstrType::LOAD, 0, 0x3000}}, {4}) == 1);
    uint32_t retired = 0;
    for (uint32_t cycle = 4; cycle < 100 && !pipeline.empty(); ++cycle)
    {
        blocking.new_cycle(cycle);
        retired += pipeline.cycle();
    }
    CHECK(pipeline.empty());
    CHECK(retired == 1);
    CHECK(blocking.accesses == 2);
}

void test_order_and_raw_hazard()
{
    arch::Pipeline pipeline({5, 2});
    CountingCache cache;
    pipeline.set_cache_interface(&cache);
    CHECK(pipeline.push_instructions({{arch::InstrType::STORE, 0, 0x1000}, {arch::InstrType::LOAD, 0, 0x1000}},
                                     {0, 4}) == 2);
    uint32_t retired = 0;
    for (int cycle = 0; cycle < 100 && !pipeline.empty(); ++cycle)
    {
        cache.new_cycle();
        const uint32_t just_retired = pipeline.cycle();
        if (cycle < 10)
            CHECK(just_retired == 0);
        retired += just_retired;
    }
    CHECK(pipeline.empty());
    CHECK(retired == 2);
    CHECK(pipeline.raw_hazard_stalls() > 0);
    CHECK(cache.accesses == 2);

    arch::Pipeline independent({5, 2});
    CountingCache independent_cache;
    independent.set_cache_interface(&independent_cache);
    CHECK(independent.push_instructions({{arch::InstrType::LOAD, 0, 0x1000}, {arch::InstrType::ALU, 0, 0}}, {0, 4}) ==
          2);
    retired = 0;
    for (int cycle = 0; cycle < 100 && !independent.empty(); ++cycle)
    {
        independent_cache.new_cycle();
        const uint32_t just_retired = independent.cycle();
        if (cycle < 10)
            CHECK(just_retired == 0);
        retired += just_retired;
    }
    CHECK(retired == 2);
    CHECK(independent.empty());
}

void test_stall_statistics()
{
    arch::Pipeline pipeline({5, 2});
    arch::Cache cache({1024, 64, 1, 1, 10});
    arch::BranchPredictor predictor({1.0f, 7});
    sim::Simulator simulator(pipeline, cache, predictor);
    SequenceWorkload workload({{arch::InstrType::STORE, 0, 0x1000}, {arch::InstrType::LOAD, 0, 0x1000}});
    const auto stats = simulator.run(workload);
    CHECK(stats.instructions == 2);
    CHECK(stats.raw_hazard_stalls > 0);
    CHECK(stats.raw_hazard_stalls == pipeline.raw_hazard_stalls());
    CHECK(stats.structural_hazard_stalls == pipeline.structural_hazard_stalls());
}

void test_stall_event_units_and_manual_flush()
{
    arch::Pipeline pipeline({5, 4});
    CountingCache cache(10);
    pipeline.set_cache_interface(&cache);
    CHECK(pipeline.push_instructions({{arch::InstrType::LOAD, 0, 0x1000},
                                      {arch::InstrType::ALU, 0, 0},
                                      {arch::InstrType::ALU, 0, 0},
                                      {arch::InstrType::ALU, 0, 0}},
                                     {0, 4, 8, 12}) == 4);
    for (uint32_t cycle = 0; cycle < 5; ++cycle)
    {
        cache.new_cycle(cycle);
        CHECK(pipeline.cycle() == 0);
    }
    CHECK(cache.accesses == 1);
    CHECK(pipeline.structural_hazard_stalls() == 6);
    CHECK(pipeline.structural_hazard_stalls() > 5); // Several blocked instructions in one cycle.
    pipeline.flush();
    CHECK(pipeline.empty());
    CHECK(pipeline.structural_hazard_stalls() == 6); // Flush preserves lifetime counters.
    CHECK(pipeline.push_instructions({{arch::InstrType::ALU, 0, 0}}, {16}) == 1);
    uint32_t retired = 0;
    for (uint32_t cycle = 0; cycle < 20 && !pipeline.empty(); ++cycle)
    {
        retired += pipeline.cycle();
    }
    CHECK(pipeline.empty());
    CHECK(retired == 1);
    CHECK(pipeline.structural_hazard_stalls() == 6);
}

sim::SimStats run_workload(workload::Workload& workload, uint32_t width, bool mispredict = false, uint32_t penalty = 7,
                           uint64_t limit = UINT64_MAX)
{
    arch::Pipeline pipeline({5, width});
    arch::Cache cache({1024, 64, 1, 1, 10});
    arch::BranchPredictor predictor({mispredict ? 0.0f : 1.0f, penalty});
    sim::Simulator simulator(pipeline, cache, predictor);
    return simulator.run(workload, limit);
}

void test_instruction_conservation()
{
    for (uint32_t width : {1U, 2U, 8U})
    {
        workload::MatMulWorkload matmul(2);
        const auto matmul_stats = run_workload(matmul, width);
        CHECK(matmul_stats.instructions == 32);
        CHECK(matmul_stats.cache_hits + matmul_stats.cache_misses == matmul_stats.cache_accesses);

        workload::Conv1DWorkload conv(4, 2);
        CHECK(run_workload(conv, width).instructions == 24);

        workload::BranchWorkload branches(4);
        const auto branch_stats = run_workload(branches, width, true);
        CHECK(branch_stats.instructions == 8);
        CHECK(branch_stats.branch_predictions == 4);
        CHECK(branch_stats.branch_mispredicts == 4);

        workload::MatMulWorkload limited(2);
        CHECK(run_workload(limited, width, false, 7, 3).instructions == 3);
        CHECK(limited.has_next());
    }
}

void test_pipeline_cycle_limit()
{
    arch::Pipeline pipeline({5, 1});
    arch::Cache cache({1024, 64, 1, 1, 1000000});
    arch::BranchPredictor predictor({1.0f, 0});
    sim::Simulator simulator(pipeline, cache, predictor);

    SequenceWorkload load({{arch::InstrType::LOAD, 0, 0}});
    bool limit_reached = false;
    try
    {
        (void)simulator.run(load, 1, 8);
    }
    catch (const std::runtime_error& error)
    {
        limit_reached = std::string(error.what()).find("Pipeline cycle limit reached") == 0;
    }
    CHECK(limit_reached);
    CHECK(!pipeline.empty());
    pipeline.flush();

    SequenceWorkload alu({{arch::InstrType::ALU, 0, 0}});
    const auto exact = simulator.run(alu, 1, 5);
    CHECK(exact.instructions == 1);
    CHECK(exact.cycles == 5);
    CHECK(pipeline.empty());

    alu.reset();
    limit_reached = false;
    try
    {
        (void)simulator.run(alu, 1, 4);
    }
    catch (const std::runtime_error& error)
    {
        limit_reached = std::string(error.what()).find("Pipeline cycle limit reached") == 0;
    }
    CHECK(limit_reached);
    pipeline.flush();
    SequenceWorkload empty({});
    CHECK(simulator.run(empty, 0, 0).cycles == 0);

    arch::Pipeline branch_pipeline({5, 1});
    arch::BranchPredictor branch_predictor({0.0f, 1000});
    sim::Simulator branch_simulator(branch_pipeline, cache, branch_predictor);
    SequenceWorkload branch({{arch::InstrType::BRANCH, 0, 0}});
    const auto branch_stats = branch_simulator.run(branch, 1, 5);
    CHECK(branch_stats.instructions == 1);
    CHECK(branch_stats.cycles == 1005); // Abstract penalty does not consume pipeline cycles.
}

void test_branch_penalty_and_zero_penalty_stats()
{
    for (uint32_t width : {1U, 2U, 4U})
    {
        workload::BranchWorkload correct(5);
        workload::BranchWorkload incorrect(5);
        const auto hit = run_workload(correct, width);
        const auto miss = run_workload(incorrect, width, true, 7);
        CHECK(hit.instructions == 10);
        CHECK(miss.instructions == 10);
        CHECK(miss.branch_predictions == 5);
        CHECK(miss.branch_mispredicts == 5);
        CHECK(miss.cycles == hit.cycles + 35);
    }

    workload::BranchWorkload zero(3);
    const auto zero_stats = run_workload(zero, 2, true, 0);
    CHECK(zero_stats.branch_mispredicts == 3);
    CHECK(zero_stats.instructions == 6);

    SequenceWorkload simultaneous(std::vector<arch::Instruction>(8, {arch::InstrType::BRANCH, 0, 0}));
    const auto large = run_workload(simultaneous, 8, true, UINT32_MAX);
    CHECK(large.instructions == 8);
    CHECK(large.branch_mispredicts == 8);
    CHECK(large.cycles == 5ULL + 8ULL * UINT32_MAX);
}

void test_branch_predictor_endpoints()
{
    arch::BranchPredictor never_correct({0.0f, 7});
    arch::BranchPredictor always_correct({1.0f, 7});
    for (uint64_t pc = 0; pc < 1000; ++pc)
    {
        const auto miss = never_correct.resolve(pc, false, std::nullopt);
        const auto hit = always_correct.resolve(pc, false, std::nullopt);
        CHECK(miss.mispredicted && miss.penalty == 7);
        CHECK(!hit.mispredicted && hit.penalty == 0);
    }
    CHECK(never_correct.total_predictions() == 1000);
    CHECK(never_correct.mispredictions() == 1000);
    CHECK(always_correct.total_predictions() == 1000);
    CHECK(always_correct.mispredictions() == 0);
}

void test_direction_predictors()
{
    using arch::PredictorKind;
    arch::BranchPredictor static_taken({0.0f, 7, PredictorKind::STATIC_TAKEN});
    const auto static_prediction = static_taken.predict_direction(0);
    CHECK(static_prediction && static_prediction->taken);
    CHECK(static_taken.resolve(0, true, static_prediction).penalty == 0);
    CHECK(static_taken.resolve(0, false, static_prediction).penalty == 7);
    CHECK(static_taken.total_predictions() == 2 && static_taken.mispredictions() == 1);

    arch::BranchPredictor bimodal({0.0f, 7, PredictorKind::BIMODAL});
    const std::string outcomes = "TTTTNNNNN";
    const std::string predictions = "NTTTTTNNN";
    for (size_t step = 0; step < outcomes.size(); ++step)
    {
        const auto prediction = bimodal.predict_direction(4);
        CHECK(prediction && prediction->taken == (predictions[step] == 'T'));
        const auto result = bimodal.resolve(4, outcomes[step] == 'T', prediction);
        CHECK(result.mispredicted == (predictions[step] != outcomes[step]));
    }
    CHECK(bimodal.mispredictions() == 3);
    CHECK(bimodal.predict_direction(8)->index == 2);
    CHECK(!bimodal.predict_direction(8)->taken);

    arch::BranchPredictor gshare({0.0f, 7, PredictorKind::GSHARE});
    const auto first = gshare.predict_direction(0);
    const auto in_flight = gshare.predict_direction(4);
    CHECK(first && first->index == 0 && !first->taken);
    CHECK(in_flight && in_flight->index == 1 && !in_flight->taken);
    CHECK(gshare.resolve(0, true, first).mispredicted);
    CHECK(gshare.predict_direction(4)->index == 0);
    CHECK(gshare.predict_direction(4)->taken);
    CHECK(gshare.resolve(4, true, in_flight).mispredicted);
    // History is 0b11. PC index 2 XOR 3 selects the counter predicted before the first resolution.
    CHECK(gshare.predict_direction(8)->index == 1);
    CHECK(gshare.predict_direction(8)->taken);
}

void test_branch_front_end_flush()
{
    using arch::InstrType;
    const auto run = [](std::vector<arch::Instruction> instructions, bool flush, uint32_t penalty, uint32_t width,
                        uint64_t limit = UINT64_MAX)
    {
        SequenceWorkload workload(std::move(instructions));
        arch::Pipeline pipeline({5, width, flush});
        arch::Cache cache({64, 16, 2, 2, 5});
        arch::BranchPredictor predictor({0.0f, penalty, arch::PredictorKind::STATIC_TAKEN});
        sim::Simulator simulator(pipeline, cache, predictor);
        return simulator.run(workload, limit);
    };

    const arch::Instruction miss{InstrType::BRANCH, 0, 0, false, 0x100};
    const arch::Instruction hit{InstrType::BRANCH, 0, 0, true, 0x104};
    const arch::Instruction alu{InstrType::ALU, 0, 0};
    const arch::Instruction load{InstrType::LOAD, 0, 0};
    const auto abstract = run({miss, alu}, false, 2, 2);
    const auto flushed = run({miss, alu}, true, 2, 2);
    CHECK(abstract.cycles == 7 && abstract.instructions == 2);
    // Resolve in cycle 3, block fetch for cycles 4-5, replay the ALU in 6 and retire it in 10.
    CHECK(flushed.cycles == 10 && flushed.instructions == 2);
    CHECK(flushed.branch_predictions == 1 && flushed.branch_mispredicts == 1);
    CHECK(run({miss, alu}, true, 0, 2).cycles == 8);
    CHECK(run({hit, alu}, true, 2, 2).cycles == 5);
    CHECK(run({miss}, true, 15, 2).cycles == 5);

    const auto repeated = run({miss, miss, miss, miss}, true, 2, 4);
    CHECK(repeated.cycles == 20 && repeated.instructions == 4);
    CHECK(repeated.branch_predictions == 4 && repeated.branch_mispredicts == 4);

    const auto limited = run({load, miss, load, hit, alu, alu}, true, 2, 2, 4);
    CHECK(limited.instructions == 4);
    CHECK(limited.cache_accesses == 2 && limited.cache_hits == 1 && limited.cache_misses == 1);
    CHECK(limited.branch_predictions == 2 && limited.branch_mispredicts == 1);
}

void test_branch_workload_bounds()
{
    workload::BranchWorkload largest(UINT64_MAX / 2);
    CHECK(largest.has_next());
    CHECK(largest.next().type == arch::InstrType::ALU);
    CHECK(largest.next().type == arch::InstrType::BRANCH);
    bool rejected = false;
    try
    {
        workload::BranchWorkload overflow(UINT64_MAX / 2 + 1);
    }
    catch (const std::invalid_argument&)
    {
        rejected = true;
    }
    CHECK(rejected);
}

void test_branch_penalty_preserves_pipeline()
{
    arch::Pipeline pipeline({5, 2});
    FixedPenaltyPredictor predictor;
    pipeline.set_branch_predictor_interface(&predictor);
    CHECK(pipeline.push_instructions({{arch::InstrType::BRANCH, 0, 0}, {arch::InstrType::ALU, 0, 0}}, {0, 4}) == 2);
    CHECK(predictor.predictions == 1);
    CHECK(pipeline.cycle() == 0);
    CHECK(pipeline.branch_penalty_cycles() == 7);
    CHECK(!pipeline.empty());
    uint32_t retired = 0;
    for (uint32_t cycle = 0; cycle < 20 && !pipeline.empty(); ++cycle)
    {
        retired += pipeline.cycle();
        CHECK(pipeline.branch_penalty_cycles() == 0);
    }
    CHECK(pipeline.empty());
    CHECK(retired == 2);
    CHECK(pipeline.push_instructions({{arch::InstrType::BRANCH, 0, 0}}, {8}) == 1);
    CHECK(predictor.predictions == 2);
    CHECK(pipeline.cycle() == 0);
    CHECK(pipeline.branch_penalty_cycles() == 7);
    pipeline.flush();
    CHECK(pipeline.empty());
    CHECK(pipeline.branch_penalty_cycles() == 0);
}

void test_superscalar_throughput()
{
    const std::vector<arch::Instruction> alus(32, {arch::InstrType::ALU, 0, 0});
    uint64_t previous_cycles = UINT64_MAX;
    for (uint32_t width : {1U, 2U, 4U})
    {
        SequenceWorkload workload(alus);
        const auto stats = run_workload(workload, width);
        CHECK(stats.instructions == alus.size());
        CHECK(stats.cycles == 32 / width + 4);
        CHECK(stats.cycles < previous_cycles);
        previous_cycles = stats.cycles;
    }

    std::vector<arch::Instruction> mixed(8, {arch::InstrType::ALU, 0, 0});
    mixed.push_back({arch::InstrType::LOAD, 0, 0x1000});
    mixed.insert(mixed.end(), 8, {arch::InstrType::ALU, 0, 0});
    SequenceWorkload narrow(mixed);
    SequenceWorkload wide(mixed);
    const auto narrow_stats = run_workload(narrow, 1);
    const auto wide_stats = run_workload(wide, 2);
    CHECK(narrow_stats.instructions == mixed.size());
    CHECK(wide_stats.instructions == mixed.size());
    CHECK(narrow_stats.cache_accesses == 1);
    CHECK(wide_stats.cache_accesses == 1);
    CHECK(wide_stats.cycles < narrow_stats.cycles);
}

void test_repeated_simulator_runs()
{
    arch::Pipeline pipeline({5, 2});
    arch::Cache cache({1024, 64, 1, 1, 10});
    arch::BranchPredictor predictor({0.0f, 3});
    sim::Simulator simulator(pipeline, cache, predictor);
    SequenceWorkload workload({{arch::InstrType::LOAD, 0, 0x1000}, {arch::InstrType::BRANCH, 0, 0}});
    const auto first = simulator.run(workload);
    CHECK(pipeline.empty());
    CHECK(first.instructions == 2);
    CHECK(first.cache_accesses == 1);
    CHECK(first.cache_misses == 1);
    CHECK(first.branch_predictions == 1);
    CHECK(first.branch_mispredicts == 1);

    workload.reset();
    const auto second = simulator.run(workload);
    CHECK(pipeline.empty());
    CHECK(second.instructions == 2);
    CHECK(second.cache_accesses == 1);
    CHECK(second.cache_hits == 1);
    CHECK(second.cache_misses == 0);
    CHECK(second.branch_predictions == 1);
    CHECK(second.branch_mispredicts == 1);
    CHECK(second.cycles < first.cycles);
    CHECK(first.raw_hazard_stalls + second.raw_hazard_stalls == pipeline.raw_hazard_stalls());
    CHECK(first.structural_hazard_stalls + second.structural_hazard_stalls == pipeline.structural_hazard_stalls());

    CHECK(pipeline.push_instructions({{arch::InstrType::ALU, 0, 0}}, {8}) == 1);
    SequenceWorkload empty({});
    bool rejected = false;
    try
    {
        (void)simulator.run(empty);
    }
    catch (const std::logic_error&)
    {
        rejected = true;
    }
    CHECK(rejected);
    CHECK(!pipeline.empty());
    pipeline.flush();
    CHECK(simulator.run(empty).instructions == 0);
}

void test_bounds()
{
    bool rejected = false;
    try
    {
        arch::Pipeline invalid({5, 9});
    }
    catch (const std::invalid_argument&)
    {
        rejected = true;
    }
    CHECK(rejected);
    rejected = false;
    try
    {
        workload::Conv1DWorkload invalid(3, 4);
    }
    catch (const std::invalid_argument&)
    {
        rejected = true;
    }
    CHECK(rejected);
    rejected = false;
    try
    {
        arch::BranchPredictor invalid({std::numeric_limits<float>::quiet_NaN(), 7});
    }
    catch (const std::invalid_argument&)
    {
        rejected = true;
    }
    CHECK(rejected);
}

int main()
{
    test_cache();
    test_hand_computed_cache_traces();
    test_hand_derived_pipeline_cycles();
    test_pipeline_admission_and_port();
    test_blocking_cache_and_exact_latency();
    test_cache_hit_miss_timing_and_flush();
    test_order_and_raw_hazard();
    test_stall_statistics();
    test_stall_event_units_and_manual_flush();
    test_instruction_conservation();
    test_pipeline_cycle_limit();
    test_branch_penalty_and_zero_penalty_stats();
    test_branch_predictor_endpoints();
    test_direction_predictors();
    test_branch_front_end_flush();
    test_branch_workload_bounds();
    test_branch_penalty_preserves_pipeline();
    test_superscalar_throughput();
    test_repeated_simulator_runs();
    test_bounds();
    std::cout << "All architecture tests passed.\n";
    return 0;
}
