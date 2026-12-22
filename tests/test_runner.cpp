// test_runner.cpp
//
// Dependency-free unit tests for the GT inspector library. Run with `make test`.

#include "gt_inspector.hpp"

#include <cstdint>
#include <iostream>
#include <sstream>
#include <string>
#include <vector>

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

HeaderOffsetConfig itu_offset_cfg() {
    HeaderOffsetConfig cfg;
    cfg.offset_nibbles = 8;  // 4 bytes
    cfg.extract_mtp3 = true;
    cfg.mtp3_variant = Mtp3Variant::Itu;
    return cfg;
}

void test_hex_helpers() {
    std::string hex;
    std::string err;
    EXPECT_TRUE(normalize_hex("02 48:00-51", &hex, &err));
    EXPECT_TRUE(hex == "02480051");
    EXPECT_TRUE(normalize_hex("0x0a0B", &hex, &err));
    EXPECT_TRUE(hex == "0A0B");
    EXPECT_TRUE(!normalize_hex("12G4", &hex, &err));
    EXPECT_TRUE(err.find("non-hex") != std::string::npos);
    EXPECT_TRUE(!normalize_hex("   ", &hex, &err));
    EXPECT_TRUE(!normalize_hex("0x", &hex, &err));
    EXPECT_TRUE(!normalize_hex("12", nullptr, &err));

    std::vector<std::uint8_t> bytes;
    EXPECT_TRUE(hex_to_bytes("0A0B", &bytes, &err));
    EXPECT_TRUE(bytes.size() == 2 && bytes[0] == 0x0A && bytes[1] == 0x0B);
    EXPECT_TRUE(!hex_to_bytes("0A0", &bytes, &err));
    EXPECT_TRUE(err.find("odd") != std::string::npos);
    EXPECT_TRUE(bytes_to_hex(bytes.data(), bytes.size()) == "0A0B");
}

void test_header_offsets() {
    HeaderOffsetConfig cfg;
    cfg.offset_nibbles = 8;
    std::size_t bytes = 99;
    std::string note;
    std::string err;
    EXPECT_TRUE(resolve_header_offset(cfg, &bytes, &note, &err));
    EXPECT_TRUE(bytes == 4 && note.empty());

    cfg.offset_nibbles = 7;
    cfg.nibble_unit = true;
    cfg.strict = true;
    EXPECT_TRUE(!resolve_header_offset(cfg, &bytes, &note, &err));
    EXPECT_TRUE(err.find("not byte aligned") != std::string::npos);

    cfg.strict = false;
    EXPECT_TRUE(resolve_header_offset(cfg, &bytes, &note, &err));
    EXPECT_TRUE(bytes == 3 && !note.empty());
    EXPECT_TRUE(!resolve_header_offset(cfg, nullptr, &note, &err));
}

void test_bcd_decoding() {
    std::string digits;
    std::string err;
    const std::uint8_t even[] = {0x99, 0x09, 0x10, 0x21, 0x32, 0x43};
    EXPECT_TRUE(decode_bcd_digits(even, 6, &digits, &err));
    EXPECT_TRUE(digits == "999001122334");

    const std::uint8_t odd[] = {0x99, 0x09, 0x10, 0x21, 0x32, 0xF3};
    EXPECT_TRUE(decode_bcd_digits(odd, 6, &digits, &err));
    EXPECT_TRUE(digits == "99900112233");

    const std::uint8_t mid_filler[] = {0x9F, 0x09};
    EXPECT_TRUE(!decode_bcd_digits(mid_filler, 2, &digits, &err));

    const std::uint8_t special[] = {0xAB};
    EXPECT_TRUE(decode_bcd_digits(special, 1, &digits, &err));
    EXPECT_TRUE(digits == "#*");

    EXPECT_TRUE(!decode_bcd_digits(nullptr, 0, &digits, &err));
    EXPECT_TRUE(!decode_bcd_digits(even, 0, &digits, &err));
}

