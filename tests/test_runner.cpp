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
    EXPECT_TRUE(bytes == 8 && note.empty());

    cfg.offset_nibbles = 7;
    cfg.nibble_unit = true;
    cfg.strict = true;
    EXPECT_TRUE(!resolve_header_offset(cfg, &bytes, &note, &err));
    EXPECT_TRUE(err.find("not byte aligned") != std::string::npos);

    cfg.strict = false;
    EXPECT_TRUE(resolve_header_offset(cfg, &bytes, &note, &err));
    EXPECT_TRUE(bytes == 7 && !note.empty());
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
    EXPECT_TRUE(csv.find("line,valid,dup_status,framing_used") == 0);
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


// ---------------------------------------------------------------------------
// Version 1.0.1 regression tests: framing modes, exact nibble offsets, BCD filler and
// padding, the 15-digit boundary, duplicate consistency, and prefix CSV matching.
// ---------------------------------------------------------------------------

bool has_text(const std::string& text, const std::string& needle) {
    return text.find(needle) != std::string::npos;
}

HeaderOffsetConfig make_cfg(std::size_t nibbles, bool nibble_unit, FramingMode mode, bool extract = false,
                            bool strict = false) {
    HeaderOffsetConfig cfg;
    cfg.offset_nibbles = nibbles;
    cfg.nibble_unit = nibble_unit;
    cfg.framing = mode;
    cfg.extract_mtp3 = extract;
    cfg.strict = strict;
    return cfg;
}

void test_v101_version_and_framing_names() {
    EXPECT_TRUE(std::string(kToolVersion) == "1.0.2");
    EXPECT_TRUE(std::string(kToolName) == "sccp-gt-inspector");
    EXPECT_TRUE(std::string(framing_name(FramingMode::Auto)) == "auto");
    FramingMode mode = FramingMode::Legacy;
    EXPECT_TRUE(parse_framing_name("mtp3-itu-sccp", &mode) && mode == FramingMode::Mtp3Itu);
    EXPECT_TRUE(parse_framing_name("raw-sccp-addr", &mode) && mode == FramingMode::Raw);
    EXPECT_TRUE(!parse_framing_name("sctp", &mode));
}

void test_v101_header_offset_zero() {
    const std::string raw = "12 06 00 12 08 99 09 10 21 32 43";   // raw SCCP address: GTI 4, SSN 6
    GtRecord rec;
    std::string err;

    // Legacy with extraction at offset 0: valid, and the missing label is a note, not a warning.
    HeaderOffsetConfig legacy = make_cfg(0, false, FramingMode::Legacy, true);
    EXPECT_TRUE(parse_gt_hex(raw, &legacy, &rec, &err));
    EXPECT_TRUE(rec.valid && rec.warnings.empty());
    EXPECT_TRUE(!rec.mtp3.valid);
    EXPECT_TRUE(rec.framing_issues.empty());
    EXPECT_TRUE(rec.framing_notes.size() == 1 && has_text(rec.framing_notes[0], "header offset is 0"));
    EXPECT_TRUE(rec.header_offset_nibbles == 0 && rec.header_offset_bytes == 0);
    EXPECT_TRUE(rec.framing_used == "legacy" && rec.digits == "999001122334");

    // The same at nibble units.
    HeaderOffsetConfig zero_nibbles = make_cfg(0, true, FramingMode::Legacy, true);
    EXPECT_TRUE(parse_gt_hex(raw, &zero_nibbles, &rec, &err) && rec.valid && rec.warnings.empty());

    // Raw framing never mentions an MTP3 label.
    HeaderOffsetConfig raw_cfg = make_cfg(0, false, FramingMode::Raw, true);
    EXPECT_TRUE(parse_gt_hex(raw, &raw_cfg, &rec, &err) && rec.valid);
    EXPECT_TRUE(rec.framing_notes.empty() && rec.framing_used == "raw");
    EXPECT_TRUE(!rec.mtp3.valid);

    // mtp3-itu on a record shorter than a label is a framing issue, and the GT is not judged.
    HeaderOffsetConfig itu = make_cfg(0, false, FramingMode::Mtp3Itu);
    EXPECT_TRUE(!parse_gt_hex("12 06", &itu, &rec, &err));
    EXPECT_TRUE(!rec.valid && rec.issues.empty() && rec.framing_issues.size() == 1);
    EXPECT_TRUE(has_text(rec.framing_issues[0], "too short"));

    // mtp3-itu with a real label: the label is read and the GT decodes.
    EXPECT_TRUE(parse_gt_hex("02 48 00 51 12 06 00 12 08 99 09 10 21 32 43", &itu, &rec, &err));
    EXPECT_TRUE(rec.valid && rec.mtp3.valid && rec.mtp3.opc == 1025 && rec.mtp3.dpc == 2050);

    // Auto: a raw address is taken as raw; a labelled record is detected as MTP3 ITU.
    HeaderOffsetConfig auto_cfg = make_cfg(0, false, FramingMode::Auto);
    EXPECT_TRUE(parse_gt_hex(raw, &auto_cfg, &rec, &err) && rec.valid);
    EXPECT_TRUE(rec.framing_used == "raw (auto)");
    EXPECT_TRUE(parse_gt_hex("02 48 00 51 12 06 00 12 08 99 09 10 21 32 43", &auto_cfg, &rec, &err));
    EXPECT_TRUE(rec.valid && rec.framing_used == "mtp3-itu (auto)" && rec.mtp3.opc == 1025);
}

