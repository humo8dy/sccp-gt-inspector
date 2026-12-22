// gt_inspector.cpp
//
// Parsing layer of the GT inspector: hex handling, header offsets, MTP3 routing
// labels, BCD decoding, SCCP/GT address parsing, input readers and routing table
// lookups.
//
// Address layout assumed for each record (after the optional skipped header):
//   Address Indicator (1 octet)
//   Point Code (2 octets, little-endian)      only if AI bit 0 (PC indicator) is set
//   SSN (1 octet)                              only if AI bit 1 (SSN indicator) is set
//   GT header, depending on GTI (AI bits 2-5):
//     GTI 1: NAI octet (bit 8 odd/even, bits 7-1 nature of address)
//     GTI 2: Translation Type
//     GTI 3: Translation Type, NP/ES octet (high nibble NP, low nibble ES)
//     GTI 4: Translation Type, NP/ES octet, NAI octet
//   Address digits: BCD, first digit in the low nibble, filler 0xF in the final
//   high nibble when the digit count is odd.

#include "gt_inspector.hpp"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <fstream>
#include <istream>
#include <map>
#include <string>
#include <vector>

namespace gti {

namespace {

constexpr std::size_t kItuLabelBytes = 4;
constexpr std::size_t kAnsiLabelBytes = 7;

void set_err(std::string* err, const std::string& msg) {
    if (err != nullptr) {
        *err = msg;
    }
}

int hex_value(char c) {
    if (c >= '0' && c <= '9') {
        return c - '0';
    }
    if (c >= 'a' && c <= 'f') {
        return c - 'a' + 10;
    }
    if (c >= 'A' && c <= 'F') {
        return c - 'A' + 10;
    }
    return -1;
}

// Printable form of one character for error messages.
std::string describe_char(char c) {
    const unsigned char u = static_cast<unsigned char>(c);
    if (u >= 0x20 && u < 0x7F) {
        return std::string(1, c);
    }
    char buf[16];
    std::snprintf(buf, sizeof(buf), "\\x%02X", static_cast<unsigned>(u));
    return std::string(buf);
}

bool all_decimal_digits(const std::string& text) {
    if (text.empty()) {
        return false;
    }
    for (char c : text) {
        if (c < '0' || c > '9') {
            return false;
        }
    }
    return true;
}

// BCD nibble to address symbol. Values A-E use the TBCD convention: *, #, a, b, c.
char bcd_symbol(std::uint8_t nibble) {
    if (nibble <= 9) {
        return static_cast<char>('0' + nibble);
    }
    switch (nibble) {
        case 0x0A: return '*';
        case 0x0B: return '#';
        case 0x0C: return 'a';
        case 0x0D: return 'b';
        case 0x0E: return 'c';
        default: break;
    }
    return '?';
}

const char* parity_name(bool odd) {
    return odd ? "odd" : "even";
}

// RFC 4180 style CSV line split with quote and doubled-quote handling.
// Returns false when a quoted field is left open.
bool split_csv_line(const std::string& line, std::vector<std::string>* fields) {
    fields->clear();
    std::string current;
    bool in_quotes = false;
    for (std::size_t i = 0; i < line.size(); ++i) {
        const char c = line[i];
        if (in_quotes) {
            if (c == '"') {
                if (i + 1 < line.size() && line[i + 1] == '"') {
                    current.push_back('"');
                    ++i;
                } else {
                    in_quotes = false;
                }
            } else {
                current.push_back(c);
            }
        } else if (c == '"') {
            in_quotes = true;
        } else if (c == ',') {
            fields->push_back(trim_text(current));
            current.clear();
        } else {
            current.push_back(c);
        }
    }
    if (in_quotes) {
        return false;
    }
    fields->push_back(trim_text(current));
    return true;
}

}  // namespace

// ---------------------------------------------------------------------------
// Small public utilities
// ---------------------------------------------------------------------------

std::string trim_text(const std::string& text) {
    std::size_t begin = 0;
    while (begin < text.size() && std::isspace(static_cast<unsigned char>(text[begin])) != 0) {
        ++begin;
    }
    std::size_t end = text.size();
    while (end > begin && std::isspace(static_cast<unsigned char>(text[end - 1])) != 0) {
        --end;
    }
    return text.substr(begin, end - begin);
}

std::string join_strings(const std::vector<std::string>& parts, const std::string& sep) {
    std::string out;
    for (std::size_t i = 0; i < parts.size(); ++i) {
        if (i > 0) {
            out += sep;
        }
        out += parts[i];
    }
    return out;
}

std::string route_label(std::uint32_t opc, std::uint32_t dpc) {
    return std::to_string(opc) + "->" + std::to_string(dpc);
}

bool format_has_tt(GtFormat fmt) {
    return fmt == GtFormat::Format2 || fmt == GtFormat::Format3 || fmt == GtFormat::Format4;
}

bool format_has_np_es(GtFormat fmt) {
    return fmt == GtFormat::Format3 || fmt == GtFormat::Format4;
}

bool format_has_nai(GtFormat fmt) {
    return fmt == GtFormat::Format1 || fmt == GtFormat::Format4;
}

bool is_hex_digit(char c) {
    return hex_value(c) >= 0;
}

// ---------------------------------------------------------------------------
// Hex handling
// ---------------------------------------------------------------------------

bool normalize_hex(const std::string& input, std::string* out_hex, std::string* err_msg) {
    if (out_hex == nullptr) {
        set_err(err_msg, "internal error: null output buffer for hex normalization");
        return false;
    }
    std::string work = trim_text(input);
    std::size_t base = 0;
    if (work.size() >= 2 && work[0] == '0' && (work[1] == 'x' || work[1] == 'X')) {
        work.erase(0, 2);
        base = 2;
    }
    std::string cleaned;
    cleaned.reserve(work.size());
    for (std::size_t i = 0; i < work.size(); ++i) {
        const char c = work[i];
        if (std::isspace(static_cast<unsigned char>(c)) != 0 || c == ':' || c == '-') {
            continue;
        }
        if (!is_hex_digit(c)) {
            set_err(err_msg, "non-hex character '" + describe_char(c) + "' at input position " +
                                 std::to_string(i + base + 1));
            return false;
        }
        cleaned.push_back(static_cast<char>(std::toupper(static_cast<unsigned char>(c))));
    }
    if (cleaned.empty()) {
        set_err(err_msg, "empty hex input");
        return false;
    }
    *out_hex = cleaned;
    return true;
}

bool hex_to_bytes(const std::string& hex, std::vector<std::uint8_t>* out_bytes, std::string* err_msg) {
    if (out_bytes == nullptr) {
        set_err(err_msg, "internal error: null byte buffer");
        return false;
    }
    if (hex.size() % 2 != 0) {
        set_err(err_msg, "odd number of hex digits (" + std::to_string(hex.size()) + ")");
        return false;
    }
    out_bytes->clear();
    out_bytes->reserve(hex.size() / 2);
    for (std::size_t i = 0; i < hex.size(); i += 2) {
        const int hi = hex_value(hex[i]);
        const int lo = hex_value(hex[i + 1]);
        if (hi < 0 || lo < 0) {
            set_err(err_msg, "non-hex character near hex position " + std::to_string(i + 1));
            return false;
        }
        out_bytes->push_back(static_cast<std::uint8_t>((hi << 4) | lo));
    }
    return true;
}

std::string bytes_to_hex(const std::uint8_t* data, std::size_t len) {
    static const char kDigits[] = "0123456789ABCDEF";
    std::string out;
    if (data == nullptr) {
        return out;
    }
    out.reserve(len * 2);
    for (std::size_t i = 0; i < len; ++i) {
        out.push_back(kDigits[(data[i] >> 4) & 0x0F]);
        out.push_back(kDigits[data[i] & 0x0F]);
    }
    return out;
}

// ---------------------------------------------------------------------------
// Header offset and MTP3 routing label
// ---------------------------------------------------------------------------

bool resolve_header_offset(const HeaderOffsetConfig& cfg, std::size_t* out_bytes,
                           std::string* out_note, std::string* err_msg) {
    if (out_bytes == nullptr) {
        set_err(err_msg, "internal error: null offset output");
        return false;
    }
    const std::size_t nibbles = cfg.offset_nibbles;
    if (out_note != nullptr) {
        out_note->clear();
    }
    if (nibbles % 2 != 0) {
        if (cfg.strict) {
            set_err(err_msg, "nibble offset " + std::to_string(nibbles) +
                                 " is not byte aligned (rejected in strict mode)");
            return false;
        }
        *out_bytes = nibbles / 2;
        if (out_note != nullptr) {
            *out_note = "nibble offset " + std::to_string(nibbles) + " is not byte aligned; truncated to " +
                        std::to_string(*out_bytes) + " whole byte(s)";
        }
        return true;
    }
    *out_bytes = nibbles / 2;
    return true;
}

bool extract_mtp3_label(const std::uint8_t* data, std::size_t len, Mtp3Variant variant,
                        Mtp3Context* out_ctx) {
    if (out_ctx == nullptr) {
        return false;
    }
    *out_ctx = Mtp3Context{};
    const std::size_t need = (variant == Mtp3Variant::Itu) ? kItuLabelBytes : kAnsiLabelBytes;
    if (data == nullptr || len < need) {
        out_ctx->note = "skipped header of " + std::to_string(len) + " byte(s) is shorter than the " +
                        std::to_string(need) + "-byte " + variant_name(variant) + " routing label";
        return false;
    }
    if (variant == Mtp3Variant::Itu) {
        const std::uint32_t word = static_cast<std::uint32_t>(data[0]) |
                                   (static_cast<std::uint32_t>(data[1]) << 8) |
                                   (static_cast<std::uint32_t>(data[2]) << 16) |
                                   (static_cast<std::uint32_t>(data[3]) << 24);
        out_ctx->dpc = word & 0x3FFFu;
        out_ctx->opc = (word >> 14) & 0x3FFFu;
        out_ctx->sls = static_cast<std::uint8_t>((word >> 28) & 0x0Fu);
    } else {
        out_ctx->dpc = static_cast<std::uint32_t>(data[0]) |
                       (static_cast<std::uint32_t>(data[1]) << 8) |
                       (static_cast<std::uint32_t>(data[2]) << 16);
        out_ctx->opc = static_cast<std::uint32_t>(data[3]) |
                       (static_cast<std::uint32_t>(data[4]) << 8) |
                       (static_cast<std::uint32_t>(data[5]) << 16);
        out_ctx->sls = data[6];
    }
    out_ctx->valid = true;
    out_ctx->inferred = true;
    out_ctx->note = "inferred from header offset; SIO and full MSU framing not parsed";
    return true;
}

// ---------------------------------------------------------------------------
// BCD decoding
// ---------------------------------------------------------------------------

bool decode_bcd_digits(const std::uint8_t* data, std::size_t len, std::string* out_digits,
                       std::string* err_msg) {
    if (out_digits == nullptr) {
        set_err(err_msg, "internal error: null digit buffer");
        return false;
    }
    out_digits->clear();
    if (data == nullptr || len == 0) {
        set_err(err_msg, "no BCD address octets to decode");
        return false;
    }
    std::vector<std::uint8_t> nibbles;
    nibbles.reserve(len * 2);
    for (std::size_t i = 0; i < len; ++i) {
        nibbles.push_back(static_cast<std::uint8_t>(data[i] & 0x0F));         // first digit: low nibble
        nibbles.push_back(static_cast<std::uint8_t>((data[i] >> 4) & 0x0F));  // second digit: high nibble
    }
    if (nibbles.back() == 0x0F) {
        nibbles.pop_back();  // trailing filler marks an odd digit count
    }
    for (std::size_t i = 0; i < nibbles.size(); ++i) {
        if (nibbles[i] == 0x0F) {
            set_err(err_msg, "filler nibble found before the final address digit");
            return false;
        }
        out_digits->push_back(bcd_symbol(nibbles[i]));
    }
    return true;
}

// ---------------------------------------------------------------------------
// GT record parsing
// ---------------------------------------------------------------------------

bool parse_gt_hex(const std::string& raw_hex, const HeaderOffsetConfig* offset_cfg,
                  GtRecord* out_record, std::string* err_msg) {
    if (out_record == nullptr) {
        set_err(err_msg, "internal error: null record pointer");
        return false;
    }
    static const HeaderOffsetConfig kDefaultCfg{};
    const HeaderOffsetConfig& cfg = (offset_cfg != nullptr) ? *offset_cfg : kDefaultCfg;

    GtRecord& rec = *out_record;
    rec = GtRecord{};
    rec.raw_hex = trim_text(raw_hex);

    auto fail = [&rec, err_msg](const std::string& msg) -> bool {
        rec.valid = false;
        rec.issues.push_back(msg);
        set_err(err_msg, msg);
        return false;
    };

    std::string msg;
    std::string hex;
    if (!normalize_hex(raw_hex, &hex, &msg)) {
        return fail(msg);
    }
    rec.raw_hex = hex;

    std::size_t offset_bytes = 0;
    std::string offset_note;
    if (!resolve_header_offset(cfg, &offset_bytes, &offset_note, &msg)) {
        return fail(msg);
    }
    if (!offset_note.empty()) {
        rec.warnings.push_back(offset_note);
    }

    std::vector<std::uint8_t> bytes;
    if (!hex_to_bytes(hex, &bytes, &msg)) {
        return fail(msg);
    }
    if (bytes.size() < offset_bytes) {
        return fail("header offset of " + std::to_string(offset_bytes) + " byte(s) exceeds record length of " +
                    std::to_string(bytes.size()) + " byte(s)");
    }
    if (bytes.size() == offset_bytes) {
        return fail("header offset of " + std::to_string(offset_bytes) + " byte(s) leaves no bytes for the GT header");
    }

    rec.header_offset_bytes = offset_bytes;
    rec.skipped_header_hex = bytes_to_hex(bytes.data(), offset_bytes);
    if (cfg.extract_mtp3) {
        if (!extract_mtp3_label(bytes.data(), offset_bytes, cfg.mtp3_variant, &rec.mtp3)) {
            rec.warnings.push_back("MTP3 routing label not extracted: " + rec.mtp3.note);
        }
    }

    const std::uint8_t* sccp = bytes.data() + offset_bytes;
    const std::size_t sccp_len = bytes.size() - offset_bytes;
    std::size_t pos = 0;

    const std::uint8_t ai = sccp[pos++];
    rec.address_indicator = ai;
    rec.ai_parsed = true;
    rec.has_point_code = (ai & 0x01) != 0;
    rec.has_ssn = (ai & 0x02) != 0;
    rec.gti = static_cast<std::uint8_t>((ai >> 2) & 0x0F);
    rec.routed_on_ssn = (ai & 0x40) != 0;
    if ((ai & 0x80) != 0) {
        rec.warnings.push_back("national-use bit set in Address Indicator");
    }

    if (rec.has_point_code) {
        if (sccp_len - pos < 2) {
            return fail("truncated SCCP address: point code needs 2 octets");
        }
        rec.point_code = static_cast<std::uint16_t>(sccp[pos] | (sccp[pos + 1] << 8));
        pos += 2;
    }
    if (rec.has_ssn) {
        if (sccp_len - pos < 1) {
            return fail("truncated SCCP address: SSN octet missing");
        }
        rec.ssn = sccp[pos++];
    }

    switch (rec.gti) {
        case 1: rec.format = GtFormat::Format1; break;
        case 2: rec.format = GtFormat::Format2; break;
        case 3: rec.format = GtFormat::Format3; break;
        case 4: rec.format = GtFormat::Format4; break;
        default:
            return fail("unsupported GTI " + std::to_string(rec.gti) + " (no global title or reserved value)");
    }

    const bool has_tt = format_has_tt(rec.format);
    const bool has_np_es = format_has_np_es(rec.format);
    const bool has_nai = format_has_nai(rec.format);
    const std::size_t header_octets = (has_tt ? 1u : 0u) + (has_np_es ? 1u : 0u) + (has_nai ? 1u : 0u);
    if (sccp_len - pos < header_octets) {
        return fail("truncated GT header: format " + std::string(format_name(rec.format)) + " needs " +
                    std::to_string(header_octets) + " octet(s), " + std::to_string(sccp_len - pos) + " available");
    }
    if (has_tt) {
        rec.translation_type = sccp[pos++];
    }
    if (has_np_es) {
        const std::uint8_t octet = sccp[pos++];
        rec.numbering_plan = static_cast<std::uint8_t>(octet >> 4);
        rec.encoding_scheme = static_cast<std::uint8_t>(octet & 0x0F);
    }
    if (has_nai) {
        const std::uint8_t octet = sccp[pos++];
        rec.odd_flag = (octet & 0x80) != 0;
        // Nature of address occupies bits 7..1 of the octet, so the value is shifted down by one.
        rec.nature_of_address = static_cast<std::uint8_t>((octet & 0x7F) >> 1);
    }
    rec.gt_header_parsed = true;

    const std::size_t digit_octets = sccp_len - pos;
    if (digit_octets == 0) {
        return fail("no address digits follow the GT header");
    }
    std::string digits;
    if (!decode_bcd_digits(sccp + pos, digit_octets, &digits, &msg)) {
        return fail(msg);
    }
    rec.digits = digits;
    rec.digits_odd = (digits.size() % 2) == 1;

    const bool actual_odd = rec.digits_odd;
    if (has_nai && rec.odd_flag != actual_odd) {
        rec.issues.push_back(std::string("NAI odd/even indicator says ") + parity_name(rec.odd_flag) +
                             " but " + std::to_string(digits.size()) + " digit(s) were decoded");
    }
    if (has_np_es) {
        if (rec.encoding_scheme == 1 || rec.encoding_scheme == 2) {
            const bool es_odd = (rec.encoding_scheme == 1);
            if (es_odd != actual_odd) {
                rec.issues.push_back(std::string("encoding scheme says ") + parity_name(es_odd) + " but " +
                                     std::to_string(digits.size()) + " digit(s) were decoded");
            }
        } else {
            rec.warnings.push_back("encoding scheme " + std::to_string(rec.encoding_scheme) +
                                   " is not BCD odd/even; parity not checked");
        }
    }
    if (digits.size() > kMaxGtDigits) {
        rec.issues.push_back("digit count " + std::to_string(digits.size()) + " exceeds the 15-digit maximum");
    }
    if (std::any_of(digits.begin(), digits.end(), [](char c) { return c < '0' || c > '9'; })) {
        rec.warnings.push_back("non-decimal symbols present in digits (A-E map to *, #, a, b, c)");
    }

    rec.valid = rec.issues.empty();
    if (!rec.valid) {
        set_err(err_msg, join_strings(rec.issues, "; "));
        return false;
    }
    return true;
}

// ---------------------------------------------------------------------------
// Input readers
// ---------------------------------------------------------------------------

bool read_gt_stream(std::istream& in, std::vector<GtInputLine>* out_lines, std::string* err_msg) {
    if (out_lines == nullptr) {
        set_err(err_msg, "internal error: null line buffer");
        return false;
    }
    out_lines->clear();
    std::string line;
    std::size_t line_no = 0;
    while (std::getline(in, line)) {
        ++line_no;
        const std::size_t hash = line.find('#');
        if (hash != std::string::npos) {
            line.erase(hash);
        }
        const std::string text = trim_text(line);
        if (text.empty()) {
            continue;
        }
        GtInputLine entry;
        entry.line_no = line_no;
        entry.text = text;
        out_lines->push_back(entry);
    }
    if (in.bad()) {
        set_err(err_msg, "I/O error while reading GT input");
        return false;
    }
    return true;
}

bool read_gt_file(const std::string& path, std::vector<GtInputLine>* out_lines, std::string* err_msg) {
    std::ifstream file(path);
    if (!file.is_open()) {
        set_err(err_msg, "cannot open GT input file: " + path);
        return false;
    }
    return read_gt_stream(file, out_lines, err_msg);
}

bool parse_prefix_csv(std::istream& in, std::vector<PrefixRule>* out_rules, std::string* err_msg) {
    if (out_rules == nullptr) {
        set_err(err_msg, "internal error: null rule buffer");
        return false;
    }
    out_rules->clear();
    std::map<std::string, std::size_t> seen;
    std::string line;
    std::size_t line_no = 0;
    bool first_row = true;
    std::vector<std::string> fields;
    while (std::getline(in, line)) {
        ++line_no;
        const std::string text = trim_text(line);
        if (text.empty() || text[0] == '#') {
            continue;
        }
        const std::string where = "line " + std::to_string(line_no) + ": ";
        if (!split_csv_line(text, &fields)) {
            set_err(err_msg, where + "unterminated quoted field");
            return false;
        }
        const std::string& prefix = fields[0];
        if (!all_decimal_digits(prefix)) {
            if (first_row) {
                first_row = false;  // optional header row such as "prefix,target,note"
                continue;
            }
            set_err(err_msg, where + "prefix must contain only decimal digits");
            return false;
        }
        first_row = false;
        if (prefix.size() > kMaxGtDigits) {
            set_err(err_msg, where + "prefix longer than 15 digits");
            return false;
        }
        if (fields.size() < 2 || fields[1].empty()) {
            set_err(err_msg, where + "expected prefix,target[,note] with a non-empty target");
            return false;
        }
        const auto previous = seen.find(prefix);
        if (previous != seen.end()) {
            set_err(err_msg, where + "duplicate prefix " + prefix + " (first seen on line " +
                                 std::to_string(previous->second) + ")");
            return false;
        }
        seen.emplace(prefix, line_no);

        PrefixRule rule;
        rule.prefix = prefix;
        rule.target = fields[1];
        rule.note = (fields.size() > 2) ? fields[2] : std::string();
        out_rules->push_back(rule);
    }
    if (in.bad()) {
        set_err(err_msg, "I/O error while reading prefix table");
        return false;
    }
    return true;
}

bool load_prefix_file(const std::string& path, std::vector<PrefixRule>* out_rules, std::string* err_msg) {
    std::ifstream file(path);
    if (!file.is_open()) {
        set_err(err_msg, "cannot open prefix table: " + path);
        return false;
    }
    return parse_prefix_csv(file, out_rules, err_msg);
}

// ---------------------------------------------------------------------------
// Longest-prefix routing lookup
// ---------------------------------------------------------------------------

bool match_longest_prefix(const std::vector<PrefixRule>& rules, const std::string& digits,
                          const PrefixRule** out_rule) {
    if (digits.empty() || rules.empty()) {
        return false;
    }
    const PrefixRule* best = nullptr;
    for (const PrefixRule& rule : rules) {
        if (rule.prefix.empty() || rule.prefix.size() > digits.size()) {
            continue;
        }
        if (digits.compare(0, rule.prefix.size(), rule.prefix) != 0) {
            continue;
        }
        if (best == nullptr || rule.prefix.size() > best->prefix.size()) {
            best = &rule;
        }
    }
    if (best == nullptr) {
        return false;
    }
    if (out_rule != nullptr) {
        *out_rule = best;
    }
    return true;
}

}  // namespace gti
