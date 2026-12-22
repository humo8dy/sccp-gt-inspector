// gt_model.cpp
//
// Portable model layer. Every decision the GUI makes about parsing, validation,
// routing, duplicates and report text goes through the core library; this file only
// arranges the results for display.

#include "gt_model.hpp"

#include "cli.hpp"

#include <iomanip>
#include <sstream>

namespace gti::model {

namespace {

void set_message(std::string* err, const std::string& text) {
    if (err != nullptr) {
        *err = text;
    }
}

// Issues first, then warnings prefixed with "warn: ", joined with "; ".
std::string joined_notes(const GtRecord& rec) {
    std::vector<std::string> parts = rec.issues;
    for (const std::string& warning : rec.warnings) {
        parts.push_back("warn: " + warning);
    }
    return join_strings(parts, "; ");
}

}  // namespace

const char* filter_label(RecordFilter filter) {
    switch (filter) {
        case RecordFilter::All: return "All records";
        case RecordFilter::Matched: return "Matched";
        case RecordFilter::Unmatched: return "Unmatched";
        case RecordFilter::Invalid: return "Invalid";
        case RecordFilter::Duplicates: return "Duplicates";
    }
    return "All records";
}

bool make_offset_config(const std::string& value_text, bool nibble_unit, bool strict, bool extract_mtp3,
                        Mtp3Variant variant, HeaderOffsetConfig* out, std::string* err) {
    if (out == nullptr) {
        set_message(err, "internal error: no offset configuration output");
        return false;
    }
    std::size_t value = 0;
    const std::string trimmed = trim_text(value_text);
    if (!trimmed.empty() && !parse_size_text(trimmed, &value)) {
        set_message(err, "The header offset must be a whole number.");
        return false;
    }

    HeaderOffsetConfig cfg;
    if (nibble_unit) {
        if (value > kMaxModelHeaderBytes * 2) {
            set_message(err, "The header offset in nibbles must be from 0 to 8192.");
            return false;
        }
        cfg.offset_nibbles = value;
    } else {
        if (value > kMaxModelHeaderBytes) {
            set_message(err, "The header offset in bytes must be from 0 to 4096.");
            return false;
        }
        cfg.offset_nibbles = value * 2;
    }
    cfg.nibble_unit = nibble_unit;
    cfg.strict = strict;
    cfg.extract_mtp3 = extract_mtp3;
    cfg.mtp3_variant = variant;
    *out = cfg;
    return true;
}

bool validate_prefix_csv(const std::string& csv_text, std::size_t* rule_count, std::string* err) {
    std::vector<PrefixRule> rules;
    std::string parse_error;
    std::istringstream in(csv_text);
    if (!parse_prefix_csv(in, &rules, &parse_error)) {
        set_message(err, "Prefix table: " + parse_error);
        return false;
    }
    if (rule_count != nullptr) {
        *rule_count = rules.size();
    }
    return true;
}

AnalysisResult run_analysis(const AnalysisRequest& request) {
    AnalysisResult result;

    if (trim_text(request.hex_text).empty()) {
        result.error = "The hex input is empty. Paste or load at least one record.";
        return result;
    }

    std::string error;
    std::vector<GtInputLine> lines;
    std::istringstream hex_in(request.hex_text);
    if (!read_gt_stream(hex_in, &lines, &error)) {
        result.error = error;
        return result;
    }
    if (lines.empty()) {
        result.error = "No records remain after removing blank lines and # comments.";
        return result;
    }

    std::vector<PrefixRule> rules;
    if (!trim_text(request.prefix_text).empty()) {
        std::istringstream prefix_in(request.prefix_text);
        if (!parse_prefix_csv(prefix_in, &rules, &error)) {
            result.error = "Prefix table: " + error;
            return result;
        }
    }

    const std::string prefix_label = request.prefix_label.empty() ? std::string("none") : request.prefix_label;
    result.report = build_report(lines, request.offset, rules, request.input_label, prefix_label);

    result.duplicate_flags.assign(result.report.records.size(), false);
    for (const DuplicateFinding& finding : result.report.findings) {
        for (std::size_t index : finding.record_indices) {
            if (index < result.duplicate_flags.size()) {
                result.duplicate_flags[index] = true;
            }
        }
    }

    if (!render_markdown_report(&result.report, &request.mermaid, &result.markdown)) {
        result.error = "The Markdown report could not be generated.";
        return result;
    }
    result.ok = true;
    return result;
}

std::vector<std::size_t> visible_records(const AnalysisResult& result, RecordFilter filter) {
    std::vector<std::size_t> indices;
    if (!result.ok) {
        return indices;
    }
    for (std::size_t i = 0; i < result.report.records.size(); ++i) {
        const GtRecord& rec = result.report.records[i];
        bool keep = false;
        switch (filter) {
            case RecordFilter::All:
                keep = true;
                break;
            case RecordFilter::Matched:
                keep = rec.valid && rec.matched;
                break;
            case RecordFilter::Unmatched:
                keep = rec.valid && !rec.matched;
                break;
            case RecordFilter::Invalid:
                keep = !rec.valid;
                break;
            case RecordFilter::Duplicates:
                keep = i < result.duplicate_flags.size() && result.duplicate_flags[i];
                break;
        }
        if (keep) {
            indices.push_back(i);
        }
    }
    return indices;
}

std::vector<std::string> record_column_titles() {
    return {"Line", "Valid", "Format", "Digits", "OPC", "DPC", "SLS", "Prefix", "Target", "Dup", "Issues"};
}

std::vector<std::string> record_columns(const AnalysisResult& result, std::size_t record_index) {
    std::vector<std::string> cells;
    if (!result.ok || record_index >= result.report.records.size()) {
        return cells;
    }
    const GtRecord& rec = result.report.records[record_index];
    const bool duplicate = record_index < result.duplicate_flags.size() && result.duplicate_flags[record_index];

    cells.push_back(std::to_string(rec.line_no));
    cells.push_back(rec.valid ? "yes" : "no");
    cells.push_back(format_name(rec.format));
    cells.push_back(rec.digits.empty() ? std::string("-") : rec.digits);
    cells.push_back(rec.mtp3.valid ? std::to_string(rec.mtp3.opc) : std::string("-"));
    cells.push_back(rec.mtp3.valid ? std::to_string(rec.mtp3.dpc) : std::string("-"));
    cells.push_back(rec.mtp3.valid ? std::to_string(static_cast<unsigned>(rec.mtp3.sls)) : std::string("-"));
    cells.push_back(rec.matched ? rec.matched_prefix : std::string("-"));
    cells.push_back(rec.matched ? rec.route_target : std::string("-"));
    cells.push_back(duplicate ? std::string("yes") : std::string("-"));
    const std::string notes = joined_notes(rec);
    cells.push_back(notes.empty() ? std::string("-") : notes);
    return cells;
}

std::string kpi_summary(const InspectorStats& stats) {
    std::ostringstream os;
    os << "Total: " << stats.total << "\n"
       << "Valid: " << stats.valid << "\n"
       << "Invalid: " << stats.invalid << "\n"
       << "Matched: " << stats.matched << "\n"
       << "Unmatched: " << stats.unmatched << "\n"
       << "Unique GT digit strings: " << stats.unique_digits << "\n"
       << "Duplicate hits: " << stats.duplicates << "\n"
       << "Digit length mean: " << std::fixed << std::setprecision(2) << stats.mean_digit_len << "\n"
       << std::defaultfloat
       << "Digit length min: " << stats.min_digit_len << "\n"
       << "Digit length max: " << stats.max_digit_len << "\n";
    return os.str();
}

}  // namespace gti::model