void test_v101_nibble_offsets() {
    const std::string raw_record = "12 06 00 12 08 99 09 10 21 32 43";
    const std::string labelled = "02 48 00 51 " + raw_record;
    GtRecord rec;
    std::string err;

    // One leading nibble, then the raw record: exactly one nibble is skipped and the record decodes.
    HeaderOffsetConfig one = make_cfg(1, true, FramingMode::Raw);
    EXPECT_TRUE(parse_gt_hex("0 " + raw_record, &one, &rec, &err));
    EXPECT_TRUE(rec.valid && rec.header_offset_nibbles == 1 && rec.header_offset_bytes == 0);
    EXPECT_TRUE(rec.digits == "999001122334");
    EXPECT_TRUE(rec.framing_notes.size() == 1 && has_text(rec.framing_notes[0], "not byte aligned"));

    // Strict mode rejects the same odd offset.
    HeaderOffsetConfig one_strict = make_cfg(1, true, FramingMode::Raw, false, true);
    EXPECT_TRUE(!parse_gt_hex("0 " + raw_record, &one_strict, &rec, &err));
    EXPECT_TRUE(!rec.valid && has_text(err, "not byte aligned"));

    // Seven nibbles leave an odd remainder: rejected as a framing issue, never silently truncated.
    HeaderOffsetConfig seven = make_cfg(7, true, FramingMode::Raw);
    EXPECT_TRUE(!parse_gt_hex(raw_record, &seven, &rec, &err));
    EXPECT_TRUE(rec.framing_issues.size() == 1 && has_text(rec.framing_issues[0], "odd number of nibbles"));

    // Eight nibbles are four bytes: the legacy label is read from them and the record decodes.
    HeaderOffsetConfig eight = make_cfg(8, true, FramingMode::Legacy, true);
    EXPECT_TRUE(parse_gt_hex(labelled, &eight, &rec, &err));
    EXPECT_TRUE(rec.valid && rec.header_offset_bytes == 4 && rec.mtp3.valid && rec.mtp3.opc == 1025);

    // Resolution itself: non-strict keeps the exact nibble count and notes it.
    std::size_t nibbles = 0;
    std::string note;
    HeaderOffsetConfig seven_cfg = make_cfg(7, true, FramingMode::Raw);
    EXPECT_TRUE(resolve_header_offset(seven_cfg, &nibbles, &note, &err));
    EXPECT_TRUE(nibbles == 7 && !note.empty());
}