void test_mtp3_labels() {
    Mtp3Context ctx;
    const std::uint8_t itu_label[] = {0x02, 0x48, 0x00, 0x51};  // DPC 2050, OPC 1025, SLS 5
    EXPECT_TRUE(extract_mtp3_label(itu_label, 4, Mtp3Variant::Itu, &ctx));
    EXPECT_TRUE(ctx.valid && ctx.dpc == 2050 && ctx.opc == 1025 && ctx.sls == 5);
    EXPECT_TRUE(ctx.inferred);
    EXPECT_TRUE(!extract_mtp3_label(itu_label, 3, Mtp3Variant::Itu, &ctx));
    EXPECT_TRUE(!ctx.valid && !ctx.note.empty());

    const std::uint8_t ansi_label[] = {0x01, 0x00, 0x00, 0x02, 0x00, 0x00, 0x07};
    EXPECT_TRUE(extract_mtp3_label(ansi_label, 7, Mtp3Variant::Ansi, &ctx));
    EXPECT_TRUE(ctx.dpc == 1 && ctx.opc == 2 && ctx.sls == 7);
}

void test_parse_valid_formats() {
    const HeaderOffsetConfig cfg = itu_offset_cfg();
    std::string err;

    GtRecord f4;
    EXPECT_TRUE(parse_gt_hex("02 48 00 51 12 06 00 12 08 99 09 10 21 32 43", &cfg, &f4, &err));
    EXPECT_TRUE(f4.valid && f4.format == GtFormat::Format4 && f4.digits == "999001122334");
    EXPECT_TRUE(f4.ssn == 6 && f4.translation_type == 0 && f4.numbering_plan == 1);
    EXPECT_TRUE(f4.encoding_scheme == 2 && !f4.odd_flag && f4.nature_of_address == 4);
    EXPECT_TRUE(f4.mtp3.valid && f4.mtp3.opc == 1025 && f4.mtp3.dpc == 2050);

    GtRecord f4_odd;
    EXPECT_TRUE(parse_gt_hex("01 84 00 32 12 08 00 11 88 99 09 10 21 32 F3", &cfg, &f4_odd, &err));
    EXPECT_TRUE(f4_odd.valid && f4_odd.digits == "99900112233" && f4_odd.odd_flag && f4_odd.digits_odd);

    GtRecord f2;
    EXPECT_TRUE(parse_gt_hex("02 08 E8 13 0A 07 05 99 59 55 66 76", &cfg, &f2, &err));
    EXPECT_TRUE(f2.valid && f2.format == GtFormat::Format2 && f2.digits == "9995556667");
    EXPECT_TRUE(f2.translation_type == 5 && f2.mtp3.opc == 4000);

    GtRecord f1;
    EXPECT_TRUE(parse_gt_hex("01 84 00 32 06 08 06 99 89 88 77", &cfg, &f1, &err));
    EXPECT_TRUE(f1.valid && f1.format == GtFormat::Format1 && f1.digits == "99988877");
    EXPECT_TRUE(f1.nature_of_address == 3 && !f1.odd_flag);

    GtRecord f3;
    EXPECT_TRUE(parse_gt_hex("02 08 E8 13 0E 06 00 72 32 54 76 98", &cfg, &f3, &err));
    EXPECT_TRUE(f3.valid && f3.format == GtFormat::Format3 && f3.digits == "23456789");
    EXPECT_TRUE(f3.numbering_plan == 7 && f3.encoding_scheme == 2);

    GtRecord with_pc;
    EXPECT_TRUE(parse_gt_hex("02 48 00 51 13 01 0A 06 00 12 08 99 09 00 11 21 22", &cfg, &with_pc, &err));
    EXPECT_TRUE(with_pc.valid && with_pc.has_point_code && with_pc.point_code == 0x0A01);
    EXPECT_TRUE(with_pc.digits == "999000111222");
}

