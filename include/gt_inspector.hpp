// gt_inspector.hpp
//
// Public interface of the SCCP Global Title (GT) inspector library, version 1.0.2.
//
// The library decodes SCCP called-party addresses from sanitized hex dumps. It applies
// a framing mode (how the line starts: raw SCCP, an MTP3 routing label, or detection),
// decodes BCD address digits, validates the GT, matches the digits against a
// longest-prefix routing table, classifies duplicates, and renders reports.
//
// Framing problems and GT problems are kept apart: framing_issues and framing_notes
// describe how a line was framed; issues describe the SCCP/GT content. Only the two
// issue lists make a record invalid, and framing_notes never do.
//
// All sample data shipped with this project is synthetic. Never feed live network
// captures that contain subscriber or operator information.

#ifndef SCCP_GT_INSPECTOR_HPP
#define SCCP_GT_INSPECTOR_HPP

#include <cstddef>
#include <cstdint>
#include <iosfwd>
#include <string>
#include <vector>

namespace gti {

constexpr const char* kToolName = "sccp-gt-inspector";
constexpr const char* kToolVersion = "1.0.2";

// GT formats per ITU-T Q.713, selected by the Global Title Indicator (GTI).
enum class GtFormat : std::uint8_t {
    Unknown = 0,
    Format1 = 1,  // GTI 1: nature of address indicator only
    Format2 = 2,  // GTI 2: translation type only
    Format3 = 3,  // GTI 3: translation type, numbering plan, encoding scheme
    Format4 = 4   // GTI 4: translation type, numbering plan, encoding scheme, nature of address
};

enum class OutputFormat : std::uint8_t { Table, Json, Csv, Markdown };

enum class Mtp3Variant : std::uint8_t { Itu, Ansi };

enum class MermaidStyle : std::uint8_t { Flow, Sequence, Both };

// How each input line is framed before the SCCP address starts.
enum class FramingMode : std::uint8_t {
    Legacy = 0,  // explicit header offset; the MTP3 label is read from the skipped header when extract_mtp3 is set
    Raw,         // the line is an SCCP address after the offset; no routing label is read
    Mtp3Itu,     // a 4-byte ITU routing label follows the offset, then the SCCP address
    Mtp3Ansi,    // a 7-byte ANSI routing label follows the offset, then the SCCP address
    Auto         // raw first; if that does not decode and an ITU label followed by an SCCP address does, use that
};

// Duplicate classification by decoded GT digits. Only valid records are compared.
enum class DupStatus : std::uint8_t {
    NotApplicable = 0,  // invalid record: not compared
    Unique,             // the only valid record with these digits
    First,              // first valid record with digits that occur again later
    Repeat              // a later valid record with digits already seen (a duplicate hit)
};

constexpr std::size_t kDefaultMermaidMaxNodes = 25;
constexpr std::size_t kMaxGtDigits = 15;  // E.164 maximum, counted on decoded digits (filler excluded)

// MTP3 routing label contents. Always flagged as inferred: the label is read from the
// framing bytes and the SIO and full MSU framing are not parsed.
struct Mtp3Context {
    bool valid = false;
    std::uint32_t opc = 0;
    std::uint32_t dpc = 0;
    std::uint8_t sls = 0;
    bool inferred = true;
    std::string note;
};

struct HeaderOffsetConfig {
    std::size_t offset_nibbles = 0;   // skip before the framing, in nibbles (bytes * 2 for byte units)
    bool nibble_unit = false;         // true when the request was given in nibbles
    bool extract_mtp3 = false;        // Legacy framing only: read the label from the skipped header
    Mtp3Variant mtp3_variant = Mtp3Variant::Itu;
    bool strict = false;              // reject odd nibble offsets instead of skipping exactly N nibbles
    FramingMode framing = FramingMode::Legacy;
};

struct PrefixRule {
    std::string prefix;   // decimal digits (a leading '+' is accepted and ignored)
    std::string target;   // route name
    std::string note;
};

struct GtInputLine {
    std::size_t line_no = 0;
    std::string text;
};

struct GtRecord {
    std::size_t line_no = 0;
    std::string raw_hex;                     // normalized uppercase hex, no separators
    std::size_t header_offset_nibbles = 0;   // exact nibbles skipped before the framing
    std::size_t header_offset_bytes = 0;     // whole bytes in that skip (nibbles / 2)
    std::string skipped_header_hex;          // the skipped nibbles as written (may have odd length)
    std::string framing_used;                // "legacy", "raw", "mtp3-itu", "mtp3-ansi"; with " (auto)" when detected
    Mtp3Context mtp3;

    bool ai_parsed = false;
    bool gt_header_parsed = false;
    std::uint8_t address_indicator = 0;
    std::uint8_t gti = 0;
    GtFormat format = GtFormat::Unknown;
    bool has_point_code = false;
    std::uint16_t point_code = 0;
    bool has_ssn = false;
    std::uint8_t ssn = 0;
    bool routed_on_ssn = false;