void test_v101_bcd_filler_and_padding() {
    GtRecord rec;
    std::string err;
    HeaderOffsetConfig raw = make_cfg(0, false, FramingMode::Raw);

    // Odd count closed by a filler F: valid, 11 digits, filler excluded.
    EXPECT_TRUE(parse_gt_hex("12 06 00 11 88 99 09 10 21 32 F3", &raw, &rec, &err));
    EXPECT_TRUE(rec.valid && rec.digits == "99900112233" && rec.digits.size() == 11 && rec.digits_odd);
    EXPECT_TRUE(rec.padding_octets == 0);

    // A trailing 0xFF octet is padding: still valid, reported as a warning.
    EXPECT_TRUE(parse_gt_hex("12 06 00 11 88 99 09 10 21 32 F3 FF", &raw, &rec, &err));
    EXPECT_TRUE(rec.valid && rec.digits == "99900112233" && rec.padding_octets == 1);
    EXPECT_TRUE(rec.warnings.size() == 1 && has_text(rec.warnings[0], "padding"));

    // Two padding octets.
    EXPECT_TRUE(parse_gt_hex("12 06 00 11 88 99 09 10 21 32 F3 FF FF", &raw, &rec, &err));
    EXPECT_TRUE(rec.valid && rec.padding_octets == 2);

    // Even count with no filler, followed by padding.
    EXPECT_TRUE(parse_gt_hex("12 06 00 12 08 99 09 10 21 32 43 FF", &raw, &rec, &err));
    EXPECT_TRUE(rec.valid && rec.digits == "999001122334" && rec.padding_octets == 1);

    // A filler in the middle is an error, and the message points at the framing.
    EXPECT_TRUE(!parse_gt_hex("12 06 00 12 08 99 F9 10 21 32 43", &raw, &rec, &err));
    EXPECT_TRUE(!rec.valid && has_text(err, "unexpected filler nibble"));

    // Only padding after the GT header: no address digits.
    EXPECT_TRUE(!parse_gt_hex("12 06 00 12 08 FF FF", &raw, &rec, &err));
    EXPECT_TRUE(!rec.issues.empty() && has_text(rec.issues[0], "padding"));

    // Direct decoder checks.
    const std::uint8_t odd_bytes[] = {0x99, 0x09, 0x10, 0x21, 0x32, 0xF3};
    BcdDecode odd;
    EXPECT_TRUE(decode_bcd_digits_detailed(odd_bytes, 6, &odd, &err));
    EXPECT_TRUE(odd.digits == "99900112233" && odd.filler_terminated && odd.padding_octets == 0);
    const std::uint8_t even_bytes[] = {0x99, 0x09, 0x10, 0x21, 0x32, 0x43};
    BcdDecode even;
    EXPECT_TRUE(decode_bcd_digits_detailed(even_bytes, 6, &even, &err));
    EXPECT_TRUE(even.digits == "999001122334" && !even.filler_terminated);
}

void test_v101_15_digit_boundary() {
    GtRecord rec;
    std::string err;
    HeaderOffsetConfig raw = make_cfg(0, false, FramingMode::Raw);

    // 15 digits: eight octets closed by a filler (ES 1, odd NAI). Valid.
    EXPECT_TRUE(parse_gt_hex("12 06 00 11 88 99 09 10 21 32 54 76 F8", &raw, &rec, &err));
    EXPECT_TRUE(rec.valid && rec.digits == "999001122345678" && rec.digits.size() == 15);

    // The same 15 digits followed by padding: padding is not digits, so still valid at 15.
    EXPECT_TRUE(parse_gt_hex("12 06 00 11 88 99 09 10 21 32 54 76 F8 FF", &raw, &rec, &err));
    EXPECT_TRUE(rec.valid && rec.digits.size() == 15 && rec.padding_octets == 1);

    // 16 digits: invalid, and the issue names the 15-digit maximum.
    EXPECT_TRUE(!parse_gt_hex("12 06 00 12 08 99 09 10 21 32 54 76 98", &raw, &rec, &err));
    EXPECT_TRUE(!rec.valid && rec.digits.size() == 16);
    EXPECT_TRUE(!rec.issues.empty() && has_text(rec.issues[0], "15-digit"));
}

