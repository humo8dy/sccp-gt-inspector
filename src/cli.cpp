// cli.cpp
//
// Argument parser and usage text for sccp-gt-inspector.

#include "cli.hpp"

#include <limits>
#include <ostream>
#include <string>

namespace gti {

namespace {

constexpr std::size_t kMinMermaidNodes = 3;
constexpr std::size_t kMaxMermaidNodes = 1000;

void set_err(std::string* err, const std::string& msg) {
    if (err != nullptr) {
        *err = msg;
    }
}

bool parse_output_format(const std::string& text, OutputFormat* out) {
    if (text == "table") {
        *out = OutputFormat::Table;
    } else if (text == "json") {
        *out = OutputFormat::Json;
    } else if (text == "csv") {
        *out = OutputFormat::Csv;
    } else if (text == "md" || text == "markdown") {
        *out = OutputFormat::Markdown;
    } else {
        return false;
    }
    return true;
}

bool parse_mtp3_variant(const std::string& text, Mtp3Variant* out) {
    if (text == "itu") {
        *out = Mtp3Variant::Itu;
    } else if (text == "ansi") {
        *out = Mtp3Variant::Ansi;
    } else {
        return false;
    }
    return true;
}

bool parse_mermaid_style(const std::string& text, MermaidStyle* out) {
    if (text == "flow") {
        *out = MermaidStyle::Flow;
    } else if (text == "sequence") {
        *out = MermaidStyle::Sequence;
    } else if (text == "both") {
        *out = MermaidStyle::Both;
    } else {
        return false;
    }
    return true;
}

}  // namespace

bool parse_size_text(const std::string& text, std::size_t* out) {
    if (out == nullptr || text.empty()) {
        return false;
    }
    std::size_t value = 0;
    for (char c : text) {
        if (c < '0' || c > '9') {
            return false;
        }
        const std::size_t digit = static_cast<std::size_t>(c - '0');
        if (value > (std::numeric_limits<std::size_t>::max() - digit) / 10) {
            return false;  // overflow
        }
        value = value * 10 + digit;
    }
    *out = value;
    return true;
}

CliStatus parse_cli(int argc, const char* const* argv, CliOptions* out, std::string* err_msg) {
    if (out == nullptr || argv == nullptr) {
        set_err(err_msg, "internal error: null options or argument vector");
        return CliStatus::UsageError;
    }
    *out = CliOptions{};

    bool help = false;
    bool version = false;
    bool offset_bytes_given = false;
    bool offset_nibbles_given = false;
    std::size_t offset_value = 0;

    for (int i = 1; i < argc; ++i) {
        const std::string arg = (argv[i] != nullptr) ? std::string(argv[i]) : std::string();
        std::string name = arg;
        std::string inline_value;
        bool has_inline = false;
        if (arg.size() > 2 && arg.compare(0, 2, "--") == 0) {
            const std::size_t eq = arg.find('=');
            if (eq != std::string::npos) {
                name = arg.substr(0, eq);
                inline_value = arg.substr(eq + 1);
                has_inline = true;
            }
        }

        auto take_value = [&](std::string* dst) -> bool {
            if (has_inline) {
                *dst = inline_value;
                return true;
            }
            if (i + 1 >= argc || argv[i + 1] == nullptr) {
                set_err(err_msg, "missing value for " + name);
                return false;
            }
            *dst = argv[++i];
            return true;
        };

        auto reject_flag_value = [&]() -> bool {
            if (has_inline) {
                set_err(err_msg, name + " does not take a value");
                return false;
            }
            return true;
        };

        if (name == "-h" || name == "--help") {
            if (!reject_flag_value()) return CliStatus::UsageError;
            help = true;
            continue;
        }
        if (name == "--version") {
            if (!reject_flag_value()) return CliStatus::UsageError;
            version = true;
            continue;
        }
        if (name == "--interactive") {
            if (!reject_flag_value()) return CliStatus::UsageError;
            out->interactive = true;
            continue;
        }
        if (name == "--strict") {
            if (!reject_flag_value()) return CliStatus::UsageError;
            out->offset.strict = true;
            continue;
        }
        if (name == "--extract-mtp3") {
            if (!reject_flag_value()) return CliStatus::UsageError;
            out->offset.extract_mtp3 = true;
            continue;
        }
        if (name == "--mask-identifiers") {
            if (!reject_flag_value()) return CliStatus::UsageError;
            out->mask_identifiers = true;
            continue;
        }
        if (name == "--no-color") {
            if (!reject_flag_value()) return CliStatus::UsageError;
            out->no_color = true;
            continue;
        }

        std::string value;
        if (name == "--hex") {
            if (!take_value(&value)) return CliStatus::UsageError;
            out->hex_input = value;
            out->has_hex = true;
        } else if (name == "--file") {
            if (!take_value(&value)) return CliStatus::UsageError;
            out->gt_file = value;
            out->has_file = true;
        } else if (name == "--routing-table") {
            if (!take_value(&value)) return CliStatus::UsageError;
            out->routing_table_file = value;
        } else if (name == "--prefixes") {
            if (!take_value(&value)) return CliStatus::UsageError;
            out->prefix_file = value;
        } else if (name == "--output") {
            if (!take_value(&value)) return CliStatus::UsageError;
            out->output_file = value;
        } else if (name == "--report-md") {
            if (!take_value(&value)) return CliStatus::UsageError;
            out->report_md_file = value;
        } else if (name == "--offset-bytes") {
            if (!take_value(&value)) return CliStatus::UsageError;
            if (!parse_size_text(value, &offset_value)) {
                set_err(err_msg, "--offset-bytes expects a non-negative integer, got '" + value + "'");
                return CliStatus::UsageError;
            }
            offset_bytes_given = true;
        } else if (name == "--offset-nibbles") {
            if (!take_value(&value)) return CliStatus::UsageError;
            if (!parse_size_text(value, &offset_value)) {
                set_err(err_msg, "--offset-nibbles expects a non-negative integer, got '" + value + "'");
                return CliStatus::UsageError;
            }
            offset_nibbles_given = true;
        } else if (name == "--mtp3-variant") {
            if (!take_value(&value)) return CliStatus::UsageError;
            if (!parse_mtp3_variant(value, &out->offset.mtp3_variant)) {
                set_err(err_msg, "--mtp3-variant must be itu or ansi, got '" + value + "'");
                return CliStatus::UsageError;
            }
        } else if (name == "--format") {
            if (!take_value(&value)) return CliStatus::UsageError;
            if (!parse_output_format(value, &out->format)) {
                set_err(err_msg, "--format must be table, json, csv or md, got '" + value + "'");
                return CliStatus::UsageError;
            }
        } else if (name == "--mermaid-style") {
            if (!take_value(&value)) return CliStatus::UsageError;
            if (!parse_mermaid_style(value, &out->mermaid.style)) {
                set_err(err_msg, "--mermaid-style must be flow, sequence or both, got '" + value + "'");
                return CliStatus::UsageError;
            }
        } else if (name == "--mermaid-max-nodes") {
            if (!take_value(&value)) return CliStatus::UsageError;
            std::size_t nodes = 0;
            if (!parse_size_text(value, &nodes) || nodes < kMinMermaidNodes || nodes > kMaxMermaidNodes) {
                set_err(err_msg, "--mermaid-max-nodes must be between 3 and 1000, got '" + value + "'");
                return CliStatus::UsageError;
            }
            out->mermaid.max_nodes = nodes;
        } else if (name == "--framing") {
            if (!take_value(&value)) return CliStatus::UsageError;
            if (!parse_framing_name(value, &out->offset.framing)) {
                set_err(err_msg, "--framing must be legacy, raw, mtp3-itu, mtp3-ansi, or auto, got '" + value + "'");
                return CliStatus::UsageError;
            }
        } else if (!arg.empty() && arg[0] == '-') {
            set_err(err_msg, "unknown option '" + name + "'");
            return CliStatus::UsageError;
        } else {
            set_err(err_msg, "unexpected argument '" + arg + "'");
            return CliStatus::UsageError;
        }
    }

    if (version) {
        return CliStatus::Version;
    }
    if (help) {
        return CliStatus::Help;
    }
    if (out->offset.framing != FramingMode::Legacy && out->offset.extract_mtp3) {
        set_err(err_msg, "--extract-mtp3 applies only to --framing legacy; the other modes read the label themselves");
        return CliStatus::UsageError;
    }
    if (out->offset.framing == FramingMode::Mtp3Itu) {
        out->offset.mtp3_variant = Mtp3Variant::Itu;
    } else if (out->offset.framing == FramingMode::Mtp3Ansi) {
        out->offset.mtp3_variant = Mtp3Variant::Ansi;
    }

    if (offset_bytes_given && offset_nibbles_given) {
        set_err(err_msg, "use either --offset-bytes or --offset-nibbles, not both");
        return CliStatus::UsageError;
    }
    if (offset_bytes_given) {
        if (offset_value > std::numeric_limits<std::size_t>::max() / 2) {
            set_err(err_msg, "--offset-bytes value is too large");
            return CliStatus::UsageError;
        }
        out->offset.offset_nibbles = offset_value * 2;
        out->offset.nibble_unit = false;
    }
    if (offset_nibbles_given) {
        out->offset.offset_nibbles = offset_value;
        out->offset.nibble_unit = true;
    }

    if (out->has_hex && out->has_file) {
        set_err(err_msg, "use either --hex or --file, not both");
        return CliStatus::UsageError;
    }
    if (!out->interactive && !out->has_hex && !out->has_file) {
        set_err(err_msg, "provide --hex, --file, or --interactive");
        return CliStatus::UsageError;
    }

    return CliStatus::Ok;
}

void print_usage(std::ostream& os) {
    os << "Usage: sccp-gt-inspector [options]\n\n"
       << "Input (one of these, or --interactive):\n"
       << "  --hex HEX                    Inspect one hex dump\n"
       << "  --file PATH                  Inspect a file of hex dumps (one per line, '#' starts a comment)\n\n"
       << "Framing (version " << kToolVersion << "):\n"
       << "  --framing MODE               legacy (default), raw, mtp3-itu, mtp3-ansi, or auto\n"
       << "                               auto tries raw SCCP, then ITU MTP3 + SCCP (not ANSI)\n"
       << "  --extract-mtp3               In legacy mode, read the skipped header as an inferred, partial MTP3 label\n"
       << "  --mtp3-variant itu|ansi      Legacy label size: 4-byte ITU or 7-byte ANSI (default: itu)\n"
       << "  --version                    Print the version and exit\n\n"
       << "Header offsets:\n"
       << "  --offset-bytes N             Skip exactly N whole bytes before the framed data\n"
       << "  --offset-nibbles N           Skip exactly N hex nibbles; odd N is not rounded down\n"
       << "  --strict                     Reject odd (non-byte-aligned) nibble offsets; batch exits 1 if any record is invalid\n"
       << "  Note: --offset-bytes and --offset-nibbles are mutually exclusive.\n"
       << "        Without --strict, an odd nibble offset is kept exact and noted; the SCCP remainder must still be whole bytes.\n"
       << "        --extract-mtp3 is valid only with --framing legacy. Explicit mtp3-itu / mtp3-ansi modes read the label themselves.\n\n"
       << "Analysis:\n"
       << "  --prefixes PATH              CSV prefix table: prefix,target[,note]\n"
       << "  --routing-table PATH         Audit expected DPC/SSN via CSV: prefix,expected_dpc,ssn,action[,notes]\n\n"
       << "Output:\n"
       << "  --format table|json|csv|md|markdown  Output format (default: table)\n"
       << "  --output PATH                Write the main output to PATH instead of stdout\n"
       << "  --report-md PATH             Also write a full Markdown report to PATH\n"
       << "  --mermaid-style flow|sequence|both  Diagram style for Markdown (default: flow)\n"
       << "  --mermaid-max-nodes N        Node and message budget for diagrams, 3-1000 (default: 25)\n"
       << "  --no-color                   Disable ANSI colours in table output\n"
       << "  --mask-identifiers           Mask decoded GT digits in displayed results and all exports\n\n"
       << "Modes:\n"
       << "  --interactive                Start the interactive menu (type H inside for commands)\n"
       << "  -h, --help                   Show this help\n\n"
       << "Bounds and validation:\n"
       << "  A missing / truncated explicit MTP3 label, an offset beyond the record, no remaining SCCP bytes,\n"
       << "  or truncated SCCP / GT fields makes that record invalid. Legacy extraction with a short skipped\n"
       << "  header records a framing note and continues parsing SCCP at the selected offset.\n\n"
       << "Exit codes:\n"
       << "  0  success\n"
       << "  1  runtime or parse error, or --strict with one or more invalid records\n"
       << "  2  command-line usage error\n";
}

}  // namespace gti
