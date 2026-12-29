// gt_inspector.cpp
//
// Parsing layer of the GT inspector (version 1.0.2).
//
// Framing is applied to the hex string in nibbles before any byte conversion, so an
// offset skips exactly the nibbles requested and the SCCP address always starts on a
// whole-octet boundary. The SCCP address layout after the framing is:
//   Address Indicator (1 octet)
//   Point Code (2 octets, little-endian)      only if AI bit 0 (PC indicator) is set
//   SSN (1 octet)                              only if AI bit 1 (SSN indicator) is set
//   GT header, depending on GTI (AI bits 2-5):
//     GTI 1: NAI octet (bit 8 odd/even, bits 7-1 nature of address)
//     GTI 2: Translation Type
//     GTI 3: Translation Type, NP/ES octet (high nibble NP, low nibble ES)
//     GTI 4: Translation Type, NP/ES octet, NAI octet
//   Address digits: BCD, first digit in the low nibble. A single filler nibble F may
//   end an odd digit count; trailing 0xFF octets are padding and are not decoded.

#include "gt_inspector.hpp"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <fstream>
#include <istream>
#include <map>
#include <limits>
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

// "N byte(s)" for whole octets, "N nibble(s)" otherwise.
std::string span_text(std::size_t nibbles) {
    if (nibbles % 2 == 0) {
        return std::to_string(nibbles / 2) + " byte(s)";
    }
    return std::to_string(nibbles) + " nibble(s)";
}