void test_v101_duplicates_consistent() {
    const std::vector<GtInputLine> lines = {
        {1, "02 48 00 51 12 06 00 12 08 99 09 10 21 32 43"},   // GT X on 1025->2050
        {2, "02 08 E8 13 12 06 00 12 08 99 09 10 21 32 43"},   // GT X on 4000->2050 (not a reverse pair)
        {3, "02 48 00 51 12 06 00 12 08 99 09 00 11 21 22"},   // GT Y on 1025->2050
        {4, "02 48 00 51 12 06 00 12 08 99 09 10 21 32 4"},    // invalid: odd nibble count after the label
    };
    const std::vector<PrefixRule> no_rules;
    const InspectorReport report = build_report(lines, make_cfg(8, true, FramingMode::Legacy, true), no_rules,
                                                "dup test", "none");

    const InspectorStats& s = report.stats;
    EXPECT_TRUE(s.valid == 3 && s.invalid == 1);
    EXPECT_TRUE(s.unique_digits == 2);
    EXPECT_TRUE(s.duplicates == 1);
    EXPECT_TRUE(s.duplicate_groups == 1);
    EXPECT_TRUE(s.duplicate_rows == 2);
    EXPECT_TRUE(s.valid == s.unique_digits + s.duplicates);
    EXPECT_TRUE(s.duplicate_rows == s.duplicates + s.duplicate_groups);

    // Per-row status agrees with the counters.
    EXPECT_TRUE(report.records[0].dup_status == DupStatus::First);
    EXPECT_TRUE(report.records[1].dup_status == DupStatus::Repeat);
    EXPECT_TRUE(report.records[2].dup_status == DupStatus::Unique);
    EXPECT_TRUE(report.records[3].dup_status == DupStatus::NotApplicable);

    // Different routes are not a route loop, so no route finding exists, yet the rows are duplicates.
    EXPECT_TRUE(report.findings.empty());

    std::string json;
    EXPECT_TRUE(render_json(&report, &json));
    EXPECT_TRUE(has_text(json, "\"duplicate_rows\": 2"));
    EXPECT_TRUE(has_text(json, "\"dup_status\": \"first\""));
    EXPECT_TRUE(has_text(json, "\"dup_status\": \"repeat\""));
    EXPECT_TRUE(has_text(json, "\"version\": \"1.0.2\""));

    std::string md;
    EXPECT_TRUE(render_markdown_report(&report, nullptr, &md));
    EXPECT_TRUE(has_text(md, "| Rows in duplicate groups | 2 |"));
    EXPECT_TRUE(has_text(md, "| Duplicate hits (repeats) | 1 |"));
}

void test_identifier_masking_exports() {
    std::vector<GtInputLine> lines = {
        {1, "12 06 00 12 08 99 09 10 21 32 43"},
        {2, "12 06 00 12 08 99 09 10 21 32 43"},
    };
    std::vector<PrefixRule> rules = {{"999", "SYNTHETIC-ROUTE", "synthetic"}};
    InspectorReport report = build_report(lines, HeaderOffsetConfig{0, false, false, Mtp3Variant::Itu, false,
                                      FramingMode::Raw}, rules, "synthetic input", "synthetic table");
    EXPECT_TRUE(report.records.size() == 2 && report.records[0].digits == "999001122334");

    const std::string masked = mask_identifier_digits("999001122334");
    EXPECT_TRUE(masked == "999*******34");
    EXPECT_TRUE(masked.size() == 12);
    EXPECT_TRUE(mask_identifier_digits("12345") == "*****");

    // Default behavior remains backward compatible and unmasked.
    std::string json;
    EXPECT_TRUE(render_json(&report, &json));
    EXPECT_TRUE(has_text(json, "999001122334"));

    report.mask_identifiers = true;
    const std::string full = "999001122334";
    EXPECT_TRUE(render_json(&report, &json));
    EXPECT_TRUE(!has_text(json, full) && has_text(json, masked));
    EXPECT_TRUE(has_text(json, "\"identifiers_masked\": true"));

    std::string csv;
    EXPECT_TRUE(render_csv(&report, &csv));
    EXPECT_TRUE(!has_text(csv, full) && has_text(csv, masked));

    std::string table;
    EXPECT_TRUE(render_table(&report, false, &table));
    EXPECT_TRUE(!has_text(table, full) && has_text(table, masked));

    MermaidOptions options;
    options.style = MermaidStyle::Both;
    std::string markdown;
    EXPECT_TRUE(render_markdown_report(&report, &options, &markdown));
    EXPECT_TRUE(!has_text(markdown, full) && has_text(markdown, masked));
    EXPECT_TRUE(has_text(markdown, "Identifier masking | enabled"));

    std::string flow;
    EXPECT_TRUE(render_mermaid_diagram(&report, &options, &flow));
    EXPECT_TRUE(!has_text(flow, full));
    std::string sequence;
    EXPECT_TRUE(render_mermaid_sequence(&report, &options, &sequence));
    EXPECT_TRUE(!has_text(sequence, full));
}

