#include "Config.h"
#include "NumericParsing.h"

#include <map>
#include <ostream>
#include <utility>

namespace config
{
namespace
{
struct JsonScalar
{
    enum class Kind
    {
        STRING,
        NUMBER,
        BOOLEAN
    } kind = Kind::STRING;
    std::string value;
};

// The config schema is a flat JSON object of strings, numbers, and booleans.
class ConfigJsonParser
{
  public:
    explicit ConfigJsonParser(const std::string& source) : source_(source) {}

    bool parse(std::map<std::string, JsonScalar>& values)
    {
        skip_space();
        if (!take('{'))
            return false;
        skip_space();
        if (take('}'))
            return at_end();
        do
        {
            std::string key;
            if (!parse_string(key) || !take(':'))
                return false;
            JsonScalar scalar{};
            skip_space();
            if (peek() == '"')
            {
                scalar.kind = JsonScalar::Kind::STRING;
                if (!parse_string(scalar.value))
                    return false;
            }
            else if (source_.compare(position_, 4, "true") == 0 || source_.compare(position_, 5, "false") == 0)
            {
                scalar.kind = JsonScalar::Kind::BOOLEAN;
                const bool truth = source_.compare(position_, 4, "true") == 0;
                scalar.value = truth ? "true" : "false";
                position_ += truth ? 4 : 5;
            }
            else
            {
                scalar.kind = JsonScalar::Kind::NUMBER;
                if (!parse_number(scalar.value))
                    return false;
            }
            if (!values.emplace(key, scalar).second)
                return false;
            skip_space();
            if (take('}'))
                return at_end();
        } while (take(','));
        return false;
    }

  private:
    const std::string& source_;
    size_t position_ = 0;

    void skip_space()
    {
        while (position_ < source_.size() && (source_[position_] == ' ' || source_[position_] == '\t' ||
                                              source_[position_] == '\n' || source_[position_] == '\r'))
            ++position_;
    }
    char peek() const { return position_ < source_.size() ? source_[position_] : '\0'; }
    bool take(char expected)
    {
        skip_space();
        if (peek() != expected)
            return false;
        ++position_;
        return true;
    }
    bool at_end()
    {
        skip_space();
        return position_ == source_.size();
    }

    static void append_utf8(std::string& out, uint32_t codepoint)
    {
        if (codepoint <= 0x7f)
            out.push_back(static_cast<char>(codepoint));
        else if (codepoint <= 0x7ff)
        {
            out.push_back(static_cast<char>(0xc0 | (codepoint >> 6)));
            out.push_back(static_cast<char>(0x80 | (codepoint & 0x3f)));
        }
        else if (codepoint <= 0xffff)
        {
            out.push_back(static_cast<char>(0xe0 | (codepoint >> 12)));
            out.push_back(static_cast<char>(0x80 | ((codepoint >> 6) & 0x3f)));
            out.push_back(static_cast<char>(0x80 | (codepoint & 0x3f)));
        }
        else
        {
            out.push_back(static_cast<char>(0xf0 | (codepoint >> 18)));
            out.push_back(static_cast<char>(0x80 | ((codepoint >> 12) & 0x3f)));
            out.push_back(static_cast<char>(0x80 | ((codepoint >> 6) & 0x3f)));
            out.push_back(static_cast<char>(0x80 | (codepoint & 0x3f)));
        }
    }

    bool hex4(uint32_t& value)
    {
        if (source_.size() - position_ < 4)
            return false;
        value = 0;
        for (int i = 0; i < 4; ++i)
        {
            const char digit = source_[position_++];
            value <<= 4;
            if (digit >= '0' && digit <= '9')
                value += static_cast<uint32_t>(digit - '0');
            else if (digit >= 'a' && digit <= 'f')
                value += static_cast<uint32_t>(digit - 'a' + 10);
            else if (digit >= 'A' && digit <= 'F')
                value += static_cast<uint32_t>(digit - 'A' + 10);
            else
                return false;
        }
        return true;
    }