void test_parse_invalid_records() {
    const HeaderOffsetConfig cfg = itu_offset_cfg();
    std::string err;
    GtRecord rec;

    EXPECT_TRUE(!parse_gt_hex("02 48 00 51 12 06 00 12 08 99 09 10 21 32 4", &cfg, &rec, &err));
    EXPECT_TRUE(!rec.valid && err.find("odd") != std::string::npos);

    EXPECT_TRUE(!parse_gt_hex("02 48 00 51 12 06 00 12 08 9G 09 10 21 32 43", &cfg, &rec, &err));
    EXPECT_TRUE(!rec.valid && err.find("non-hex") != std::string::npos);

    EXPECT_TRUE(!parse_gt_hex("02 48 00 51 12 06 00", &cfg, &rec, &err));
    EXPECT_TRUE(!rec.valid && err.find("truncated GT header") != std::string::npos);

    EXPECT_TRUE(!parse_gt_hex("02 48", &cfg, &rec, &err));
    EXPECT_TRUE(!rec.valid && err.find("exceeds record length") != std::string::npos);

    EXPECT_TRUE(!parse_gt_hex("02 48 00 51", &cfg, &rec, &err));
    EXPECT_TRUE(!rec.valid && err.find("no bytes") != std::string::npos);

    EXPECT_TRUE(!parse_gt_hex("02 48 00 51 00 06", &cfg, &rec, &err));
    EXPECT_TRUE(!rec.valid && err.find("unsupported GTI") != std::string::npos);

    // NAI says odd but 12 digits decode.
    EXPECT_TRUE(!parse_gt_hex("02 48 00 51 12 08 00 11 88 99 09 10 21 32 43", &cfg, &rec, &err));
    EXPECT_TRUE(!rec.valid && err.find("odd/even") != std::string::npos);

    EXPECT_TRUE(!parse_gt_hex("12", &cfg, nullptr, &err));
    EXPECT_TRUE(err.find("null record") != std::string::npos);
}

void test_prefix_matching() {
    std::vector<PrefixRule> rules;
    rules.push_back(PrefixRule{"999", "ALPHA", ""});
    rules.push_back(PrefixRule{"99900", "CHARLIE", ""});
    rules.push_back(PrefixRule{"9998", "DELTA", ""});

    const PrefixRule* rule = nullptr;
    EXPECT_TRUE(match_longest_prefix(rules, "999001122334", &rule));
    EXPECT_TRUE(rule != nullptr && rule->target == "CHARLIE");
    EXPECT_TRUE(match_longest_prefix(rules, "99988877", &rule) && rule->target == "DELTA");
    EXPECT_TRUE(match_longest_prefix(rules, "9995556667", &rule) && rule->target == "ALPHA");
    EXPECT_TRUE(!match_longest_prefix(rules, "447700900123", &rule));
    EXPECT_TRUE(!match_longest_prefix(rules, "", &rule));
    EXPECT_TRUE(!match_longest_prefix({}, "999", &rule));
    EXPECT_TRUE(match_longest_prefix(rules, "99900", nullptr));
}

void test_csv_prefix_table() {
    std::istringstream csv("# comment\nprefix,target,note\n999,ALPHA,\"synthetic, quoted\"\n9990,BRAVO\n");
    std::vector<PrefixRule> rules;
    std::string err;
    EXPECT_TRUE(parse_prefix_csv(csv, &rules, &err));
    EXPECT_TRUE(rules.size() == 2);
    EXPECT_TRUE(rules.size() == 2 && rules[0].note == "synthetic, quoted" && rules[1].target == "BRAVO");

    std::istringstream bad("999,ALPHA\n99x,BRAVO\n");
    EXPECT_TRUE(!parse_prefix_csv(bad, &rules, &err));

    std::istringstream dup("999,ALPHA\n999,BRAVO\n");
    EXPECT_TRUE(!parse_prefix_csv(dup, &rules, &err));
    EXPECT_TRUE(err.find("duplicate prefix") != std::string::npos);

    std::istringstream open_quote("999,\"ALPHA\n");
    EXPECT_TRUE(!parse_prefix_csv(open_quote, &rules, &err));
}