void test_routing_audit_csv_and_longest_prefix() {
    std::string err;
    std::vector<RoutingAuditRule> rules;
    std::istringstream csv(
        "prefix,expected_dpc,ssn,action,notes\n"
        "999,10,6,allow,Synthetic base route\n"
        "999012,20,8,review,Synthetic more-specific route\n");
    EXPECT_TRUE(parse_routing_audit_csv(csv, &rules, &err));
    EXPECT_TRUE(rules.size() == 2);
    EXPECT_TRUE(rules[0].prefix == "999" && rules[1].prefix == "999012");

    InspectorReport report;
    GtRecord match;
    match.line_no = 1;
    match.valid = true;
    match.digits = "9990123456";
    match.mtp3.valid = true;
    match.mtp3.dpc = 20;
    match.has_ssn = true;
    match.ssn = 8;
    report.records.push_back(match);

    GtRecord mismatch;
    mismatch.line_no = 2;
    mismatch.valid = true;
    mismatch.digits = "9998123456";
    mismatch.mtp3.valid = true;
    mismatch.mtp3.dpc = 11;
    mismatch.has_ssn = true;
    mismatch.ssn = 6;
    report.records.push_back(mismatch);

    GtRecord no_entry;
    no_entry.line_no = 3;
    no_entry.valid = true;
    no_entry.digits = "4477001234";
    no_entry.mtp3.valid = true;
    no_entry.mtp3.dpc = 10;
    no_entry.has_ssn = true;
    no_entry.ssn = 6;
    report.records.push_back(no_entry);

    GtRecord insufficient;
    insufficient.line_no = 4;
    insufficient.valid = true;
    insufficient.digits = "9990456789";
    report.records.push_back(insufficient);

    apply_routing_audit(&report, rules);
    EXPECT_TRUE(report.routing_audit_findings.size() == 4);
    EXPECT_TRUE(report.routing_audit_stats.matches == 1);
    EXPECT_TRUE(report.routing_audit_stats.mismatches == 1);
    EXPECT_TRUE(report.routing_audit_stats.no_entry == 1);
    EXPECT_TRUE(report.routing_audit_stats.insufficient_data == 1);
    EXPECT_TRUE(report.routing_audit_findings[0].status == RoutingAuditStatus::Match);
    EXPECT_TRUE(report.routing_audit_findings[0].matched_prefix == "999012");
    EXPECT_TRUE(report.routing_audit_findings[1].status == RoutingAuditStatus::Mismatch);
    EXPECT_TRUE(report.routing_audit_findings[1].matched_prefix == "999");
    EXPECT_TRUE(report.routing_audit_findings[2].status == RoutingAuditStatus::NoEntry);
    EXPECT_TRUE(report.routing_audit_findings[3].status == RoutingAuditStatus::InsufficientData);

    std::string json;
    EXPECT_TRUE(render_json(&report, &json));
    EXPECT_TRUE(has_text(json, "\"status\": \"match\""));
    EXPECT_TRUE(has_text(json, "\"status\": \"no-entry\""));
    std::string csv_out;
    EXPECT_TRUE(render_csv(&report, &csv_out));
    EXPECT_TRUE(has_text(csv_out, "audit_status,audit_prefix"));
    EXPECT_TRUE(has_text(csv_out, "match,999012"));

    // Masking also protects long prefixes in audit findings and the raw hex dump in JSON.
    report.mask_identifiers = true;
    report.records[0].raw_hex = "AABBCC9990123456";  // Source hex is not part of any report export.
    report.routing_audit_findings[0].gt_digits = "9990123456";
    std::string masked_json;
    EXPECT_TRUE(render_json(&report, &masked_json));
    EXPECT_TRUE(!has_text(masked_json, "9990123456"));
    EXPECT_TRUE(has_text(masked_json, "999*****56"));
    EXPECT_TRUE(has_text(masked_json, "999*12"));
    EXPECT_TRUE(!has_text(masked_json, "AABBCC9990123456"));
    std::string masked_csv;
    EXPECT_TRUE(render_csv(&report, &masked_csv));
    EXPECT_TRUE(!has_text(masked_csv, "9990123456"));
    EXPECT_TRUE(has_text(masked_csv, "999*12"));
    std::string masked_md;
    EXPECT_TRUE(render_markdown_report(&report, nullptr, &masked_md));
    EXPECT_TRUE(!has_text(masked_md, "9990123456") && has_text(masked_md, "999*12"));

    std::istringstream bad_dpc("999,999999999999999999999999999999999,6,allow\n");
    EXPECT_TRUE(!parse_routing_audit_csv(bad_dpc, &rules, &err));
    std::istringstream duplicate_prefix("999,10,6,allow\n999,11,6,deny\n");
    EXPECT_TRUE(!parse_routing_audit_csv(duplicate_prefix, &rules, &err));
}

