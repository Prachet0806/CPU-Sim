// include/arch/Instruction.h
#pragma once
#include <cstdint>
#include <optional>

namespace arch
{

/**
 * @brief Instruction types supported by the simulator.
 */
enum class InstrType
{
    ALU,   ///< Arithmetic/logic operation (no memory access)
    LOAD,  ///< Load from memory
    STORE, ///< Store to memory
    BRANCH ///< Conditional branch
};

/**
 * @brief Instruction representation.
 *
 * Lightweight instruction descriptor containing type, optional latency,
 * and memory address for load/store instructions.
 */
struct Instruction
{
    InstrType type = InstrType::ALU;
    uint32_t latency = 0;        ///< Additional latency cycles (e.g., for multi-cycle ALU ops)
    uint64_t memory_address = 0; ///< Memory address for LOAD/STORE (ignored for ALU/BRANCH)
    bool branch_taken = false;
    std::optional<uint64_t> branch_pc = std::nullopt; ///< Static branch identity when supplied by the workload
};

} // namespace arch