    bool append_raw_utf8(std::string& out, unsigned char first)
    {
        uint32_t codepoint = 0;
        uint32_t minimum = 0;
        size_t continuation_count = 0;
        if (first >= 0xc2 && first <= 0xdf)
        {
            codepoint = first & 0x1f;
            minimum = 0x80;
            continuation_count = 1;
        }
        else if (first >= 0xe0 && first <= 0xef)
        {
            codepoint = first & 0x0f;
            minimum = 0x800;
            continuation_count = 2;
        }
        else if (first >= 0xf0 && first <= 0xf4)
        {
            codepoint = first & 0x07;
            minimum = 0x10000;
            continuation_count = 3;
        }
        else
        {
            return false;
        }
        if (source_.size() - position_ < continuation_count)
            return false;
        const size_t start = position_ - 1;
        for (size_t i = 0; i < continuation_count; ++i)
        {
            const unsigned char next = static_cast<unsigned char>(source_[position_++]);
            if ((next & 0xc0) != 0x80)
                return false;
            codepoint = (codepoint << 6) | (next & 0x3f);
        }
        if (codepoint < minimum || (codepoint >= 0xd800 && codepoint <= 0xdfff) || codepoint > 0x10ffff)
            return false;
        out.append(source_, start, continuation_count + 1);
        return true;
    }

    bool parse_string(std::string& out)
    {
        if (!take('"'))
            return false;
        while (position_ < source_.size())
        {
            const unsigned char ch = static_cast<unsigned char>(source_[position_++]);
            if (ch == '"')
                return true;
            if (ch < 0x20)
                return false;
            if (ch != '\\')
            {
                if (ch < 0x80)
                    out.push_back(static_cast<char>(ch));
                else if (!append_raw_utf8(out, ch))
                    return false;
                continue;
            }
            if (position_ == source_.size())
                return false;
            const char escaped = source_[position_++];
            switch (escaped)
            {
            case '"':
            case '\\':
            case '/':
                out.push_back(escaped);
                break;
            case 'b':
                out.push_back('\b');
                break;
            case 'f':
                out.push_back('\f');
                break;
            case 'n':
                out.push_back('\n');
                break;
            case 'r':
                out.push_back('\r');
                break;
            case 't':
                out.push_back('\t');
                break;
            case 'u':
            {
                uint32_t codepoint = 0;
                if (!hex4(codepoint))
                    return false;
                if (codepoint >= 0xd800 && codepoint <= 0xdbff)
                {
                    if (position_ + 2 > source_.size() || source_[position_++] != '\\' || source_[position_++] != 'u')
                        return false;
                    uint32_t low = 0;
                    if (!hex4(low) || low < 0xdc00 || low > 0xdfff)
                        return false;
                    codepoint = 0x10000 + ((codepoint - 0xd800) << 10) + low - 0xdc00;
                }
                else if (codepoint >= 0xdc00 && codepoint <= 0xdfff)
                    return false;
                append_utf8(out, codepoint);
                break;
            }
            default:
                return false;
            }
        }
        return false;
    }

