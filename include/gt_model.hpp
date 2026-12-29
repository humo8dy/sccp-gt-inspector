// gt_model.hpp
//
// Portable model layer for the GUI front ends and the tests. It runs the same core
// pipeline as the CLI (read_gt_stream, parse_prefix_csv, build_report,
// render_markdown_report) and turns the result into the strings and index lists a
// table or summary panel needs. Nothing in this layer depends on a platform, so it
// builds and tests on Linux as well as on Windows.

#ifndef SCCP_GT_INSPECTOR_GT_MODEL_HPP
#define SCCP_GT_INSPECTOR_GT_MODEL_HPP

#include "gt_inspector.hpp"

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace gti::model {

// Same header-offset limits as the optional localhost GUI.
constexpr std::size_t kMaxModelHeaderBytes = 4096;

enum class RecordFilter : std::uint8_t { All = 0, Matched = 1, Unmatched = 2, Invalid = 3, Duplicates = 4 };

const char* filter_label(RecordFilter filter);

struct AnalysisRequest {
    std::string hex_text;        // UTF-8, one GT record per line; '#' starts a comment
    std::string prefix_text;     // UTF-8 CSV prefix table; empty means no routing
    std::string input_label;     // shown in the Markdown metadata
    std::string prefix_label;    // shown in the Markdown metadata
    HeaderOffsetConfig offset;   // already validated (see make_offset_config)
    MermaidOptions mermaid;
    bool mask_identifiers = false;
};

struct AnalysisResult {
    bool ok = false;
    std::string error;                   // set when ok is false
    InspectorReport report;
    std::string markdown;                // full report, including Mermaid blocks
    std::vector<bool> duplicate_flags;   // one entry per record: part of a duplicate or loop finding
};

// Turns the form fields into a HeaderOffsetConfig. value_text is the text typed into
// the offset box; an empty string means 0. In bytes mode the value is 0..4096, in
// nibble mode 0..8192. Returns false with a message in *err on bad input.
bool make_offset_config(const std::string& value_text, bool nibble_unit, bool strict, bool extract_mtp3,
                        Mtp3Variant variant, HeaderOffsetConfig* out, std::string* err,
                        FramingMode framing = FramingMode::Legacy);

// Checks a prefix CSV without analysing anything. *rule_count receives the number of rules.
bool validate_prefix_csv(const std::string& csv_text, std::size_t* rule_count, std::string* err);

// Runs the full pipeline. Never throws for bad input: problems are reported in error.
AnalysisResult run_analysis(const AnalysisRequest& request);

// Record indices that pass the filter, in file order.
std::vector<std::size_t> visible_records(const AnalysisResult& result, RecordFilter filter);

// Column titles for the record table, in display order.
std::vector<std::string> record_column_titles();

// Cell text for one record, in the same order as record_column_titles().
std::vector<std::string> record_columns(const AnalysisResult& result, std::size_t record_index);

// Multi-line summary (one "Label: value" per line, separated by '\n'). Counts follow the v1.0.1
// duplicate rule: unique + duplicate hits == valid.
std::string kpi_summary(const InspectorStats& stats);

}  // namespace gti::model

#endif  // SCCP_GT_INSPECTOR_GT_MODEL_HPP
