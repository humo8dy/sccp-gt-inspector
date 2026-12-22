// gt_inspector.hpp
//
// Public interface of the SCCP Global Title (GT) inspector library.
//
// The library decodes SCCP called/calling party addresses from sanitized hex
// dumps, optionally skips a leading header (for example an MTP3 routing label),
// decodes BCD address digits, matches them against a longest-prefix routing
// table, detects duplicate and loop patterns, and renders deterministic reports
// (table, JSON, CSV, Markdown with embedded Mermaid diagrams).
//
// All sample data shipped with this project is synthetic. Never feed live
// network captures that contain subscriber or operator information.

#ifndef SCCP_GT_INSPECTOR_HPP
#define SCCP_GT_INSPECTOR_HPP

#include <cstddef>
#include <cstdint>
#include <iosfwd>
#include <string>
#include <vector>

namespace gti {

// ---------------------------------------------------------------------------
// Enumerations
// ---------------------------------------------------------------------------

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

// ---------------------------------------------------------------------------
// Constants
// ---------------------------------------------------------------------------

constexpr std::size_t kDefaultMermaidMaxNodes = 25;
constexpr std::size_t kMaxGtDigits = 15;  // E.164 / GT address maximum

// ---------------------------------------------------------------------------
// Data structures
// ---------------------------------------------------------------------------

// MTP3 routing label contents. Always flagged as inferred: the label is taken
// from the skipped header bytes and the SIO and full MSU framing are not parsed.
struct Mtp3Context {
    bool valid = false;
    std::uint32_t opc = 0;
    std::uint32_t dpc = 0;
    std::uint8_t sls = 0;
    bool inferred = true;
    std::string note;
};

struct HeaderOffsetConfig {
    std::size_t offset_nibbles = 0;   // requested skip, in nibbles (bytes * 2 for --offset-bytes)
    bool nibble_unit = false;         // true when the request came from --offset-nibbles
    bool extract_mtp3 = false;
    Mtp3Variant mtp3_variant = Mtp3Variant::Itu;
    bool strict = false;
};

struct PrefixRule {
    std::string prefix;   // decimal digits
    std::string target;   // route name
    std::string note;
};

struct GtInputLine {
    std::size_t line_no = 0;
    std::string text;
};

struct GtRecord {
    std::size_t line_no = 0;
    std::string raw_hex;                 // normalized uppercase hex, no separators
    std::size_t header_offset_bytes = 0;
    std::string skipped_header_hex;
    Mtp3Context mtp3;

    bool ai_parsed = false;              // Address Indicator decoded (fields below are meaningful)
    bool gt_header_parsed = false;       // TT, NP/ES, and NAI decoded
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
    bool odd_flag = false;               // NAI octet bit 8 (formats 1 and 4)

    std::string digits;
    bool digits_odd = false;

    bool valid = false;
    std::vector<std::string> issues;     // reasons the record is invalid
    std::vector<std::string> warnings;   // informational notes

    bool matched = false;
    std::string matched_prefix;
    std::string route_target;
};

struct InspectorStats {
    std::size_t total = 0;
    std::size_t valid = 0;
    std::size_t invalid = 0;
    std::size_t matched = 0;
    std::size_t unmatched = 0;
    std::size_t unique_digits = 0;
    std::size_t duplicates = 0;          // valid records repeating an earlier GT digit string
    double mean_digit_len = 0.0;
    std::size_t min_digit_len = 0;
    std::size_t max_digit_len = 0;
};

struct DuplicateFinding {
    std::string gt_digits;
    std::string route_pair;              // "OPC->DPC", or "OPC->DPC / DPC->OPC" for ping-pong
    std::size_t occurrences = 0;
    bool ping_pong = false;
    std::vector<std::size_t> record_indices;   // indices into InspectorReport::records
    std::string detail;
};

struct InspectorReport {
    std::string input_label;
    std::string prefix_label;
    HeaderOffsetConfig offset_cfg;
    std::size_t resolved_offset_bytes = 0;
    std::string offset_note;
    std::vector<GtRecord> records;
    std::vector<DuplicateFinding> findings;
    InspectorStats stats;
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
// Header offset, MTP3 and SCCP/GT parsing (gt_inspector.cpp)
// ---------------------------------------------------------------------------

bool resolve_header_offset(const HeaderOffsetConfig& cfg, std::size_t* out_bytes,
                           std::string* out_note, std::string* err_msg);
bool extract_mtp3_label(const std::uint8_t* data, std::size_t len, Mtp3Variant variant,
                        Mtp3Context* out_ctx);
bool decode_bcd_digits(const std::uint8_t* data, std::size_t len, std::string* out_digits,
                       std::string* err_msg);
bool parse_gt_hex(const std::string& raw_hex, const HeaderOffsetConfig* offset_cfg,
                  GtRecord* out_record, std::string* err_msg);

bool format_has_tt(GtFormat fmt);
bool format_has_np_es(GtFormat fmt);
bool format_has_nai(GtFormat fmt);

// ---------------------------------------------------------------------------
// Input readers and routing table (gt_inspector.cpp)
// ---------------------------------------------------------------------------

bool read_gt_stream(std::istream& in, std::vector<GtInputLine>* out_lines, std::string* err_msg);
bool read_gt_file(const std::string& path, std::vector<GtInputLine>* out_lines, std::string* err_msg);
bool parse_prefix_csv(std::istream& in, std::vector<PrefixRule>* out_rules, std::string* err_msg);
bool load_prefix_file(const std::string& path, std::vector<PrefixRule>* out_rules, std::string* err_msg);
bool match_longest_prefix(const std::vector<PrefixRule>& rules, const std::string& digits,
                          const PrefixRule** out_rule);

// ---------------------------------------------------------------------------
// Analysis (gt_analysis.cpp)
// ---------------------------------------------------------------------------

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

// ---------------------------------------------------------------------------
// Small utilities and names
// ---------------------------------------------------------------------------

std::string trim_text(const std::string& text);
std::string join_strings(const std::vector<std::string>& parts, const std::string& sep);
// Quoted and escaped JSON string literal; used by the optional GUI to build responses.
std::string json_string_literal(const std::string& text);
std::string route_label(std::uint32_t opc, std::uint32_t dpc);
const char* format_name(GtFormat fmt);
const char* variant_name(Mtp3Variant variant);
const char* output_format_name(OutputFormat fmt);
const char* mermaid_style_name(MermaidStyle style);

}  // namespace gti

#endif  // SCCP_GT_INSPECTOR_HPP
