#include "Config.h"

#include <utility>

namespace config
{
namespace
{
using arch::PredictorKind;
using workload::BranchPattern;

constexpr std::pair<PredictorKind, std::string_view> predictors[] = {{PredictorKind::PROBABILISTIC, "probabilistic"},
                                                                     {PredictorKind::STATIC_TAKEN, "static"},
                                                                     {PredictorKind::BIMODAL, "bimodal"},
                                                                     {PredictorKind::GSHARE, "gshare"}};
constexpr std::pair<BranchPattern, std::string_view> patterns[] = {{BranchPattern::LOOP, "loop"},
                                                                   {BranchPattern::ALTERNATING, "alternating"},
                                                                   {BranchPattern::CORRELATED, "correlated"},
                                                                   {BranchPattern::RANDOM, "random"}};

template <typename Options, typename Value>
bool parse_option(const Options& options, std::string_view text, Value& result)
{
    for (const auto& option : options)
    {
        if (option.second == text)
        {
            result = option.first;
            return true;
        }
    }
    return false;
}

template <typename Options, typename Value> std::string_view option_name(const Options& options, Value value)
{
    for (const auto& option : options)
        if (option.first == value)
            return option.second;
    return "unknown";
}
} // namespace

std::string_view name(PredictorKind predictor) { return option_name(predictors, predictor); }
std::string_view name(BranchPattern pattern) { return option_name(patterns, pattern); }

bool parse_predictor(std::string_view text, PredictorKind& predictor)
{
    return parse_option(predictors, text, predictor);
}

bool parse_branch_pattern(std::string_view text, BranchPattern& pattern)
{
    return parse_option(patterns, text, pattern);
}
} // namespace config
