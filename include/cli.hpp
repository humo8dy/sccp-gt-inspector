// cli.hpp
//
// Command-line option model and parser for sccp-gt-inspector.

#ifndef SCCP_GT_INSPECTOR_CLI_HPP
#define SCCP_GT_INSPECTOR_CLI_HPP

#include "gt_inspector.hpp"

#include <cstddef>
#include <iosfwd>
#include <string>

namespace gti {

struct CliOptions {
    std::string hex_input;
    bool has_hex = false;

    std::string gt_file;
    bool has_file = false;

    std::string prefix_file;
    std::string routing_table_file;
    std::string output_file;
    std::string report_md_file;

    OutputFormat format = OutputFormat::Table;
    HeaderOffsetConfig offset;
    MermaidOptions mermaid;

    bool interactive = false;
    bool no_color = false;
    bool mask_identifiers = false;
};

enum class CliStatus { Ok, Help, UsageError, Version };

// Parses argv into *out. On UsageError, *err_msg describes the problem.
CliStatus parse_cli(int argc, const char* const* argv, CliOptions* out, std::string* err_msg);

// Strict decimal parser: digits only, rejects overflow. Returns false on failure.
bool parse_size_text(const std::string& text, std::size_t* out);

void print_usage(std::ostream& os);

}  // namespace gti

#endif  // SCCP_GT_INSPECTOR_CLI_HPP