void test_gt_stream_reader() {
    std::istringstream in("# header comment\n\n02 48 # inline note\n   \n");
    std::vector<GtInputLine> lines;
    std::string err;
    EXPECT_TRUE(read_gt_stream(in, &lines, &err));
    EXPECT_TRUE(lines.size() == 1 && lines[0].line_no == 3 && lines[0].text == "02 48");
}

void test_duplicates_and_ping_pong() {
    const std::vector<GtInputLine> lines = {
        {1, "02 48 00 51 12 06 00 12 08 99 09 10 21 32 43"},
        {2, "01 84 00 32 12 08 00 11 88 99 09 10 21 32 F3"},
        {3, "02 48 00 51 12 06 00 12 08 99 09 10 21 32 43"},
        {4, "01 84 00 32 12 06 00 12 08 99 09 10 21 32 43"},
        {5, "02 48 00 51 12 06 00 12 08 99 09 10 21 32 4"},
        {6, "02 48"},
    };
    const std::vector<PrefixRule> rules = {PrefixRule{"99900", "CHARLIE", ""}};
    const InspectorReport report =
        build_report(lines, itu_offset_cfg(), rules, "unit-test", "unit-rules");

    EXPECT_TRUE(report.stats.total == 6);
    EXPECT_TRUE(report.stats.valid == 4 && report.stats.invalid == 2);
    EXPECT_TRUE(report.stats.matched == 4 && report.stats.unmatched == 0);
    EXPECT_TRUE(report.stats.unique_digits == 2);
    EXPECT_TRUE(report.stats.duplicates == 2);
    EXPECT_TRUE(report.findings.size() == 2);

    std::size_t ping_pong_count = 0;
    for (const DuplicateFinding& f : report.findings) {
        if (f.ping_pong) {
            ++ping_pong_count;
            EXPECT_TRUE(f.occurrences == 3);
        }
    }
    EXPECT_TRUE(ping_pong_count == 1);
    EXPECT_TRUE(report.records[0].matched && report.records[0].route_target == "CHARLIE");
    EXPECT_TRUE(!report.records[4].valid);
}

void test_empty_inputs() {
    const InspectorReport empty = build_report({}, HeaderOffsetConfig{}, {}, "", "");
    EXPECT_TRUE(empty.stats.total == 0 && empty.stats.valid == 0);
    EXPECT_TRUE(empty.stats.mean_digit_len == 0.0);
    EXPECT_TRUE(empty.findings.empty());

    std::string md;
    EXPECT_TRUE(render_markdown_report(&empty, nullptr, &md));
    EXPECT_TRUE(md.find("No GT records were supplied") != std::string::npos);

    std::string csv;
    EXPECT_TRUE(render_csv(&empty, &csv));
    EXPECT_TRUE(csv.find("line,valid,format") == 0);
}

void test_mermaid_rendering() {
    const std::vector<GtInputLine> lines = {
        {1, "02 48 00 51 12 06 00 12 08 99 09 10 21 32 43"},
        {2, "01 84 00 32 12 06 00 12 08 99 09 10 21 32 43"},
    };
    const std::vector<PrefixRule> rules = {PrefixRule{"99900", "ROUTE-CHARLIE", ""}};
    const InspectorReport report = build_report(lines, itu_offset_cfg(), rules, "unit", "unit");

    std::string flow;
    MermaidOptions opts;
    EXPECT_TRUE(render_mermaid_diagram(&report, &opts, &flow));
    EXPECT_TRUE(flow.find("flowchart LR") == 0);
    EXPECT_TRUE(flow.find("subgraph grp_matched") != std::string::npos);
    EXPECT_TRUE(flow.find("loop suspect") != std::string::npos);

    std::string seq;
    EXPECT_TRUE(render_mermaid_sequence(&report, &opts, &seq));
    EXPECT_TRUE(seq.find("sequenceDiagram") == 0);

    std::string tiny;
    MermaidOptions small;
    small.max_nodes = 1;  // only the batch node fits, so every candidate is omitted
    EXPECT_TRUE(render_mermaid_diagram(&report, &small, &tiny));
    EXPECT_TRUE(tiny.find("truncated") != std::string::npos);

    EXPECT_TRUE(sanitize_mermaid_label("a \"b\" [c] | d", 64) == "a b c d");
    EXPECT_TRUE(sanitize_mermaid_label("x;y#z:w", 64) == "xyzw");
    EXPECT_TRUE(sanitize_mermaid_label("abcdefghijklmnop", 10) == "abcdefg...");

    EXPECT_TRUE(!render_mermaid_diagram(nullptr, &opts, &flow));
    EXPECT_TRUE(!render_mermaid_sequence(&report, &opts, nullptr));
}