const char* framing_label(FramingMode mode) {
    switch (mode) {
        case FramingMode::Legacy: return "legacy";
        case FramingMode::Raw: return "raw";
        case FramingMode::Mtp3Itu: return "mtp3-itu";
        case FramingMode::Mtp3Ansi: return "mtp3-ansi";
        case FramingMode::Auto: return "auto";
    }
    return "legacy";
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

// Decodes the SCCP address at the start of `sccp`. GT-level problems go to rec->issues;
// the caller has already applied the framing.
void decode_sccp_address(const std::vector<std::uint8_t>& sccp, GtRecord* rec) {
    const std::size_t len = sccp.size();
    if (len == 0) {
        rec->issues.push_back("no SCCP address octets after the framing");
        return;
    }

    std::size_t pos = 0;
    const std::uint8_t ai = sccp[pos++];
    rec->address_indicator = ai;
    rec->ai_parsed = true;
    rec->has_point_code = (ai & 0x01) != 0;
    rec->has_ssn = (ai & 0x02) != 0;
    rec->gti = static_cast<std::uint8_t>((ai >> 2) & 0x0F);
    rec->routed_on_ssn = (ai & 0x40) != 0;
    if ((ai & 0x80) != 0) {
        rec->warnings.push_back("national-use bit set in Address Indicator");
    }

    if (rec->has_point_code) {
        if (len - pos < 2) {
            rec->issues.push_back("truncated SCCP address: point code needs 2 octets");
            return;
        }
        rec->point_code = static_cast<std::uint16_t>(sccp[pos] | (sccp[pos + 1] << 8));
        pos += 2;
    }
    if (rec->has_ssn) {
        if (len - pos < 1) {
            rec->issues.push_back("truncated SCCP address: SSN octet missing");
            return;
        }
        rec->ssn = sccp[pos++];
    }

    switch (rec->gti) {
        case 1: rec->format = GtFormat::Format1; break;
        case 2: rec->format = GtFormat::Format2; break;
        case 3: rec->format = GtFormat::Format3; break;
        case 4: rec->format = GtFormat::Format4; break;
        default:
            rec->issues.push_back("unsupported GTI " + std::to_string(rec->gti) +
                                  " (no global title or reserved value)");
            return;
    }

    const bool has_tt = format_has_tt(rec->format);
    const bool has_np_es = format_has_np_es(rec->format);
    const bool has_nai = format_has_nai(rec->format);
    const std::size_t header_octets = (has_tt ? 1u : 0u) + (has_np_es ? 1u : 0u) + (has_nai ? 1u : 0u);
    if (len - pos < header_octets) {
        rec->issues.push_back("truncated GT header: format " + std::string(format_name(rec->format)) +
                              " needs " + std::to_string(header_octets) + " octet(s), " +
                              std::to_string(len - pos) + " available");
        return;
    }
    if (has_tt) {
        rec->translation_type = sccp[pos++];
    }
    if (has_np_es) {
        const std::uint8_t octet = sccp[pos++];
        rec->numbering_plan = static_cast<std::uint8_t>(octet >> 4);
        rec->encoding_scheme = static_cast<std::uint8_t>(octet & 0x0F);
    }
    if (has_nai) {
        const std::uint8_t octet = sccp[pos++];
        rec->odd_flag = (octet & 0x80) != 0;
        // Nature of address occupies bits 7..1 of the octet, so the value is shifted down by one.
        rec->nature_of_address = static_cast<std::uint8_t>((octet & 0x7F) >> 1);
    }
    rec->gt_header_parsed = true;

    if (pos >= len) {
        rec->issues.push_back("no address digits follow the GT header");
        return;
    }

    BcdDecode bcd;
    std::string bcd_err;
    if (!decode_bcd_digits_detailed(sccp.data() + pos, len - pos, &bcd, &bcd_err)) {
        rec->issues.push_back(bcd_err);
        return;
    }
    rec->digits = bcd.digits;
    rec->digits_odd = (rec->digits.size() % 2) == 1;
    rec->padding_octets = bcd.padding_octets;
    if (bcd.padding_octets > 0) {
        rec->warnings.push_back(std::to_string(bcd.padding_octets) +
                                " trailing 0xFF padding octet(s) ignored");
    }

    const bool actual_odd = rec->digits_odd;
    if (has_nai && rec->odd_flag != actual_odd) {
        rec->issues.push_back(std::string("NAI odd/even indicator says ") + parity_name(rec->odd_flag) +
                              " but " + std::to_string(rec->digits.size()) + " digit(s) were decoded");
    }
    if (has_np_es) {
        if (rec->encoding_scheme == 1 || rec->encoding_scheme == 2) {
            const bool es_odd = (rec->encoding_scheme == 1);
            if (es_odd != actual_odd) {
                rec->issues.push_back(std::string("encoding scheme says ") + parity_name(es_odd) + " but " +
                                      std::to_string(rec->digits.size()) + " digit(s) were decoded");
            }
        } else {
            rec->warnings.push_back("encoding scheme " + std::to_string(rec->encoding_scheme) +
                                    " is not BCD odd/even; parity not checked");
        }
    }
    if (rec->digits.size() > kMaxGtDigits) {
        rec->issues.push_back("digit count " + std::to_string(rec->digits.size()) +
                              " exceeds the 15-digit E.164 maximum (filler nibble excluded)");
    }
    if (std::any_of(rec->digits.begin(), rec->digits.end(), [](char c) { return c < '0' || c > '9'; })) {
        rec->warnings.push_back("non-decimal symbols present in digits (A-E map to *, #, a, b, c)");
    }
}

// Applies one concrete framing to the normalized hex string and decodes the SCCP address
// that follows it. Framing problems go to framing_issues; framing notes are informational.
// Sets rec->valid at the end.
void apply_framing(const std::string& hex, std::size_t skip, FramingMode mode,
                   const HeaderOffsetConfig& cfg, GtRecord* rec) {
    const std::size_t total = hex.size();
    Mtp3Variant variant = cfg.mtp3_variant;
    if (mode == FramingMode::Mtp3Itu) {
        variant = Mtp3Variant::Itu;
    } else if (mode == FramingMode::Mtp3Ansi) {
        variant = Mtp3Variant::Ansi;
    }
    const std::size_t label_bytes = (variant == Mtp3Variant::Ansi) ? kAnsiLabelBytes : kItuLabelBytes;

    rec->framing_used = framing_label(mode);
    rec->skipped_header_hex = hex.substr(0, std::min(skip, total));
    rec->mtp3 = Mtp3Context{};

    if (skip > total) {
        rec->framing_issues.push_back("header offset of " + span_text(skip) +
                                      " exceeds record length of " + span_text(total));
        rec->valid = false;
        return;
    }

    std::size_t start = skip;
    if (mode == FramingMode::Legacy) {
        if (cfg.extract_mtp3) {
            if (skip >= 2 * label_bytes) {
                std::vector<std::uint8_t> label;
                std::string err;
                if (hex_to_bytes(hex.substr(0, 2 * label_bytes), &label, &err)) {
                    extract_mtp3_label(label.data(), label.size(), variant, &rec->mtp3);
                }
            } else if (skip == 0) {
                rec->framing_notes.push_back("no MTP3 routing label: header offset is 0, so the record is read as a raw SCCP address");
            } else {
                rec->framing_notes.push_back("no MTP3 routing label: the skipped header is " + span_text(skip) +
                                             ", shorter than the " + std::to_string(label_bytes) + "-byte " +
                                             variant_name(variant) + " label");
            }
        }
    } else if (mode == FramingMode::Mtp3Itu || mode == FramingMode::Mtp3Ansi) {
        const std::size_t label_nibbles = 2 * label_bytes;
        if (total - skip < label_nibbles) {
            rec->framing_issues.push_back("record too short for the " + std::to_string(label_bytes) + "-byte " +
                                          variant_name(variant) + " MTP3 routing label after the header offset (" +
                                          span_text(total - skip) + " present)");
            rec->valid = false;
            return;
        }
        std::vector<std::uint8_t> label;
        std::string err;
        if (!hex_to_bytes(hex.substr(skip, label_nibbles), &label, &err)) {
            rec->framing_issues.push_back("cannot read the MTP3 routing label: " + err);
            rec->valid = false;
            return;
        }
        extract_mtp3_label(label.data(), label.size(), variant, &rec->mtp3);
        start = skip + label_nibbles;
    }

    if (start >= total) {
        rec->framing_issues.push_back("the framing leaves no bytes for the SCCP address (" +
                                      span_text(start) + " consumed of " + span_text(total) + ")");
        rec->valid = false;
        return;
    }

    const std::string rest = hex.substr(start);
    if (rest.size() % 2 != 0) {
        rec->framing_issues.push_back("odd number of nibbles (" + std::to_string(rest.size()) +
                                      ") after the framing: the SCCP address is not whole octets; check the header offset");
        rec->valid = false;
        return;
    }
    std::vector<std::uint8_t> sccp;
    std::string err;
    if (!hex_to_bytes(rest, &sccp, &err)) {
        rec->framing_issues.push_back(err);
        rec->valid = false;
        return;
    }

    decode_sccp_address(sccp, rec);
    rec->valid = rec->issues.empty() && rec->framing_issues.empty();
}

}  // namespace