void test_v101_prefix_csv_matching() {
    std::string err;
    std::vector<PrefixRule> rules;

    // A leading '+' is accepted and ignored for matching.
    std::istringstream plus("+99900,ROUTE-PLUS,e164 style\n");
    EXPECT_TRUE(parse_prefix_csv(plus, &rules, &err) && rules.size() == 1 && rules[0].prefix == "99900");

    // The header row is recognised by its name, in any case.
    std::istringstream header("PREFIX,Target\n999,ALPHA\n");
    EXPECT_TRUE(parse_prefix_csv(header, &rules, &err) && rules.size() == 1 && rules[0].target == "ALPHA");

    // A bad first row is an error, not a silently skipped header.
    std::istringstream bad_first("99x,BRAVO\n999,ALPHA\n");
    EXPECT_TRUE(!parse_prefix_csv(bad_first, &rules, &err));
    EXPECT_TRUE(has_text(err, "must contain only decimal digits"));

    std::istringstream lone_plus("+,X\n");
    EXPECT_TRUE(!parse_prefix_csv(lone_plus, &rules, &err));

    // Matching on valid decoded GTs drives Matched and Unmatched; invalid records count in neither.
    std::istringstream table("+99900,ROUTE-PLUS\n999,ALPHA\n");
    EXPECT_TRUE(parse_prefix_csv(table, &rules, &err) && rules.size() == 2);
    const std::vector<GtInputLine> lines = {
        {1, "12 06 00 12 08 99 09 10 21 32 43"},   // 999001122334: longest match 99900 -> ROUTE-PLUS
        {2, "12 06 00 11 88 99 09 10 21 32 F3"},   // 99900112233: 99900 -> ROUTE-PLUS
        {3, "12 06 00 12 08 44 77 00 09 10 32"},   // 447700900123: no rule
        {4, "12 06 00 12 08 99 09 10 21 32 4"},    // invalid (odd nibble count)
    };
    const InspectorReport report = build_report(lines, make_cfg(0, false, FramingMode::Raw), rules, "prefix test", "table");
    EXPECT_TRUE(report.stats.valid == 3 && report.stats.invalid == 1);
    EXPECT_TRUE(report.stats.matched == 2 && report.stats.unmatched == 1);
    EXPECT_TRUE(report.stats.matched + report.stats.unmatched == report.stats.valid);
    EXPECT_TRUE(report.records[0].route_target == "ROUTE-PLUS" && report.records[0].matched_prefix == "99900");
    EXPECT_TRUE(!report.records[2].matched);
    EXPECT_TRUE(!report.records[3].matched && report.records[3].route_target.empty());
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
    test_v101_version_and_framing_names();
    test_v101_header_offset_zero();
    test_v101_nibble_offsets();
    test_v101_bcd_filler_and_padding();
    test_v101_15_digit_boundary();
    test_v101_duplicates_consistent();
    test_v101_prefix_csv_matching();
    test_identifier_masking_exports();
    test_routing_audit_csv_and_longest_prefix();

    std::cout << g_checks << " checks, " << g_failures << " failure(s)\n";
    return g_failures == 0 ? 0 : 1;
}