    std::uint8_t translation_type = 0;
    std::uint8_t numbering_plan = 0;
    std::uint8_t encoding_scheme = 0;
    std::uint8_t nature_of_address = 0;
    bool odd_flag = false;                   // NAI octet bit 8 (formats 1 and 4)

    std::string digits;                      // decoded GT digits, filler nibble excluded
    bool digits_odd = false;
    std::size_t padding_octets = 0;          // trailing 0xFF octets ignored as padding

    bool valid = false;
    DupStatus dup_status = DupStatus::NotApplicable;

    std::vector<std::string> framing_issues; // the chosen framing cannot be applied; makes the record invalid
    std::vector<std::string> framing_notes;  // information about the framing; never makes a record invalid
    std::vector<std::string> issues;         // SCCP / GT validation problems; makes the record invalid
    std::vector<std::string> warnings;       // non-fatal GT observations

    bool matched = false;
    std::string matched_prefix;
    std::string route_target;
};

// Invariants (valid records only):
//   valid        == unique_digits + duplicates
//   duplicate_rows == duplicates + duplicate_groups
struct InspectorStats {
    std::size_t total = 0;
    std::size_t valid = 0;
    std::size_t invalid = 0;
    std::size_t matched = 0;
    std::size_t unmatched = 0;
    std::size_t unique_digits = 0;     // distinct GT digit strings among valid records
    std::size_t duplicates = 0;        // duplicate hits: valid records repeating digits already seen
    std::size_t duplicate_groups = 0;  // distinct digit strings that occur more than once
    std::size_t duplicate_rows = 0;    // valid records whose digits occur more than once (first + repeats)
    double mean_digit_len = 0.0;
    std::size_t min_digit_len = 0;
    std::size_t max_digit_len = 0;
};

struct DuplicateFinding {
    std::string gt_digits;
    std::string route_pair;              // "OPC->DPC", or "OPC->DPC / DPC->OPC" for a ping-pong pair
    std::size_t occurrences = 0;
    bool ping_pong = false;
    std::vector<std::size_t> record_indices;   // indices into InspectorReport::records
    std::string detail;
};


enum class RoutingAuditStatus : std::uint8_t { Match, Mismatch, NoEntry, InsufficientData };

struct RoutingAuditRule {
    std::string prefix;
    std::uint32_t expected_dpc = 0;
    std::uint8_t expected_ssn = 0;
    std::string action;
    std::string notes;
};

struct RoutingAuditFinding {
    std::size_t line_no = 0;
    std::string gt_digits;
    std::string matched_prefix;
    std::string action;
    std::string notes;
    RoutingAuditStatus status = RoutingAuditStatus::NoEntry;
    std::uint32_t expected_dpc = 0;
    std::uint8_t expected_ssn = 0;
    bool has_observed_dpc = false;
    std::uint32_t observed_dpc = 0;
    bool has_observed_ssn = false;
    std::uint8_t observed_ssn = 0;
    std::string detail;
};

struct RoutingAuditStats {
    std::size_t matches = 0;
    std::size_t mismatches = 0;
    std::size_t no_entry = 0;
    std::size_t insufficient_data = 0;
};

struct InspectorReport {
    std::string input_label;
    std::string prefix_label;
    HeaderOffsetConfig offset_cfg;
    std::size_t resolved_offset_nibbles = 0;
    std::string offset_note;
    std::vector<GtRecord> records;
    std::vector<DuplicateFinding> findings;   // route-level detail; every record here is a duplicate row
    InspectorStats stats;
    bool mask_identifiers = false;  // redact decoded GT digits in every rendered view/export
    RoutingAuditStats routing_audit_stats;
    std::vector<RoutingAuditFinding> routing_audit_findings;
};

struct MermaidOptions {
    MermaidStyle style = MermaidStyle::Flow;
    std::size_t max_nodes = kDefaultMermaidMaxNodes;
};

// ---------------------------------------------------------------------------
// Hex and byte helpers (gt_inspector.cpp)
// ---------------------------------------------------------------------------

bool is_hex_digit(char c);
bool normalize_hex(const std::string& input, std::string* out_hex, std::string* err_msg);
bool hex_to_bytes(const std::string& hex, std::vector<std::uint8_t>* out_bytes, std::string* err_msg);
std::string bytes_to_hex(const std::uint8_t* data, std::size_t len);

// ---------------------------------------------------------------------------
// Framing, header offset, MTP3, SCCP and GT parsing (gt_inspector.cpp)
// ---------------------------------------------------------------------------

// Resolves the offset to exact nibbles. Odd offsets are allowed (they skip exactly N
// nibbles) unless strict is set, in which case they are rejected.
bool resolve_header_offset(const HeaderOffsetConfig& cfg, std::size_t* out_nibbles,
                           std::string* out_note, std::string* err_msg);
bool extract_mtp3_label(const std::uint8_t* data, std::size_t len, Mtp3Variant variant,
                        Mtp3Context* out_ctx);

// BCD digit decoding. Trailing 0xFF octets are padding and are counted, not decoded.
// A single filler nibble F is allowed only as the final nibble; any other F is an error.
struct BcdDecode {
    std::string digits;
    std::size_t padding_octets = 0;
    bool filler_terminated = false;    // an odd digit count ended with a filler nibble
};
bool decode_bcd_digits_detailed(const std::uint8_t* data, std::size_t len, BcdDecode* out, std::string* err_msg);
bool decode_bcd_digits(const std::uint8_t* data, std::size_t len, std::string* out_digits,
                       std::string* err_msg);

bool parse_gt_hex(const std::string& raw_hex, const HeaderOffsetConfig* offset_cfg,
                  GtRecord* out_record, std::string* err_msg);

bool format_has_tt(GtFormat fmt);
bool format_has_np_es(GtFormat fmt);
bool format_has_nai(GtFormat fmt);

// Framing names used by the CLI, the GUIs and the reports.
const char* framing_name(FramingMode mode);
bool parse_framing_name(const std::string& text, FramingMode* out);

// ---------------------------------------------------------------------------
// Input readers and routing table (gt_inspector.cpp)
// ---------------------------------------------------------------------------

bool read_gt_stream(std::istream& in, std::vector<GtInputLine>* out_lines, std::string* err_msg);
bool read_gt_file(const std::string& path, std::vector<GtInputLine>* out_lines, std::string* err_msg);
bool parse_prefix_csv(std::istream& in, std::vector<PrefixRule>* out_rules, std::string* err_msg);
bool load_prefix_file(const std::string& path, std::vector<PrefixRule>* out_rules, std::string* err_msg);
bool parse_routing_audit_csv(std::istream& in, std::vector<RoutingAuditRule>* out_rules, std::string* err_msg);
bool load_routing_audit_file(const std::string& path, std::vector<RoutingAuditRule>* out_rules, std::string* err_msg);
bool match_longest_prefix(const std::vector<PrefixRule>& rules, const std::string& digits,
                          const PrefixRule** out_rule);

// ---------------------------------------------------------------------------
// Analysis (gt_analysis.cpp)
// ---------------------------------------------------------------------------

// Sets dup_status on every record: valid records are grouped by decoded digits.
void assign_duplicate_status(std::vector<GtRecord>* records);
const char* dup_status_name(DupStatus status);
const char* routing_audit_status_name(RoutingAuditStatus status);
void apply_routing_audit(InspectorReport* report, const std::vector<RoutingAuditRule>& rules);

InspectorStats compute_stats(const std::vector<GtRecord>& records);
std::vector<DuplicateFinding> detect_duplicates(const std::vector<GtRecord>& records);
InspectorReport build_report(const std::vector<GtInputLine>& lines, const HeaderOffsetConfig& cfg,
                             const std::vector<PrefixRule>& rules, const std::string& input_label,
                             const std::string& prefix_label);

// ---------------------------------------------------------------------------
// Rendering (gt_export.cpp)
// ---------------------------------------------------------------------------

std::string sanitize_mermaid_label(const std::string& text, std::size_t max_len);
bool render_mermaid_diagram(const InspectorReport* report, const MermaidOptions* opts,
                            std::string* out_mermaid);
bool render_mermaid_sequence(const InspectorReport* report, const MermaidOptions* opts,
                             std::string* out_mermaid);
bool render_markdown_report(const InspectorReport* report, const MermaidOptions* mermaid_opts,
                            std::string* out_md);
bool render_table(const InspectorReport* report, bool color, std::string* out);
bool render_json(const InspectorReport* report, std::string* out);
bool render_csv(const InspectorReport* report, std::string* out);
bool render_export(const InspectorReport* report, OutputFormat fmt,
                   const MermaidOptions* mermaid_opts, bool color, std::string* out,
                   std::string* err_msg);

// Quoted and escaped JSON string literal; used by the optional GUI to build responses.
std::string json_string_literal(const std::string& text);

// ---------------------------------------------------------------------------
// Small utilities and names
// ---------------------------------------------------------------------------

std::string trim_text(const std::string& text);
std::string join_strings(const std::vector<std::string>& parts, const std::string& sep);
std::string route_label(std::uint32_t opc, std::uint32_t dpc);
// Masks an identifier while preserving its length (first 3 and last 2 digits for long values).
std::string mask_identifier_digits(const std::string& digits);
const char* format_name(GtFormat fmt);
const char* variant_name(Mtp3Variant variant);
const char* output_format_name(OutputFormat fmt);
const char* mermaid_style_name(MermaidStyle style);

}  // namespace gti

#endif  // SCCP_GT_INSPECTOR_HPP