    bool parse_number(std::string& out)
    {
        const size_t start = position_;
        if (peek() == '-')
            ++position_;
        if (peek() == '0')
            ++position_;
        else
        {
            if (peek() < '1' || peek() > '9')
                return false;
            do
            {
                ++position_;
            } while (peek() >= '0' && peek() <= '9');
        }
        if (peek() == '.')
        {
            ++position_;
            if (peek() < '0' || peek() > '9')
                return false;
            do
            {
                ++position_;
            } while (peek() >= '0' && peek() <= '9');
        }
        if (peek() == 'e' || peek() == 'E')
        {
            ++position_;
            if (peek() == '+' || peek() == '-')
                ++position_;
            if (peek() < '0' || peek() > '9')
                return false;
            do
            {
                ++position_;
            } while (peek() >= '0' && peek() <= '9');
        }
        out = source_.substr(start, position_ - start);
        return true;
    }
};

} // namespace

bool parse_config(const std::string& content, SimConfig& config, std::ostream& errors)
{
    if (content.size() > max_config_bytes)
    {
        errors << "Error: Configuration exceeds 1 MiB\n";
        return false;
    }
    std::map<std::string, JsonScalar> values;
    ConfigJsonParser parser(content);
    if (!parser.parse(values))
    {
        errors << "Error: Invalid flat JSON configuration\n";
        return false;
    }
    const std::pair<const char*, const char*> aliases[] = {{"cache_size", "l1_cache_size"},
                                                           {"cache_line_size", "l1_line_size"},
                                                           {"cache_associativity", "l1_associativity"},
                                                           {"cache_hit_latency", "l1_hit_latency"},
                                                           {"cache_miss_latency", "l1_miss_latency"},
                                                           {"issue_width", "pipeline_issue_width"},
                                                           {"workload", "workload_type"}};
    for (const auto& alias : aliases)
    {
        if (values.count(alias.first) != 0 && values.count(alias.second) != 0)
        {
            errors << "Error: Duplicate config field aliases: " << alias.first << "\n";
            return false;
        }
    }
    for (const auto& item : values)
    {
        const auto& key = item.first;
        const auto& value = item.second;
        const bool number = value.kind == JsonScalar::Kind::NUMBER;
        const bool boolean = value.kind == JsonScalar::Kind::BOOLEAN;
        const bool string = value.kind == JsonScalar::Kind::STRING;
        bool valid = true;
        if (key == "cache_size" || key == "l1_cache_size")
            valid = number && parse_uint(value.value, config.l1_size);
        else if (key == "cache_line_size" || key == "l1_line_size")
            valid = number && parse_uint(value.value, config.l1_line_size);
        else if (key == "cache_associativity" || key == "l1_associativity")
            valid = number && parse_uint(value.value, config.l1_associativity);
        else if (key == "cache_hit_latency" || key == "l1_hit_latency")
            valid = number && parse_uint(value.value, config.l1_hit_latency);
        else if (key == "cache_miss_latency" || key == "l1_miss_latency")
            valid = number && parse_uint(value.value, config.l1_miss_latency);
        else if (key == "pipeline_stages")
            valid = number && parse_uint(value.value, config.pipeline_stages);
        else if (key == "issue_width" || key == "pipeline_issue_width")
            valid = number && parse_uint(value.value, config.pipeline_issue_width);
        else if (key == "bp_accuracy")
            valid = number && parse_float(value.value, config.bp_accuracy);
        else if (key == "bp_predictor")
            valid = string && parse_predictor(value.value, config.bp_predictor);
        else if (key == "branch_pattern")
            valid = string && parse_branch_pattern(value.value, config.branch_pattern);
        else if (key == "front_end_flush")
        {
            valid = boolean;
            if (valid)
                config.front_end_flush = value.value == "true";
        }
        else if (key == "bp_mispredict_penalty")
            valid = number && parse_uint(value.value, config.bp_mispredict_penalty);
        else if (key == "matmul_n")
            valid = number && parse_uint(value.value, config.matmul_n);
        else if (key == "conv1d_input_len")
            valid = number && parse_uint(value.value, config.conv1d_input_len);
        else if (key == "conv1d_kernel_size")
            valid = number && parse_uint(value.value, config.conv1d_kernel_size);
        else if (key == "branch_count")
            valid = number && parse_uint(value.value, config.branch_count);
        else if (key == "max_instructions")
            valid = number && parse_uint64(value.value, config.max_instructions);
        else if (key == "max_pipeline_cycles")
            valid = number && parse_uint64(value.value, config.max_pipeline_cycles);
        else if (key == "progress_interval")
        {
            uint32_t interval = 0;
            valid = number && parse_uint(value.value, interval);
            if (valid)
                config.progress_interval = interval;
        }
        else if (key == "json_output")
        {
            valid = boolean;
            if (valid)
                config.json_output = value.value == "true";
        }
        else if (key == "show_progress")
        {
            valid = boolean;
            if (valid)
                config.show_progress = value.value == "true";
        }
        else if (key == "workload" || key == "workload_type")
        {
            valid = string;
            if (value.value == "matmul")
                config.workload_type = SimConfig::WorkloadType::MATMUL;
            else if (value.value == "conv1d")
                config.workload_type = SimConfig::WorkloadType::CONV1D;
            else if (value.value == "branch")
                config.workload_type = SimConfig::WorkloadType::BRANCH;
            else
                valid = false;
        }
        else
            valid = false;
        if (!valid)
        {
            errors << "Error: Invalid or unknown config field: " << key << "\n";
            return false;
        }
    }
    return true;
}

} // namespace config
