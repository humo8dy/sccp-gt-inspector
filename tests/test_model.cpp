// test_model.cpp
//
// Unit tests for the portable model layer used by the Win32 GUI. No platform code
// is involved, so these run on Linux and Windows alike.

#include "gt_model.hpp"
#include "cli.hpp"

#include <iostream>
#include <string>

namespace {

int g_checks = 0;
int g_failures = 0;

#define EXPECT_TRUE(expr)                                                   \
    do {                                                                    \
        ++g_checks;                                                         \
        if (!(expr)) {                                                      \
            ++g_failures;                                                   \
            std::cerr << __FILE__ << ":" << __LINE__                        \
                      << ": expectation failed: " #expr "\n";               \
        }                                                                   \
    } while (0)

using namespace gti;
using namespace gti::model;

// The same synthetic dump as data/sample_gt.txt. The 11-line preamble is copied so
// that record line numbers match the file: the first record is on line 12.
const char kSampleHex[] =
    "# sccp-gt-inspector sample GT dump\n"
    "# SYNTHETIC DATA ONLY. Digits use reserved or drama-style test ranges and do not represent live numbers or operators.\n"
    "#\n"
    "# Each record is a 4-byte ITU MTP3 routing label (DPC, OPC, SLS) followed by an SCCP called party address.\n"
    "# Routing labels used below:\n"
    "#   L1 = 02 48 00 51  -> OPC 1025, DPC 2050, SLS 5\n"
    "#   L2 = 01 84 00 32  -> OPC 2050, DPC 1025, SLS 3\n"
    "#   L3 = 02 08 E8 13  -> OPC 4000, DPC 2050, SLS 1\n"
    "#\n"
    "# Demo: sccp-gt-inspector --file data/sample_gt.txt --offset-bytes 4 --extract-mtp3 --prefixes data/sample_prefixes.csv\n"
    "\n"
    "02 48 00 51 12 06 00 12 08 99 09 10 21 32 43\n"
    "01 84 00 32 12 08 00 11 88 99 09 10 21 32 F3\n"
    "02 08 E8 13 0A 07 05 99 59 55 66 76\n"
    "01 84 00 32 06 08 06 99 89 88 77\n"
    "02 48 00 51 13 01 0A 06 00 12 08 99 09 00 11 21 22\n"
    "02 48 00 51 12 06 00 12 08 99 09 10 21 32 43\n"
    "01 84 00 32 12 06 00 12 08 99 09 10 21 32 43\n"
    "02 48 00 51 12 06 00 12 08 99 09 10 21 32 4\n"
    "02 48 00 51 12 06 00 12 08 9G 09 10 21 32 43\n"
    "02 48 00 51 12 06 00\n"
    "02 48\n"
    "02 08 E8 13 0E 06 00 72 32 54 76 98\n"
    "02 48 00 51 0A 07 05 44 77 00 09 10 32\n";

const char kSamplePrefixes[] =
    "prefix,target,note\n"
    "999,ROUTE-ALPHA,default synthetic range\n"
    "9995,ROUTE-BRAVO,more specific synthetic range\n"
    "99900,ROUTE-CHARLIE,most specific range used by the demo\n"
    "9998,ROUTE-DELTA,synthetic test range\n"
    "2345,ROUTE-ECHO,E.214-style synthetic range\n";

AnalysisRequest sample_request(const HeaderOffsetConfig& offset) {
    AnalysisRequest request;
    request.hex_text = kSampleHex;
    request.prefix_text = kSamplePrefixes;
    request.input_label = "unit test";
    request.prefix_label = "unit test prefixes";
    request.offset = offset;
    request.mermaid.style = MermaidStyle::Both;
    return request;
}

HeaderOffsetConfig four_byte_itu() {
    HeaderOffsetConfig cfg;
    make_offset_config("4", false, false, true, Mtp3Variant::Itu, &cfg, nullptr);
    return cfg;
}

void test_offset_validation() {
    HeaderOffsetConfig cfg;
    std::string err;

    EXPECT_TRUE(make_offset_config("4", false, false, true, Mtp3Variant::Itu, &cfg, &err));
    EXPECT_TRUE(cfg.offset_nibbles == 8 && !cfg.nibble_unit && cfg.extract_mtp3);
    EXPECT_TRUE(cfg.mtp3_variant == Mtp3Variant::Itu && !cfg.strict);

    EXPECT_TRUE(make_offset_config("  ", false, false, false, Mtp3Variant::Itu, &cfg, &err));
    EXPECT_TRUE(cfg.offset_nibbles == 0);

    EXPECT_TRUE(make_offset_config("7", true, true, false, Mtp3Variant::Ansi, &cfg, &err));
    EXPECT_TRUE(cfg.offset_nibbles == 7 && cfg.nibble_unit && cfg.strict);
    EXPECT_TRUE(cfg.mtp3_variant == Mtp3Variant::Ansi && !cfg.extract_mtp3);

    EXPECT_TRUE(!make_offset_config("abc", false, false, false, Mtp3Variant::Itu, &cfg, &err));
    EXPECT_TRUE(err.find("whole number") != std::string::npos);
    EXPECT_TRUE(!make_offset_config("-1", false, false, false, Mtp3Variant::Itu, &cfg, &err));
    EXPECT_TRUE(!make_offset_config("4097", false, false, false, Mtp3Variant::Itu, &cfg, &err));
    EXPECT_TRUE(make_offset_config("4096", false, false, false, Mtp3Variant::Itu, &cfg, &err));
    EXPECT_TRUE(!make_offset_config("8193", true, false, false, Mtp3Variant::Itu, &cfg, &err));
    EXPECT_TRUE(make_offset_config("8192", true, false, false, Mtp3Variant::Itu, &cfg, &err));
    EXPECT_TRUE(!make_offset_config("4", false, false, false, Mtp3Variant::Itu, nullptr, &err));
}

void test_prefix_validation() {
    std::size_t rules = 0;
    std::string err;
    EXPECT_TRUE(validate_prefix_csv(kSamplePrefixes, &rules, &err));
    EXPECT_TRUE(rules == 5);

    EXPECT_TRUE(validate_prefix_csv("", &rules, &err) && rules == 0);

    EXPECT_TRUE(!validate_prefix_csv("999,A\n99x,B\n", &rules, &err));
    EXPECT_TRUE(err.find("Prefix table:") == 0);
    EXPECT_TRUE(!validate_prefix_csv("999,A\n999,B\n", &rules, &err));
}

void test_pipeline_matches_cli_counts() {
    const AnalysisResult result = run_analysis(sample_request(four_byte_itu()));
    EXPECT_TRUE(result.ok);
    EXPECT_TRUE(result.error.empty());

    const InspectorStats& s = result.report.stats;
    EXPECT_TRUE(s.total == 13);
    EXPECT_TRUE(s.valid == 9);
    EXPECT_TRUE(s.invalid == 4);
    EXPECT_TRUE(s.matched == 8);
    EXPECT_TRUE(s.unmatched == 1);
    EXPECT_TRUE(s.duplicates == 2);
    EXPECT_TRUE(result.report.findings.size() == 2);

    EXPECT_TRUE(result.markdown.find("```mermaid") != std::string::npos);
    EXPECT_TRUE(result.markdown.find("flowchart LR") != std::string::npos);
    EXPECT_TRUE(result.markdown.find("sequenceDiagram") != std::string::npos);
    EXPECT_TRUE(result.markdown.find("unit test prefixes") != std::string::npos);

    EXPECT_TRUE(result.report.records.size() == 13);
    EXPECT_TRUE(result.report.records[0].line_no == 12);
}

void test_pipeline_errors_are_reported() {
    AnalysisRequest empty = sample_request(four_byte_itu());
    empty.hex_text = "   \n\n";
    AnalysisResult r = run_analysis(empty);
    EXPECT_TRUE(!r.ok && r.error.find("empty") != std::string::npos);

    AnalysisRequest comments = sample_request(four_byte_itu());
    comments.hex_text = "# only a comment\n";
    r = run_analysis(comments);
    EXPECT_TRUE(!r.ok && r.error.find("No records") != std::string::npos);

    AnalysisRequest bad_prefix = sample_request(four_byte_itu());
    bad_prefix.prefix_text = "999,A\n99x,B\n";
    r = run_analysis(bad_prefix);
    EXPECT_TRUE(!r.ok && r.error.find("Prefix table") != std::string::npos);
}

void test_strict_mode_turns_misaligned_offsets_into_invalid_records() {
    HeaderOffsetConfig cfg;
    make_offset_config("7", true, true, false, Mtp3Variant::Itu, &cfg, nullptr);
    AnalysisRequest request = sample_request(cfg);
    request.hex_text = "02 48 00 51 12 06 00 12 08 99 09 10 21 32 43\n";
    const AnalysisResult strict = run_analysis(request);
    EXPECT_TRUE(strict.ok);
    EXPECT_TRUE(strict.report.stats.invalid == 1);

    make_offset_config("7", true, false, false, Mtp3Variant::Itu, &cfg, nullptr);
    request.offset = cfg;
    const AnalysisResult lenient = run_analysis(request);
    EXPECT_TRUE(lenient.ok);
    EXPECT_TRUE(lenient.report.stats.invalid == 1);   // v1.0.1: 7 nibbles leave an odd remainder
}

void test_filters_select_the_expected_records() {
    const AnalysisResult result = run_analysis(sample_request(four_byte_itu()));
    EXPECT_TRUE(visible_records(result, RecordFilter::All).size() == 13);
    EXPECT_TRUE(visible_records(result, RecordFilter::Matched).size() == 8);
    EXPECT_TRUE(visible_records(result, RecordFilter::Unmatched).size() == 1);
    EXPECT_TRUE(visible_records(result, RecordFilter::Invalid).size() == 4);
    EXPECT_TRUE(visible_records(result, RecordFilter::Duplicates).size() == 3);

    // Duplicates are the records on lines 12, 17 and 18 (indices 0, 5 and 6).
    const std::vector<std::size_t> dups = visible_records(result, RecordFilter::Duplicates);
    EXPECT_TRUE(dups.size() == 3 && dups[0] == 0 && dups[1] == 5 && dups[2] == 6);

    // Filtering an empty result is safe.
    const AnalysisResult empty;
    EXPECT_TRUE(visible_records(empty, RecordFilter::All).empty());
}

void test_record_columns() {
    const AnalysisResult result = run_analysis(sample_request(four_byte_itu()));
    const std::vector<std::string> titles = record_column_titles();
    EXPECT_TRUE(titles.size() == 12);
    EXPECT_TRUE(titles.front() == "Line" && titles.back() == "Issues");

    const std::vector<std::string> first = record_columns(result, 0);
    EXPECT_TRUE(first.size() == titles.size());
    EXPECT_TRUE(first[0] == "12" && first[1] == "yes" && first[2] == "F4");
    EXPECT_TRUE(first[3] == "999001122334" && first[4] == "1025" && first[5] == "2050" && first[6] == "5");
    EXPECT_TRUE(first[7] == "first" && first[8] == "99900" && first[9] == "ROUTE-CHARLIE");
    EXPECT_TRUE(first[10] == "legacy" && first[11] == "-");

    // Line 19 is the odd-length hex record: invalid, unmatched, no routing label.
    const std::vector<std::string> invalid = record_columns(result, 7);
    EXPECT_TRUE(invalid[0] == "19" && invalid[1] == "no");
    EXPECT_TRUE(invalid[3] == "-" && invalid[8] == "-" && invalid[9] == "-");
    EXPECT_TRUE(invalid[10].find("odd number of nibbles") != std::string::npos);
    EXPECT_TRUE(invalid[11] == "-");

    // Out-of-range access returns no cells instead of reading past the end.
    EXPECT_TRUE(record_columns(result, 999).empty());
    EXPECT_TRUE(record_columns(AnalysisResult(), 0).empty());
}

void test_kpi_summary() {
    const AnalysisResult result = run_analysis(sample_request(four_byte_itu()));
    const std::string text = kpi_summary(result.report.stats);
    EXPECT_TRUE(text.find("Total: 13\n") != std::string::npos);
    EXPECT_TRUE(text.find("Valid: 9\n") != std::string::npos);
    EXPECT_TRUE(text.find("Invalid: 4\n") != std::string::npos);
    EXPECT_TRUE(text.find("Unique GT digit strings: 7\n") != std::string::npos);
    EXPECT_TRUE(text.find("Duplicate hits (repeats): 2\n") != std::string::npos);
    EXPECT_TRUE(text.find("Rows in duplicate groups: 3\n") != std::string::npos);
    EXPECT_TRUE(text.find("Digit length mean: 10.78\n") != std::string::npos);
    EXPECT_TRUE(text.find("Digit length min: 8\n") != std::string::npos);
    EXPECT_TRUE(text.find("Digit length max: 12\n") != std::string::npos);
}

void test_filter_labels() {
    EXPECT_TRUE(std::string(filter_label(RecordFilter::All)) == "All records");
    EXPECT_TRUE(std::string(filter_label(RecordFilter::Duplicates)) == "Duplicates");
}

}  // namespace