void test_markdown_and_exports() {
    const std::vector<GtInputLine> lines = {
        {1, "02 48 00 51 12 06 00 12 08 99 09 10 21 32 43"},
        {2, "02 48 00 51 12 06 00 12 08 99 09 10 21 32 4"},
    };
    const InspectorReport report =
        build_report(lines, itu_offset_cfg(), {PrefixRule{"99900", "CHARLIE", ""}}, "in|put", "rules");

    std::string md;
    MermaidOptions both;
    both.style = MermaidStyle::Both;
    EXPECT_TRUE(render_markdown_report(&report, &both, &md));
    EXPECT_TRUE(md.find("```mermaid") != std::string::npos);
    EXPECT_TRUE(md.find("sequenceDiagram") != std::string::npos);
    EXPECT_TRUE(md.find("in\\|put") != std::string::npos);
    EXPECT_TRUE(md.find("| Metric | Value |") != std::string::npos);

    std::string json;
    EXPECT_TRUE(render_json(&report, &json));
    EXPECT_TRUE(json.find("\"records\"") != std::string::npos);
    EXPECT_TRUE(json.find("\"findings\"") != std::string::npos);

    std::string csv;
    EXPECT_TRUE(render_csv(&report, &csv));
    EXPECT_TRUE(csv.find("999001122334") != std::string::npos);

    std::string table;
    EXPECT_TRUE(render_table(&report, false, &table));
    EXPECT_TRUE(table.find("CHARLIE") != std::string::npos);
    EXPECT_TRUE(table.find("\x1b[") == std::string::npos);

    std::string err;
    std::string dispatched;
    EXPECT_TRUE(render_export(&report, OutputFormat::Csv, nullptr, false, &dispatched, &err));
    EXPECT_TRUE(!render_export(nullptr, OutputFormat::Csv, nullptr, false, &dispatched, &err));
    EXPECT_TRUE(!render_export(&report, OutputFormat::Json, nullptr, false, nullptr, &err));
}

void test_names_and_utilities() {
    EXPECT_TRUE(std::string(format_name(GtFormat::Format4)) == "F4");
    EXPECT_TRUE(std::string(format_name(GtFormat::Unknown)) == "unknown");
    EXPECT_TRUE(std::string(variant_name(Mtp3Variant::Ansi)) == "ansi");
    EXPECT_TRUE(std::string(mermaid_style_name(MermaidStyle::Both)) == "both");
    EXPECT_TRUE(route_label(1025, 2050) == "1025->2050");
    EXPECT_TRUE(trim_text("  x y  ") == "x y");
    EXPECT_TRUE(join_strings({"a", "b"}, ", ") == "a, b");
}

}  // namespace

int main() {
    test_hex_helpers();
    test_header_offsets();
    test_bcd_decoding();
    test_mtp3_labels();
    test_parse_valid_formats();
    test_parse_invalid_records();
    test_prefix_matching();
    test_csv_prefix_table();
    test_gt_stream_reader();
    test_duplicates_and_ping_pong();
    test_empty_inputs();
    test_mermaid_rendering();
    test_markdown_and_exports();
    test_names_and_utilities();

    std::cout << g_checks << " checks, " << g_failures << " failure(s)\n";
    return g_failures == 0 ? 0 : 1;
}
