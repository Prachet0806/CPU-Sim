#include "Config.h"
#include "NumericParsing.h"

#include <fstream>
#include <iostream>

namespace config
{
namespace
{
void print_usage(const char* prog_name)
{
    std::cout << "CPU Microarchitecture Simulator\n";
    std::cout << "Usage: " << prog_name << " [options]\n\n";
    std::cout << "Hardware Options:\n";
    std::cout << "  --cache-size <bytes>        L1 cache size in bytes (default: 32768)\n";
    std::cout << "  --cache-line-size <bytes>   Cache line size in bytes (default: 64)\n";
    std::cout << "  --cache-assoc <ways>        Cache associativity (default: 8)\n";
    std::cout << "  --cache-hit-latency <cycles> Cache hit latency (default: 4)\n";
    std::cout << "  --cache-miss-latency <cycles> Cache miss latency (default: 100)\n";
    std::cout << "  --pipeline-stages <n>       Pipeline stages (default: 5)\n";
    std::cout << "  --issue-width <n>           Superscalar issue width (default: 1)\n";
    std::cout << "  --bp-predictor <probabilistic|static|bimodal|gshare> (default: probabilistic)\n";
    std::cout << "  --bp-accuracy <0-1>         Probabilistic predictor accuracy (default: 0.95)\n";
    std::cout << "  --front-end-flush          Replay younger instructions after misprediction\n";
    std::cout << "  --bp-penalty <cycles>       Branch mispredict penalty (default: 15)\n\n";
    std::cout << "Workload Options:\n";
    std::cout << "  --workload <matmul|conv1d|branch> Workload type (default: matmul)\n";
    std::cout << "  --matmul-n <n>              Matrix size for MatMul (default: 64)\n";
    std::cout << "  --conv1d-len <n>            Input length for Conv1D (default: 1000)\n";
    std::cout << "  --conv1d-kernel <n>         Kernel size for Conv1D (default: 3)\n\n";
    std::cout << "  --branch-count <n>          Branches in branch workload (default: 1000)\n";
    std::cout << "  --branch-pattern <loop|alternating|correlated|random> (default: loop)\n";
    std::cout << "  --max-instructions <n>      Stop after admitting n instructions (default: unlimited)\n";
    std::cout << "  --max-pipeline-cycles <n>   Fail after n pipeline cycles (default: unlimited)\n";
    std::cout << "Output Options:\n";
    std::cout << "  --json                      Output results as JSON\n";
    std::cout << "  --progress                  Show progress during simulation\n";
    std::cout << "  --progress-interval <n>     Progress report interval (default: 1000000)\n\n";
    std::cout << "Config File:\n";
    std::cout << "  --config <file>             Load configuration from JSON file\n\n";
    std::cout << "Other:\n";
    std::cout << "  --help                      Show this help message\n";
    std::cout << "  --version                   Show version\n";
}

bool load_config_file(const std::string& filename, SimConfig& config)
{
    std::ifstream file(filename, std::ios::binary | std::ios::ate);
    if (!file)
    {
        std::cerr << "Error: Cannot open config file: " << filename << "\n";
        return false;
    }
    const std::streamoff byte_count = file.tellg();
    if (byte_count < 0 || byte_count > static_cast<std::streamoff>(max_config_bytes))
    {
        std::cerr << "Error: Configuration file exceeds 1 MiB or cannot be sized\n";
        return false;
    }
    file.seekg(0, std::ios::beg);
    std::string content(static_cast<size_t>(byte_count), '\0');
    if (!file.read(content.data(), static_cast<std::streamsize>(byte_count)))
    {
        std::cerr << "Error: Cannot read config file: " << filename << "\n";
        return false;
    }
    return parse_config(content, config, std::cerr);
}

} // namespace

CliResult parse_cli(int argc, char* argv[], SimConfig& config)
{
    // Parse command line arguments
    for (int i = 1; i < argc; ++i)
    {
        std::string arg = argv[i];

        if (arg == "--help" || arg == "-h")
        {
            print_usage(argv[0]);
            return CliResult::EXIT_SUCCESSFULLY;
        }
        else if (arg == "--version")
        {
            std::cout << "cpu-sim version 1.0.0\n";
            return CliResult::EXIT_SUCCESSFULLY;
        }
        else if (arg == "--config")
        {
            if (i + 1 >= argc)
            {
                std::cerr << "Error: --config requires a file argument\n";
                return CliResult::ERROR;
            }
            if (!load_config_file(argv[++i], config))
            {
                return CliResult::ERROR;
            }
        }
        else if (arg == "--cache-size")
        {
            if (i + 1 >= argc || !parse_uint(argv[++i], config.l1_size))
            {
                std::cerr << "Error: --cache-size requires a positive integer\n";
                return CliResult::ERROR;
            }
        }
        else if (arg == "--cache-line-size")
        {
            if (i + 1 >= argc || !parse_uint(argv[++i], config.l1_line_size))
            {
                std::cerr << "Error: --cache-line-size requires a positive integer\n";
                return CliResult::ERROR;
            }
        }
        else if (arg == "--cache-assoc")
        {
            if (i + 1 >= argc || !parse_uint(argv[++i], config.l1_associativity))
            {
                std::cerr << "Error: --cache-assoc requires a positive integer\n";
                return CliResult::ERROR;
            }
        }
        else if (arg == "--cache-hit-latency")
        {
            if (i + 1 >= argc || !parse_uint(argv[++i], config.l1_hit_latency))
            {
                std::cerr << "Error: --cache-hit-latency requires a positive integer\n";
                return CliResult::ERROR;
            }
        }
        else if (arg == "--cache-miss-latency")
        {
            if (i + 1 >= argc || !parse_uint(argv[++i], config.l1_miss_latency))
            {
                std::cerr << "Error: --cache-miss-latency requires a positive integer\n";
                return CliResult::ERROR;
            }
        }
        else if (arg == "--pipeline-stages")
        {
            if (i + 1 >= argc || !parse_uint(argv[++i], config.pipeline_stages))
            {
                std::cerr << "Error: --pipeline-stages requires a positive integer\n";
                return CliResult::ERROR;
            }
        }
        else if (arg == "--issue-width")
        {
            if (i + 1 >= argc || !parse_uint(argv[++i], config.pipeline_issue_width))
            {
                std::cerr << "Error: --issue-width requires a positive integer\n";
                return CliResult::ERROR;
            }
        }
        else if (arg == "--bp-predictor")
        {
            if (i + 1 >= argc || !parse_predictor(argv[++i], config.bp_predictor))
            {
                std::cerr << "Error: --bp-predictor requires probabilistic, static, bimodal, or gshare\n";
                return CliResult::ERROR;
            }
        }
        else if (arg == "--front-end-flush")
        {
            config.front_end_flush = true;
        }
        else if (arg == "--bp-accuracy")
        {
            if (i + 1 >= argc || !parse_float(argv[++i], config.bp_accuracy))
            {
                std::cerr << "Error: --bp-accuracy requires a float between 0 and 1\n";
                return CliResult::ERROR;
            }
        }
        else if (arg == "--bp-penalty")
        {
            if (i + 1 >= argc || !parse_uint(argv[++i], config.bp_mispredict_penalty))
            {
                std::cerr << "Error: --bp-penalty requires a positive integer\n";
                return CliResult::ERROR;
            }
        }
        else if (arg == "--workload")
        {
            if (i + 1 >= argc)
            {
                std::cerr << "Error: --workload requires matmul, conv1d, or branch\n";
                return CliResult::ERROR;
            }
            std::string wl = argv[++i];
            if (wl == "matmul")
                config.workload_type = SimConfig::WorkloadType::MATMUL;
            else if (wl == "conv1d")
                config.workload_type = SimConfig::WorkloadType::CONV1D;
            else if (wl == "branch")
                config.workload_type = SimConfig::WorkloadType::BRANCH;
            else
            {
                std::cerr << "Error: Unknown workload type: " << wl << "\n";
                return CliResult::ERROR;
            }
        }
        else if (arg == "--matmul-n")
        {
            if (i + 1 >= argc || !parse_uint(argv[++i], config.matmul_n))
            {
                std::cerr << "Error: --matmul-n requires a positive integer\n";
                return CliResult::ERROR;
            }
        }
        else if (arg == "--conv1d-len")
        {
            if (i + 1 >= argc || !parse_uint(argv[++i], config.conv1d_input_len))
            {
                std::cerr << "Error: --conv1d-len requires a positive integer\n";
                return CliResult::ERROR;
            }
        }
        else if (arg == "--conv1d-kernel")
        {
            if (i + 1 >= argc || !parse_uint(argv[++i], config.conv1d_kernel_size))
            {
                std::cerr << "Error: --conv1d-kernel requires a positive integer\n";
                return CliResult::ERROR;
            }
        }
        else if (arg == "--branch-pattern")
        {
            if (i + 1 >= argc || !parse_branch_pattern(argv[++i], config.branch_pattern))
            {
                std::cerr << "Error: --branch-pattern requires loop, alternating, correlated, or random\n";
                return CliResult::ERROR;
            }
        }
        else if (arg == "--branch-count")
        {
            if (i + 1 >= argc || !parse_uint(argv[++i], config.branch_count))
            {
                std::cerr << "Error: --branch-count requires a positive integer\n";
                return CliResult::ERROR;
            }
        }
        else if (arg == "--max-instructions")
        {
            if (i + 1 >= argc || !parse_uint64(argv[++i], config.max_instructions))
            {
                std::cerr << "Error: --max-instructions requires a non-negative integer\n";
                return CliResult::ERROR;
            }
        }
        else if (arg == "--max-pipeline-cycles")
        {
            if (i + 1 >= argc || !parse_uint64(argv[++i], config.max_pipeline_cycles))
            {
                std::cerr << "Error: --max-pipeline-cycles requires a non-negative integer\n";
                return CliResult::ERROR;
            }
        }
        else if (arg == "--json")
        {
            config.json_output = true;
        }
        else if (arg == "--progress")
        {
            config.show_progress = true;
        }
        else if (arg == "--progress-interval")
        {
            if (i + 1 >= argc)
            {
                std::cerr << "Error: --progress-interval requires a positive integer\n";
                return CliResult::ERROR;
            }
            uint32_t parsed_interval;
            if (!parse_uint(argv[++i], parsed_interval))
            {
                std::cerr << "Error: --progress-interval requires a positive integer\n";
                return CliResult::ERROR;
            }
            config.progress_interval = parsed_interval;
        }
        else if (arg[0] != '-')
        {
            // Legacy positional argument: cache size
            if (!parse_uint(arg, config.l1_size))
            {
                std::cerr << "Error: Invalid cache size: " << arg << "\n";
                return CliResult::ERROR;
            }
        }
        else
        {
            std::cerr << "Error: Unknown option: " << arg << "\n";
            print_usage(argv[0]);
            return CliResult::ERROR;
        }
    }

    // Validate config
    if (config.l1_size == 0 || (config.l1_size & (config.l1_size - 1)) != 0)
    {
        std::cerr << "Error: Cache size must be a power of 2\n";
        return CliResult::ERROR;
    }
    if (config.l1_line_size == 0 || (config.l1_line_size & (config.l1_line_size - 1)) != 0)
    {
        std::cerr << "Error: Cache line size must be a power of 2\n";
        return CliResult::ERROR;
    }
    if (config.l1_associativity == 0 || (config.l1_associativity & (config.l1_associativity - 1)) != 0)
    {
        std::cerr << "Error: Cache associativity must be a power of 2\n";
        return CliResult::ERROR;
    }
    if (static_cast<uint64_t>(config.l1_size) < static_cast<uint64_t>(config.l1_line_size) * config.l1_associativity)
    {
        std::cerr << "Error: Cache size must be >= line_size * associativity\n";
        return CliResult::ERROR;
    }
    if (config.l1_hit_latency == 0)
    {
        std::cerr << "Error: Cache hit latency must be positive\n";
        return CliResult::ERROR;
    }
    if (config.l1_miss_latency <= config.l1_hit_latency)
    {
        std::cerr << "Error: Cache miss latency must be greater than hit latency\n";
        return CliResult::ERROR;
    }
    if (config.pipeline_stages != 5)
    {
        std::cerr << "Error: Pipeline stages must be exactly 5 (F, D, E, M, W)\n";
        return CliResult::ERROR;
    }
    if (config.pipeline_issue_width == 0 || config.pipeline_issue_width > 8)
    {
        std::cerr << "Error: Issue width must be between 1 and 8\n";
        return CliResult::ERROR;
    }
    if (!std::isfinite(config.bp_accuracy) || config.bp_accuracy < 0.0f || config.bp_accuracy > 1.0f)
    {
        std::cerr << "Error: Branch predictor accuracy must be between 0 and 1\n";
        return CliResult::ERROR;
    }
    if (config.matmul_n == 0 || config.matmul_n > 8192)
    {
        std::cerr << "Error: matmul-n must be between 1 and 8192\n";
        return CliResult::ERROR;
    }
    if (config.conv1d_input_len == 0 || config.conv1d_input_len > 67108864)
    {
        std::cerr << "Error: conv1d-len must be between 1 and 67108864\n";
        return CliResult::ERROR;
    }
    if (config.conv1d_kernel_size == 0)
    {
        std::cerr << "Error: conv1d-kernel must be >= 1\n";
        return CliResult::ERROR;
    }
    if (config.conv1d_kernel_size > config.conv1d_input_len)
    {
        std::cerr << "Error: conv1d-kernel must be <= conv1d-len\n";
        return CliResult::ERROR;
    }
    if (config.progress_interval == 0)
    {
        std::cerr << "Error: progress-interval must be positive\n";
        return CliResult::ERROR;
    }
    if (config.workload_type == SimConfig::WorkloadType::BRANCH && config.branch_count == 0)
    {
        std::cerr << "Error: branch-count must be >= 1\n";
        return CliResult::ERROR;
    }

    return CliResult::RUN;
}
} // namespace config
