// src/workload/MatMulWorkload.cpp
#include "workload/MatMulWorkload.h"
#include <stdexcept>

namespace workload
{

MatMulWorkload::MatMulWorkload(uint32_t N)
    : N_(N), total_instructions_(0), current_instruction_(0), i_(0), j_(0), k_(0), state_(State::LOAD_C)
{
    if (N == 0 || static_cast<uint64_t>(N) * N * ELEM_SIZE > 0x10000000ULL)
    {
        throw std::invalid_argument("MatMul dimension exceeds its synthetic address region");
    }

    // Calculate total instructions: N*N * (1 LOAD_C + N*(2 LOAD + 1 ALU) + 1 STORE)
    // = N^2 * (N*3 + 2)
    total_instructions_ = static_cast<uint64_t>(N_) * N_ * (static_cast<uint64_t>(N_) * 3 + 2);
}

bool MatMulWorkload::has_next() const { return current_instruction_ < total_instructions_; }

arch::Instruction MatMulWorkload::next() const
{
    if (!has_next())
    {
        return {arch::InstrType::ALU, 0, 0}; // Return dummy
    }

    // Generate instruction based on current state
    arch::Instruction instr;

    switch (state_)
    {
    case State::LOAD_C:
    {
        instr = {arch::InstrType::LOAD, 0, MATRIX_C_BASE + (static_cast<uint64_t>(i_) * N_ + j_) * ELEM_SIZE};
        break;
    }
    case State::LOAD_A:
    {
        instr = {arch::InstrType::LOAD, 0, MATRIX_A_BASE + (static_cast<uint64_t>(i_) * N_ + k_) * ELEM_SIZE};
        break;
    }
    case State::LOAD_B:
    {
        // Column stride access - causes cache conflicts
        instr = {arch::InstrType::LOAD, 0, MATRIX_B_BASE + (static_cast<uint64_t>(k_) * N_ + j_) * ELEM_SIZE};
        break;
    }
    case State::ALU:
    {
        instr = {arch::InstrType::ALU, 0, 0};
        break;
    }
    case State::STORE_C:
    {
        instr = {arch::InstrType::STORE, 0, MATRIX_C_BASE + (static_cast<uint64_t>(i_) * N_ + j_) * ELEM_SIZE};
        break;
    }
    default:
    {
        instr = {arch::InstrType::ALU, 0, 0};
    }
    }

    advance_state();
    ++current_instruction_;
    return instr;
}

void MatMulWorkload::advance_state() const
{
    switch (state_)
    {
    case State::LOAD_C:
        state_ = State::LOAD_A;
        k_ = 0;
        break;
    case State::LOAD_A:
        state_ = State::LOAD_B;
        break;
    case State::LOAD_B:
        state_ = State::ALU;
        break;
    case State::ALU:
        ++k_;
        if (k_ < N_)
        {
            state_ = State::LOAD_A;
        }
        else
        {
            state_ = State::STORE_C;
        }
        break;
    case State::STORE_C:
        ++j_;
        if (j_ < N_)
        {
            state_ = State::LOAD_C;
        }
        else
        {
            j_ = 0;
            ++i_;
            if (i_ < N_)
            {
                state_ = State::LOAD_C;
            }
            else
            {
                state_ = State::DONE;
            }
        }
        break;
    default:
        state_ = State::DONE;
    }
}

void MatMulWorkload::reset()
{
    current_instruction_ = 0;
    i_ = 0;
    j_ = 0;
    k_ = 0;
    state_ = State::LOAD_C;
}

} // namespace workload