// ---------------------------------------------------------------------------
// Small public utilities and names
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

const char* framing_name(FramingMode mode) {
    return framing_label(mode);
}

bool parse_framing_name(const std::string& text, FramingMode* out) {
    if (out == nullptr) {
        return false;
    }
    if (text == "legacy") {
        *out = FramingMode::Legacy;
    } else if (text == "raw" || text == "raw-sccp-addr") {
        *out = FramingMode::Raw;
    } else if (text == "mtp3-itu" || text == "mtp3-itu-sccp") {
        *out = FramingMode::Mtp3Itu;
    } else if (text == "mtp3-ansi" || text == "mtp3-ansi-sccp") {
        *out = FramingMode::Mtp3Ansi;
    } else if (text == "auto") {
        *out = FramingMode::Auto;
    } else {
        return false;
    }
    return true;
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

bool resolve_header_offset(const HeaderOffsetConfig& cfg, std::size_t* out_nibbles,
                           std::string* out_note, std::string* err_msg) {
    if (out_nibbles == nullptr) {
        set_err(err_msg, "internal error: null offset output");
        return false;
    }
    if (out_note != nullptr) {
        out_note->clear();
    }
    const std::size_t nibbles = cfg.offset_nibbles;
    if (nibbles % 2 != 0) {
        if (cfg.strict) {
            set_err(err_msg, "nibble offset " + std::to_string(nibbles) +
                                 " is not byte aligned (rejected in strict mode)");
            return false;
        }
        if (out_note != nullptr) {
            *out_note = "nibble offset " + std::to_string(nibbles) +
                        " is not byte aligned: exactly " + std::to_string(nibbles) +
                        " nibble(s) are skipped and the SCCP address starts mid-octet in the dump";
        }
    }
    *out_nibbles = nibbles;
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
    out_ctx->note = "inferred from the framing bytes; SIO and full MSU framing not parsed";
    return true;
}

// ---------------------------------------------------------------------------
// BCD decoding
// ---------------------------------------------------------------------------

bool decode_bcd_digits_detailed(const std::uint8_t* data, std::size_t len, BcdDecode* out,
                                std::string* err_msg) {
    if (out == nullptr) {
        set_err(err_msg, "internal error: null digit output");
        return false;
    }
    *out = BcdDecode{};
    if (data == nullptr || len == 0) {
        set_err(err_msg, "no BCD address octets to decode");
        return false;
    }

    std::size_t end = len;
    while (end > 0 && data[end - 1] == 0xFF) {
        --end;
        ++out->padding_octets;
    }
    if (end == 0) {
        set_err(err_msg, "only 0xFF padding follows the GT header; there are no address digits");
        return false;
    }

    std::vector<std::uint8_t> nibbles;
    nibbles.reserve(end * 2);
    for (std::size_t i = 0; i < end; ++i) {
        nibbles.push_back(static_cast<std::uint8_t>(data[i] & 0x0F));         // first digit: low nibble
        nibbles.push_back(static_cast<std::uint8_t>((data[i] >> 4) & 0x0F));  // second digit: high nibble
    }
    if (nibbles.back() == 0x0F) {
        nibbles.pop_back();                 // the single allowed filler closes an odd digit count
        out->filler_terminated = true;
    }
    if (nibbles.empty()) {
        set_err(err_msg, "no address digits remain after the filler nibble");
        return false;
    }
    for (std::size_t i = 0; i < nibbles.size(); ++i) {
        if (nibbles[i] == 0x0F) {
            set_err(err_msg, "unexpected filler nibble (F) at digit " + std::to_string(i + 1) + " of " +
                                 std::to_string(nibbles.size()) +
                                 "; the address digits are probably mis-framed (check the header offset or framing mode)");
            return false;
        }
        out->digits.push_back(bcd_symbol(nibbles[i]));
    }
    return true;
}

bool decode_bcd_digits(const std::uint8_t* data, std::size_t len, std::string* out_digits,
                       std::string* err_msg) {
    if (out_digits == nullptr) {
        set_err(err_msg, "internal error: null digit buffer");
        return false;
    }
    BcdDecode decoded;
    if (!decode_bcd_digits_detailed(data, len, &decoded, err_msg)) {
        return false;
    }
    *out_digits = decoded.digits;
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

    GtRecord& out = *out_record;
    out = GtRecord{};
    out.raw_hex = trim_text(raw_hex);

    std::string hex;
    std::string msg;
    if (!normalize_hex(raw_hex, &hex, &msg)) {
        out.issues.push_back(msg);
        out.valid = false;
        set_err(err_msg, msg);
        return false;
    }
    out.raw_hex = hex;

    std::size_t skip = 0;
    std::string offset_note;
    if (!resolve_header_offset(cfg, &skip, &offset_note, &msg)) {
        out.framing_issues.push_back(msg);
        out.valid = false;
        set_err(err_msg, msg);
        return false;
    }
    out.header_offset_nibbles = skip;
    out.header_offset_bytes = skip / 2;
    if (!offset_note.empty()) {
        out.framing_notes.push_back(offset_note);
    }

    GtRecord chosen;
    if (cfg.framing == FramingMode::Auto) {
        GtRecord raw_attempt = out;
        apply_framing(hex, skip, FramingMode::Raw, cfg, &raw_attempt);
        if (raw_attempt.valid) {
            chosen = raw_attempt;
            chosen.framing_used = "raw (auto)";
        } else {
            GtRecord itu_attempt = out;
            apply_framing(hex, skip, FramingMode::Mtp3Itu, cfg, &itu_attempt);
            if (itu_attempt.valid) {
                chosen = itu_attempt;
                chosen.framing_used = "mtp3-itu (auto)";
                chosen.framing_notes.push_back("auto: the raw interpretation does not decode, but an ITU MTP3 routing label followed by an SCCP address does");
            } else {
                chosen = raw_attempt;
                chosen.framing_used = "raw (auto)";
                chosen.framing_notes.push_back("auto: neither raw nor ITU MTP3 framing decodes; showing the raw interpretation");
            }
        }
    } else {
        chosen = out;
        apply_framing(hex, skip, cfg.framing, cfg, &chosen);
    }

    out = chosen;
    if (!out.valid) {
        std::vector<std::string> reasons = out.framing_issues;
        reasons.insert(reasons.end(), out.issues.begin(), out.issues.end());
        set_err(err_msg, join_strings(reasons, "; "));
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

// Accepts prefix,target[,note]. A leading '+' on the prefix is ignored (E.164 style).
// The only header row allowed is one whose first field is the word "prefix" (any case).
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

        std::string prefix = fields[0];
        std::string lowered = prefix;
        for (char& c : lowered) {
            c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        }
        if (first_row && lowered == "prefix") {
            first_row = false;
            continue;
        }
        first_row = false;

        if (!prefix.empty() && prefix[0] == '+') {
            prefix.erase(0, 1);
        }
        if (!all_decimal_digits(prefix)) {
            set_err(err_msg, where + "prefix '" + fields[0] + "' must contain only decimal digits (a leading '+' is allowed)");
            return false;
        }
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

bool parse_routing_audit_csv(std::istream& in, std::vector<RoutingAuditRule>* out_rules, std::string* err_msg) {
    if (out_rules == nullptr) {
        set_err(err_msg, "internal error: null routing-audit rule buffer");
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
        if (text.empty() || text[0] == '#') continue;
        const std::string where = "line " + std::to_string(line_no) + ": ";
        if (!split_csv_line(text, &fields)) {
            set_err(err_msg, where + "unterminated quoted field");
            return false;
        }
        for (std::string& field : fields) field = trim_text(field);
        std::string prefix_name = fields.empty() ? std::string() : fields[0];
        for (char& c : prefix_name) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        if (first_row && prefix_name == "prefix") {
            first_row = false;
            continue;
        }
        first_row = false;
        if (fields.size() < 4 || fields.size() > 5) {
            set_err(err_msg, where + "expected prefix,expected_dpc,ssn,action[,notes]");
            return false;
        }
        std::string prefix = fields[0];
        if (!prefix.empty() && prefix[0] == '+') prefix.erase(0, 1);
        if (!all_decimal_digits(prefix) || prefix.size() > kMaxGtDigits) {
            set_err(err_msg, where + "prefix must contain 1 to 15 decimal digits (a leading '+' is allowed)");
            return false;
        }
        auto parse_uint = [](const std::string& value, std::uint32_t max_value, std::uint32_t* out) {
            if (value.empty() || !all_decimal_digits(value)) return false;
            std::uint64_t parsed = 0;
            for (char c : value) {
                parsed = parsed * 10u + static_cast<unsigned>(c - '0');
                if (parsed > max_value) return false;
            }
            *out = static_cast<std::uint32_t>(parsed);
            return true;
        };
        std::uint32_t expected_dpc = 0;
        std::uint32_t expected_ssn = 0;
        if (!parse_uint(fields[1], std::numeric_limits<std::uint32_t>::max(), &expected_dpc)) {
            set_err(err_msg, where + "expected_dpc must be an unsigned 32-bit decimal point code");
            return false;
        }
        if (!parse_uint(fields[2], 255u, &expected_ssn)) {
            set_err(err_msg, where + "ssn must be an integer from 0 to 255");
            return false;
        }
        if (fields[3].empty()) {
            set_err(err_msg, where + "action must not be empty");
            return false;
        }
        const auto prior = seen.find(prefix);
        if (prior != seen.end()) {
            set_err(err_msg, where + "duplicate prefix " + prefix + " (first seen on line " +
                                     std::to_string(prior->second) + ")");
            return false;
        }
        seen.emplace(prefix, line_no);
        RoutingAuditRule rule;
        rule.prefix = prefix;
        rule.expected_dpc = expected_dpc;
        rule.expected_ssn = static_cast<std::uint8_t>(expected_ssn);
        rule.action = fields[3];
        rule.notes = fields.size() > 4 ? fields[4] : std::string();
        out_rules->push_back(rule);
    }
    if (in.bad()) {
        set_err(err_msg, "I/O error while reading routing-audit table");
        return false;
    }
    return true;
}

bool load_routing_audit_file(const std::string& path, std::vector<RoutingAuditRule>* out_rules, std::string* err_msg) {
    std::ifstream file(path);
    if (!file.is_open()) {
        set_err(err_msg, "cannot open routing-audit table: " + path);
        return false;
    }
    return parse_routing_audit_csv(file, out_rules, err_msg);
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