void test_cli_mask_flag() {
    const char* enabled_args[] = {"sccp-gt-inspector", "--hex", "12 06", "--mask-identifiers"};
    CliOptions enabled;
    std::string error;
    EXPECT_TRUE(parse_cli(4, enabled_args, &enabled, &error) == CliStatus::Ok);
    EXPECT_TRUE(enabled.mask_identifiers);

    const char* default_args[] = {"sccp-gt-inspector", "--hex", "12 06"};
    CliOptions defaults;
    EXPECT_TRUE(parse_cli(3, default_args, &defaults, &error) == CliStatus::Ok);
    EXPECT_TRUE(!defaults.mask_identifiers);

    const char* value_args[] = {"sccp-gt-inspector", "--hex", "12 06", "--mask-identifiers=yes"};
    EXPECT_TRUE(parse_cli(4, value_args, &defaults, &error) == CliStatus::UsageError);

    const char* routing_args[] = {"sccp-gt-inspector", "--hex", "12 06", "--routing-table", "data/sample_routing_expectations.csv"};
    CliOptions routing;
    EXPECT_TRUE(parse_cli(5, routing_args, &routing, &error) == CliStatus::Ok);
    EXPECT_TRUE(routing.routing_table_file == "data/sample_routing_expectations.csv");
}

void test_model_identifier_masking() {
    AnalysisRequest request;
    request.hex_text = "12 06 00 12 08 99 09 10 21 32 43";
    request.offset.framing = FramingMode::Raw;
    request.mask_identifiers = true;
    const AnalysisResult result = run_analysis(request);
    EXPECT_TRUE(result.ok);
    EXPECT_TRUE(result.report.mask_identifiers);
    const std::vector<std::string> cells = record_columns(result, 0);
    EXPECT_TRUE(cells.size() > 3 && cells[3] == "999*******34");
}

int main() {
    test_model_identifier_masking();
    test_cli_mask_flag();
    test_offset_validation();
    test_prefix_validation();
    test_pipeline_matches_cli_counts();
    test_pipeline_errors_are_reported();
    test_strict_mode_turns_misaligned_offsets_into_invalid_records();
    test_filters_select_the_expected_records();
    test_record_columns();
    test_kpi_summary();
    test_filter_labels();

    std::cout << g_checks << " model checks, " << g_failures << " failure(s)\n";
    return g_failures == 0 ? 0 : 1;
}
