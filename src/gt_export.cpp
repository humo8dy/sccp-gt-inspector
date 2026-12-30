// gt_export.cpp
//
// Rendering layer: names, Mermaid diagrams, Markdown report, terminal table,
// JSON and CSV exporters. Output is deterministic: ordering comes from std::map
// and std::stable_sort, and no timestamps are embedded.

#include "gt_inspector.hpp"

#include <algorithm>
#include <cstdio>
#include <iomanip>
#include <map>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

namespace gti {

namespace {

void set_err(std::string* err, const std::string& msg) {
    if (err != nullptr) {
        *err = msg;
    }
}

std::string replace_all(std::string text, const std::string& from, const std::string& to) {
    if (from.empty()) {
        return text;
    }
    std::size_t pos = 0;
    while ((pos = text.find(from, pos)) != std::string::npos) {
        text.replace(pos, from.size(), to);
        pos += to.size();
    }
    return text;
}

std::string fmt_double(double value) {
    std::ostringstream os;
    os << std::fixed << std::setprecision(2) << value;
    return os.str();
}

const char* yes_no(bool value) {
    return value ? "yes" : "no";
}

const char* true_false(bool value) {
    return value ? "true" : "false";
}

// Header fields are shown only when the parser actually decoded them.
bool shows_tt(const GtRecord& r) {
    return r.gt_header_parsed && format_has_tt(r.format);
}

bool shows_np_es(const GtRecord& r) {
    return r.gt_header_parsed && format_has_np_es(r.format);
}

bool shows_nai(const GtRecord& r) {
    return r.gt_header_parsed && format_has_nai(r.format);
}

// Markdown table cell: escapes pipes, flattens newlines, and shows "-" when empty.
std::string md_cell(const std::string& text) {
    if (text.empty()) {
        return "-";
    }
    std::string out;
    out.reserve(text.size());
    for (char c : text) {
        if (c == '|') {
            out += "\\|";
        } else if (c == '\n' || c == '\r') {
            out.push_back(' ');
        } else {
            out.push_back(c);
        }
    }
    return out;
}

std::string json_escape(const std::string& text) {
    std::string out;
    out.reserve(text.size() + 2);
    for (char c : text) {
        switch (c) {
            case '"': out += "\\\""; break;
            case '\\': out += "\\\\"; break;
            case '\n': out += "\\n"; break;
            case '\r': out += "\\r"; break;
            case '\t': out += "\\t"; break;
            default: {
                const unsigned char u = static_cast<unsigned char>(c);
                if (u < 0x20) {
                    char buf[16];
                    std::snprintf(buf, sizeof(buf), "\\u%04x", static_cast<unsigned>(u));
                    out += buf;
                } else {
                    out.push_back(c);
                }
            }
        }
    }
    return out;
}

std::string json_str(const std::string& text) {
    return "\"" + json_escape(text) + "\"";
}

std::string json_str_array(const std::vector<std::string>& items) {
    std::string out = "[";
    for (std::size_t i = 0; i < items.size(); ++i) {
        if (i > 0) {
            out += ", ";
        }
        out += json_str(items[i]);
    }
    return out + "]";
}

// RFC 4180 CSV field quoting.
std::string csv_field(const std::string& value) {
    if (value.find_first_of(",\"\n\r") == std::string::npos) {
        return value;
    }
    std::string out = "\"";
    for (char c : value) {
        if (c == '"') {
            out += "\"\"";
        } else {
            out.push_back(c);
        }
    }
    out.push_back('"');
    return out;
}

// Issues first, then warnings prefixed with "warn: ". Empty when there are none.
std::string record_notes(const GtRecord& rec) {
    std::vector<std::string> parts = rec.issues;
    for (const std::string& warning : rec.warnings) {
        parts.push_back("warn: " + warning);
    }
    return join_strings(parts, "; ");
}

// Framing text: framing issues first (they make the record invalid), then notes.
std::string framing_detail(const GtRecord& rec) {
    std::vector<std::string> parts = rec.framing_issues;
    for (const std::string& note : rec.framing_notes) {
        parts.push_back("note: " + note);
    }
    return join_strings(parts, "; ");
}

// Framing column for the terminal table: the framing used, then its details.
std::string framing_text(const GtRecord& rec) {
    const std::string detail = framing_detail(rec);
    if (rec.framing_used.empty()) {
        return detail;
    }
    return detail.empty() ? rec.framing_used : rec.framing_used + ": " + detail;
}

std::string record_lines_text(const InspectorReport& report, const std::vector<std::size_t>& indices) {
    std::vector<std::string> lines;
    for (std::size_t index : indices) {
        if (index < report.records.size()) {
            lines.push_back(std::to_string(report.records[index].line_no));
        }
    }
    return join_strings(lines, ", ");
}

// Visible Markdown note when a diagram was cut to the node or message budget.
std::string truncation_note(const std::string& mermaid, const char* what) {
    const std::size_t at = mermaid.find("%% truncated: ");
    if (at == std::string::npos) {
        return std::string();
    }
    const std::size_t end = mermaid.find('\n', at);
    const std::string detail = mermaid.substr(at + 14, end == std::string::npos ? std::string::npos : end - at - 14);
    return std::string("> Note: the ") + what + " was truncated (" + detail + ").\n\n";
}

// Route text for diagrams: "1025->2050" becomes "1025 to 2050".
std::string diagram_route_text(const std::string& route_pair) {
    return sanitize_mermaid_label(replace_all(route_pair, "->", " to "), 60);
}

}  // namespace

std::string mask_identifier_digits(const std::string& digits) {
    if (digits.empty()) return digits;
    // Short GTs are fully hidden; longer values retain three leading and two
    // trailing digits while preserving original length for structural analysis.
    if (digits.size() <= 5) return std::string(digits.size(), '*');
    return digits.substr(0, 3) + std::string(digits.size() - 5, '*') + digits.substr(digits.size() - 2);
}

// ---------------------------------------------------------------------------
// Names
// ---------------------------------------------------------------------------

const char* format_name(GtFormat fmt) {
    switch (fmt) {
        case GtFormat::Format1: return "F1";
        case GtFormat::Format2: return "F2";
        case GtFormat::Format3: return "F3";
        case GtFormat::Format4: return "F4";
        case GtFormat::Unknown: break;
    }
    return "unknown";
}

const char* variant_name(Mtp3Variant variant) {
    return (variant == Mtp3Variant::Ansi) ? "ansi" : "itu";
}

const char* output_format_name(OutputFormat fmt) {
    switch (fmt) {
        case OutputFormat::Table: return "table";
        case OutputFormat::Json: return "json";
        case OutputFormat::Csv: return "csv";
        case OutputFormat::Markdown: return "md";
    }
    return "table";
}

const char* mermaid_style_name(MermaidStyle style) {
    switch (style) {
        case MermaidStyle::Flow: return "flow";
        case MermaidStyle::Sequence: return "sequence";
        case MermaidStyle::Both: return "both";
    }
    return "flow";
}

// ---------------------------------------------------------------------------
// Mermaid
// ---------------------------------------------------------------------------

std::string sanitize_mermaid_label(const std::string& text, std::size_t max_len) {
    std::string cleaned;
    cleaned.reserve(text.size());
    for (char c : text) {
        const unsigned char u = static_cast<unsigned char>(c);
        if (u < 0x20 || u == 0x7F) {
            cleaned.push_back(' ');
            continue;
        }
        switch (c) {
            // Quotes, brackets, pipes, and characters that open Mermaid syntax are dropped.
            case '"': case '\'': case '`': case '[': case ']': case '{': case '}':
            case '(': case ')': case '|': case '<': case '>': case '\\': case ';':
            case '#': case ':': case '&': case '%':
                break;
            default:
                cleaned.push_back(c);
        }
    }

    std::string collapsed;
    collapsed.reserve(cleaned.size());
    bool previous_space = false;
    for (char c : cleaned) {
        const bool is_space = (c == ' ');
        if (is_space && previous_space) {
            continue;
        }
        collapsed.push_back(c);
        previous_space = is_space;
    }

    std::string out = trim_text(collapsed);
    if (max_len > 3 && out.size() > max_len) {
        out = trim_text(out.substr(0, max_len - 3)) + "...";
    }
    return out;
}

bool render_mermaid_diagram(const InspectorReport* report, const MermaidOptions* opts, std::string* out_mermaid) {
    if (report == nullptr || out_mermaid == nullptr) {
        return false;
    }
    const MermaidOptions defaults{};
    const MermaidOptions& o = (opts != nullptr) ? *opts : defaults;
    const std::size_t budget = std::max<std::size_t>(o.max_nodes, 1);
    const std::size_t capacity = budget - 1;  // the batch node uses one slot

    struct FlowNode {
        std::string id;
        std::string label;
        std::string group;
        std::string css;
        std::string edge;
    };

    std::map<std::string, std::size_t> route_counts;
    std::size_t unmatched = 0;
    std::size_t invalid = 0;
    for (const GtRecord& rec : report->records) {
        if (!rec.valid) {
            ++invalid;
        } else if (rec.matched) {
            ++route_counts[rec.route_target];
        } else {
            ++unmatched;
        }
    }

    const std::size_t total_nodes = route_counts.size() + (unmatched > 0 ? 1 : 0) +
                                    (invalid > 0 ? 1 : 0) + report->findings.size();
    std::vector<FlowNode> nodes;
    std::map<std::string, std::string> route_node_ids;
    std::size_t omitted = 0;

    auto has_room = [&nodes, capacity, &omitted]() -> bool {
        if (nodes.size() < capacity) {
            return true;
        }
        ++omitted;
        return false;
    };

    std::size_t route_index = 0;
    for (const auto& entry : route_counts) {
        const std::string id = "rt" + std::to_string(route_index++);
        if (!has_room()) {
            continue;
        }
        FlowNode node;
        node.id = id;
        node.label = sanitize_mermaid_label(entry.first, 48) + " (" + std::to_string(entry.second) + " GT)";
        node.group = "matched";
        node.css = "matched";
        node.edge = "    batch --> " + id;
        route_node_ids[entry.first] = id;
        nodes.push_back(node);
    }

    if (unmatched > 0 && has_room()) {
        FlowNode node;
        node.id = "unm";
        node.label = "Unmatched: " + std::to_string(unmatched) + " record(s)";
        node.group = "unmatched";
        node.css = "unmatched";
        node.edge = "    batch --> unm";
        nodes.push_back(node);
    }

    if (invalid > 0 && has_room()) {
        FlowNode node;
        node.id = "inv";
        node.label = "Invalid or offset errors: " + std::to_string(invalid) + " record(s)";
        node.group = "invalid";
        node.css = "invalid";
        node.edge = "    batch --> inv";
        nodes.push_back(node);
    }

    for (std::size_t i = 0; i < report->findings.size(); ++i) {
        const DuplicateFinding& finding = report->findings[i];
        if (!has_room()) {
            continue;
        }
        std::string parent = "batch";
        if (!finding.record_indices.empty() && finding.record_indices.front() < report->records.size()) {
            const GtRecord& first = report->records[finding.record_indices.front()];
            const auto it = route_node_ids.find(first.route_target);
            if (first.matched && it != route_node_ids.end()) {
                parent = it->second;
            }
        }
        FlowNode node;
        node.id = "dup" + std::to_string(i);
        node.label = "GT " + sanitize_mermaid_label(report->mask_identifiers ? mask_identifier_digits(finding.gt_digits) : finding.gt_digits, 20) + " x" +
                     std::to_string(finding.occurrences) + " " + diagram_route_text(finding.route_pair) +
                     (finding.ping_pong ? " loop suspect" : " duplicate");
        node.group = "duplicate";
        node.css = finding.ping_pong ? "loop" : "duplicate";
        node.edge = "    " + parent + (finding.ping_pong ? " -.->|\"loop\"| " : " -.-> ") + node.id;
        nodes.push_back(node);
    }

    std::ostringstream os;
    os << "flowchart LR\n";
    os << "    batch[\"Input Batch: " << report->records.size() << " records\"]\n";

    struct GroupDef {
        const char* key;
        const char* title;
    };
    static const GroupDef kGroups[] = {
        {"matched", "Matched Prefixes"},
        {"unmatched", "Unmatched"},
        {"invalid", "Invalid or Offset Errors"},
        {"duplicate", "Duplicate Clusters"},
    };
    for (const GroupDef& group : kGroups) {
        bool any = false;
        for (const FlowNode& node : nodes) {
            if (node.group == group.key) {
                any = true;
                break;
            }
        }
        if (!any) {
            continue;
        }
        os << "    subgraph grp_" << group.key << " [\"" << group.title << "\"]\n";
        for (const FlowNode& node : nodes) {
            if (node.group == group.key) {
                os << "        " << node.id << "[\"" << node.label << "\"]\n";
            }
        }
        os << "    end\n";
    }

    for (const FlowNode& node : nodes) {
        os << node.edge << "\n";
    }

    os << "    classDef matched fill:#d7f5dd,stroke:#2e7d32,color:#111111\n";
    os << "    classDef unmatched fill:#fff3cd,stroke:#b26a00,color:#111111\n";
    os << "    classDef invalid fill:#f8d7da,stroke:#842029,color:#111111\n";
    os << "    classDef duplicate fill:#e2e3ff,stroke:#3f37c9,color:#111111\n";
    os << "    classDef loop fill:#ffd6e7,stroke:#a61e4d,color:#111111\n";

    static const char* const kCss[] = {"matched", "unmatched", "invalid", "duplicate", "loop"};
    for (const char* css : kCss) {
        std::string ids;
        for (const FlowNode& node : nodes) {
            if (node.css == css) {
                if (!ids.empty()) {
                    ids += ",";
                }
                ids += node.id;
            }
        }
        if (!ids.empty()) {
            os << "    class " << ids << " " << css << "\n";
        }
    }

    if (omitted > 0) {
        os << "    %% truncated: " << omitted << " of " << total_nodes
           << " candidate node(s) omitted by the node budget of " << budget << "\n";
    }

    *out_mermaid = os.str();
    return true;
}

bool render_mermaid_sequence(const InspectorReport* report, const MermaidOptions* opts, std::string* out_mermaid) {
    if (report == nullptr || out_mermaid == nullptr) {
        return false;
    }
    const MermaidOptions defaults{};
    const MermaidOptions& o = (opts != nullptr) ? *opts : defaults;
    const std::size_t budget = std::max<std::size_t>(o.max_nodes, 1);

    std::vector<std::size_t> order;
    order.reserve(report->findings.size());
    for (std::size_t i = 0; i < report->findings.size(); ++i) {
        order.push_back(i);
    }
    std::stable_sort(order.begin(), order.end(), [report](std::size_t a, std::size_t b) {
        const DuplicateFinding& fa = report->findings[a];
        const DuplicateFinding& fb = report->findings[b];
        if (fa.occurrences != fb.occurrences) {
            return fa.occurrences > fb.occurrences;
        }
        if (fa.gt_digits != fb.gt_digits) {
            return fa.gt_digits < fb.gt_digits;
        }
        return fa.route_pair < fb.route_pair;
    });

    std::ostringstream os;
    os << "sequenceDiagram\n";
    os << "    participant C as Client\n";
    os << "    participant G as GT Inspector\n";
    os << "    participant R as Route\n";

    if (order.empty()) {
        os << "    Note over C,G: no duplicate or loop findings\n";
        *out_mermaid = os.str();
        return true;
    }

    std::size_t used = 0;
    std::size_t planned = 0;
    auto say = [&os, &used, budget](const std::string& line) {
        if (used >= budget) {
            return;
        }
        ++used;
        os << "    " << line << "\n";
    };

    for (std::size_t k : order) {
        const DuplicateFinding& finding = report->findings[k];
        if (finding.record_indices.empty() || finding.record_indices.front() >= report->records.size()) {
            continue;
        }
        planned += 4;
        const GtRecord& first = report->records[finding.record_indices.front()];
        const std::string route_text = finding.route_pair.empty()
                                           ? std::string("no routing label")
                                           : diagram_route_text(finding.route_pair);

        say("C->>G: GT " + sanitize_mermaid_label(report->mask_identifiers ? mask_identifier_digits(finding.gt_digits) : finding.gt_digits, 20) + " (" + route_text + ")");
        if (first.matched) {
            say("G->>R: prefix " + sanitize_mermaid_label(report->mask_identifiers && first.matched_prefix.size() > 5
                    ? mask_identifier_digits(first.matched_prefix) : first.matched_prefix, 16) + " to " +
                sanitize_mermaid_label(first.route_target, 32));
        } else {
            say("G->>R: no prefix match");
        }
        if (finding.ping_pong) {
            say("R-->>G: reverse route also seen");
            say("G-->>C: loop suspect flagged for review");
        } else {
            say("R-->>G: " + std::to_string(finding.occurrences) + " hits for same GT and route");
            say("G-->>C: duplicate flagged for review");
        }
    }

    if (used < planned) {
        os << "    %% truncated: " << used << " of " << planned << " message(s) shown within the node budget of "
           << budget << "\n";
    }

    *out_mermaid = os.str();
    return true;
}

// ---------------------------------------------------------------------------
// Markdown report
// ---------------------------------------------------------------------------

bool render_markdown_report(const InspectorReport* report, const MermaidOptions* mermaid_opts, std::string* out_md) {
    if (report == nullptr || out_md == nullptr) {
        return false;
    }
    const MermaidOptions defaults{};
    const MermaidOptions& mo = (mermaid_opts != nullptr) ? *mermaid_opts : defaults;
    const InspectorStats& s = report->stats;
    const HeaderOffsetConfig& cfg = report->offset_cfg;
    const std::size_t requested = cfg.nibble_unit ? cfg.offset_nibbles : cfg.offset_nibbles / 2;

    std::ostringstream os;
    os << "# SCCP Global Title Inspector Report\n\n";
    os << "Tool: " << kToolName << " v" << kToolVersion
       << ". Deterministic output: stable ordering, no timestamps. Input must be synthetic or sanitized.\n\n";

    os << "## 1. Metadata and Offset Summary\n\n";
    os << "| Field | Value |\n| --- | --- |\n";
    os << "| Input | " << md_cell(report->input_label) << " |\n";
    os << "| Identifier masking | " << (report->mask_identifiers ? "enabled" : "disabled") << " |\n";
    os << "| Prefix table | " << md_cell(report->prefix_label) << " |\n";
    os << "| Framing mode | " << framing_name(cfg.framing) << " |\n";
    os << "| Requested offset | " << requested << (cfg.nibble_unit ? " nibble(s)" : " byte(s)") << " |\n";
    os << "| Resolved offset | " << report->resolved_offset_nibbles << " nibble(s) |\n";
    os << "| Offset note | " << md_cell(report->offset_note) << " |\n";
    os << "| Legacy MTP3 extraction | "
       << ((cfg.framing == FramingMode::Legacy && cfg.extract_mtp3) ? "enabled" : "disabled") << " |\n";
    os << "| MTP3 variant | " << variant_name(cfg.mtp3_variant) << " |\n";
    os << "| MTP3 scope | inferred/partial: SIO and full MSU framing are not parsed |\n";
    os << "| Strict mode | " << (cfg.strict ? "on" : "off") << " |\n";
    os << "| Mermaid style | " << mermaid_style_name(mo.style) << " (node budget " << mo.max_nodes << ") |\n\n";

    os << "## 2. Key Performance Indicators\n\n";
    os << "| Metric | Value |\n| --- | --- |\n";
    os << "| Total records | " << s.total << " |\n";
    os << "| Valid | " << s.valid << " |\n";
    os << "| Invalid | " << s.invalid << " |\n";
    os << "| Matched | " << s.matched << " |\n";
    os << "| Unmatched | " << s.unmatched << " |\n";
    os << "| Unique GT digit strings | " << s.unique_digits << " |\n";
    os << "| Duplicate hits (repeats) | " << s.duplicates << " |\n";
    os << "| Duplicate groups | " << s.duplicate_groups << " |\n";
    os << "| Rows in duplicate groups | " << s.duplicate_rows << " |\n";
    os << "| Digit length mean | " << fmt_double(s.mean_digit_len) << " |\n";
    os << "| Digit length min | " << s.min_digit_len << " |\n";
    os << "| Digit length max | " << s.max_digit_len << " |\n\n";
    os << "Duplicate rule: valid records are grouped by decoded GT digits. Unique + Duplicate hits = Valid. "
          "In the Dup column the first record of a repeated group is first and each later record is repeat.\n\n";

    os << "## 3. Mermaid Visualization\n\n";
    if (mo.style == MermaidStyle::Flow || mo.style == MermaidStyle::Both) {
        std::string flow;
        if (!render_mermaid_diagram(report, &mo, &flow)) {
            return false;
        }
        os << "### Routing and matching flow\n\n```mermaid\n" << flow << "```\n\n" << truncation_note(flow, "routing flow");
    }
    if (mo.style == MermaidStyle::Sequence || mo.style == MermaidStyle::Both) {
        std::string sequence;
        if (!render_mermaid_sequence(report, &mo, &sequence)) {
            return false;
        }
        os << "### Duplicate and loop hops\n\n```mermaid\n" << sequence << "```\n\n"
           << truncation_note(sequence, "sequence diagram");
    }

    os << "## 4. Findings (route-level detail)\n\n";
    if (report->findings.empty()) {
        os << "No OPC/DPC duplicate or loop findings.\n\n";
    } else {
        os << "| # | GT digits | Kind | Route pair | Occurrences | Record lines | Detail |\n";
        os << "| --- | --- | --- | --- | --- | --- | --- |\n";
        for (std::size_t i = 0; i < report->findings.size(); ++i) {
            const DuplicateFinding& f = report->findings[i];
            os << "| " << (i + 1) << " | " << (report->mask_identifiers ? mask_identifier_digits(f.gt_digits) : f.gt_digits) << " | "
               << (f.ping_pong ? "ping-pong" : "duplicate") << " | " << md_cell(f.route_pair) << " | "
               << f.occurrences << " | " << md_cell(record_lines_text(*report, f.record_indices)) << " | "
               << md_cell(f.detail) << " |\n";
        }
        os << "\n";
    }

    if (!report->routing_audit_findings.empty()) {
        const RoutingAuditStats& audit = report->routing_audit_stats;
        os << "## 5. Expected Routing Table Audit\n\n";
        os << "| Matches | Mismatches | No table entry | Insufficient observed data |\n";
        os << "| ---: | ---: | ---: | ---: |\n";
        os << "| " << audit.matches << " | " << audit.mismatches << " | " << audit.no_entry
           << " | " << audit.insufficient_data << " |\n\n";
        os << "| Line | GT digits | Status | Prefix | Expected DPC | Observed DPC | Expected SSN | Observed SSN | Action | Detail |\n";
        os << "| --- | --- | --- | --- | ---: | ---: | ---: | ---: | --- | --- |\n";
        for (const RoutingAuditFinding& finding : report->routing_audit_findings) {
            const std::string gt = report->mask_identifiers ? mask_identifier_digits(finding.gt_digits) : finding.gt_digits;
            os << "| " << finding.line_no << " | " << md_cell(gt) << " | "
               << routing_audit_status_name(finding.status) << " | "
               << md_cell(report->mask_identifiers && finding.matched_prefix.size() > 5
                              ? mask_identifier_digits(finding.matched_prefix) : finding.matched_prefix) << " | "
               << finding.expected_dpc << " | "
               << (finding.has_observed_dpc ? std::to_string(finding.observed_dpc) : std::string("-")) << " | "
               << static_cast<unsigned>(finding.expected_ssn) << " | "
               << (finding.has_observed_ssn ? std::to_string(static_cast<unsigned>(finding.observed_ssn)) : std::string("-"))
               << " | " << md_cell(finding.action) << " | " << md_cell(finding.detail) << " |\n";
        }
        os << "\n";
    }

    os << (report->routing_audit_findings.empty() ? "## 5. Decoded GT Records\n\n"
                                                  : "## 6. Decoded GT Records\n\n");
    if (report->records.empty()) {
        os << "_No GT records were supplied._\n\n";
    } else {
        os << "| Line | Valid | Dup | Framing | Framing notes | Format | GTI | AI | TT | NP | ES | NAI | Digits | "
              "OPC | DPC | SLS | Offset (nibbles) | Prefix | Target | Issues |\n";
        os << "| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | "
              "--- | --- | --- | --- | --- | --- | --- |\n";
        for (const GtRecord& r : report->records) {
            static const char kHex[] = "0123456789ABCDEF";
            const std::string ai_hex = std::string("0x") +
                                       kHex[(r.address_indicator >> 4) & 0x0F] + kHex[r.address_indicator & 0x0F];
            os << "| " << r.line_no << " | " << yes_no(r.valid) << " | " << dup_status_name(r.dup_status) << " | "
               << md_cell(r.framing_used) << " | " << md_cell(framing_detail(r)) << " | "
               << format_name(r.format) << " | "
               << (r.ai_parsed ? std::to_string(static_cast<unsigned>(r.gti)) : std::string("-")) << " | "
               << (r.ai_parsed ? ai_hex : std::string("-")) << " | "
               << (shows_tt(r) ? std::to_string(r.translation_type) : std::string("-")) << " | "
               << (shows_np_es(r) ? std::to_string(r.numbering_plan) : std::string("-")) << " | "
               << (shows_np_es(r) ? std::to_string(r.encoding_scheme) : std::string("-")) << " | "
               << (shows_nai(r) ? std::to_string(r.nature_of_address) : std::string("-")) << " | "
               << md_cell(report->mask_identifiers ? mask_identifier_digits(r.digits) : r.digits) << " | "
               << (r.mtp3.valid ? std::to_string(r.mtp3.opc) : std::string("-")) << " | "
               << (r.mtp3.valid ? std::to_string(r.mtp3.dpc) : std::string("-")) << " | "
               << (r.mtp3.valid ? std::to_string(static_cast<unsigned>(r.mtp3.sls)) : std::string("-")) << " | "
               << r.header_offset_nibbles << " | "
               << md_cell(report->mask_identifiers && r.matched_prefix.size() > 5
                              ? mask_identifier_digits(r.matched_prefix) : r.matched_prefix) << " | "
               << md_cell(r.route_target) << " | " << md_cell(record_notes(r)) << " |\n";
        }
        os << "\nMTP3 columns are inferred from the framing bytes (partial framing). "
              "Framing notes describe how a line was framed; Issues are SCCP/GT validation problems and warnings.\n\n";
    }

    *out_md = os.str();
    return true;
}

// ---------------------------------------------------------------------------
// Terminal table
// ---------------------------------------------------------------------------

bool render_table(const InspectorReport* report, bool color, std::string* out) {
    if (report == nullptr || out == nullptr) {
        return false;
    }
    const std::vector<std::string> headers = {"Line", "Valid", "Format", "Digits", "OPC", "DPC", "SLS",
                                              "Dup", "Prefix", "Target", "Framing", "Issues"};
    std::vector<std::vector<std::string>> rows;
    rows.reserve(report->records.size());
    for (const GtRecord& r : report->records) {
        std::vector<std::string> row;
        row.push_back(std::to_string(r.line_no));
        row.push_back(yes_no(r.valid));
        row.push_back(format_name(r.format));
        row.push_back(r.digits.empty() ? std::string("-") :
                       (report->mask_identifiers ? mask_identifier_digits(r.digits) : r.digits));
        row.push_back(r.mtp3.valid ? std::to_string(r.mtp3.opc) : std::string("-"));
        row.push_back(r.mtp3.valid ? std::to_string(r.mtp3.dpc) : std::string("-"));
        row.push_back(r.mtp3.valid ? std::to_string(static_cast<unsigned>(r.mtp3.sls)) : std::string("-"));
        row.push_back(dup_status_name(r.dup_status));
        row.push_back(r.matched ? (report->mask_identifiers && r.matched_prefix.size() > 5
                                       ? mask_identifier_digits(r.matched_prefix) : r.matched_prefix)
                                : std::string("-"));
        row.push_back(r.matched ? r.route_target : std::string("-"));
        const std::string framing = framing_text(r);
        row.push_back(framing.empty() ? std::string("-") : framing);
        const std::string notes = record_notes(r);
        row.push_back(notes.empty() ? std::string("-") : notes);
        rows.push_back(row);
    }

    std::vector<std::size_t> widths(headers.size(), 0);
    for (std::size_t c = 0; c < headers.size(); ++c) {
        widths[c] = headers[c].size();
    }
    for (const auto& row : rows) {
        for (std::size_t c = 0; c < row.size(); ++c) {
            widths[c] = std::max(widths[c], row[c].size());
        }
    }

    std::ostringstream os;
    auto emit_row = [&os, &widths, color](const std::vector<std::string>& cells, bool is_header) {
        for (std::size_t c = 0; c < cells.size(); ++c) {
            const std::string& text = cells[c];
            std::string shown = text;
            if (color && !is_header && c == 1) {
                shown = std::string(text == "yes" ? "\x1b[32m" : "\x1b[31m") + text + "\x1b[0m";
            }
            os << shown;
            if (c + 1 < cells.size()) {
                os << std::string(widths[c] - text.size() + 2, ' ');
            }
        }
        os << "\n";
    };

    emit_row(headers, true);
    std::size_t rule_width = 0;
    for (std::size_t w : widths) {
        rule_width += w + 2;
    }
    os << std::string(rule_width >= 2 ? rule_width - 2 : 0, '-') << "\n";
    for (const auto& row : rows) {
        emit_row(row, false);
    }

    const InspectorStats& s = report->stats;
    os << "\nTotal " << s.total << " | valid " << s.valid << " | invalid " << s.invalid << " | matched "
       << s.matched << " | unmatched " << s.unmatched << " | unique " << s.unique_digits
       << " | duplicate hits " << s.duplicates << " | duplicate rows " << s.duplicate_rows
       << " | route findings " << report->findings.size() << "\n";
    if (!report->routing_audit_findings.empty()) {
        const RoutingAuditStats& audit = report->routing_audit_stats;
        os << "Routing audit | matches " << audit.matches << " | mismatches " << audit.mismatches
           << " | no entry " << audit.no_entry << " | insufficient data " << audit.insufficient_data << "\n";
        for (const RoutingAuditFinding& finding : report->routing_audit_findings) {
            const std::string gt = report->mask_identifiers ? mask_identifier_digits(finding.gt_digits) : finding.gt_digits;
            os << "  line " << finding.line_no << " GT " << gt << " : "
               << routing_audit_status_name(finding.status) << " - " << finding.detail << "\n";
        }
    }

    *out = os.str();
    return true;
}

// ---------------------------------------------------------------------------
// JSON
// ---------------------------------------------------------------------------

bool render_json(const InspectorReport* report, std::string* out) {
    if (report == nullptr || out == nullptr) {
        return false;
    }
    const InspectorStats& s = report->stats;
    const HeaderOffsetConfig& cfg = report->offset_cfg;
    std::ostringstream os;

    os << "{\n";
    os << "  \"tool\": {\"name\": " << json_str(kToolName) << ", \"version\": " << json_str(kToolVersion) << "},\n";
    os << "  \"input\": " << json_str(report->input_label) << ",\n";
    os << "  \"prefix_table\": " << json_str(report->prefix_label) << ",\n";
    os << "  \"framing\": {\"mode\": " << json_str(framing_name(cfg.framing)) << "},\n";
    os << "  \"header_offset\": {\"requested_nibbles\": " << cfg.offset_nibbles
       << ", \"nibble_unit\": " << true_false(cfg.nibble_unit)
       << ", \"resolved_nibbles\": " << report->resolved_offset_nibbles
       << ", \"resolved_bytes\": " << (report->resolved_offset_nibbles / 2)
       << ", \"note\": " << json_str(report->offset_note) << "},\n";
    os << "  \"mtp3\": {\"extract\": " << true_false(cfg.extract_mtp3)
       << ", \"variant\": " << json_str(variant_name(cfg.mtp3_variant)) << ", \"inferred\": true},\n";
    os << "  \"strict\": " << true_false(cfg.strict) << ",\n";
    os << "  \"identifiers_masked\": " << true_false(report->mask_identifiers) << ",\n";
    os << "  \"stats\": {\"total\": " << s.total << ", \"valid\": " << s.valid << ", \"invalid\": " << s.invalid
       << ", \"matched\": " << s.matched << ", \"unmatched\": " << s.unmatched
       << ", \"unique_digits\": " << s.unique_digits
       << ", \"duplicates\": " << s.duplicates << ", \"duplicate_hits\": " << s.duplicates
       << ", \"duplicate_groups\": " << s.duplicate_groups << ", \"duplicate_rows\": " << s.duplicate_rows
       << ", \"digit_len_mean\": " << fmt_double(s.mean_digit_len)
       << ", \"digit_len_min\": " << s.min_digit_len << ", \"digit_len_max\": " << s.max_digit_len << "},\n";

    os << "  \"records\": [";
    for (std::size_t i = 0; i < report->records.size(); ++i) {
        const GtRecord& r = report->records[i];
        os << (i == 0 ? "\n" : ",\n");
        os << "    {\"line\": " << r.line_no << ", \"valid\": " << true_false(r.valid)
           << ", \"dup_status\": " << json_str(dup_status_name(r.dup_status))
           << ", \"framing_used\": " << json_str(r.framing_used)
           << ", \"framing_issues\": " << json_str_array(r.framing_issues)
           << ", \"framing_notes\": " << json_str_array(r.framing_notes)
           << ", \"format\": " << json_str(format_name(r.format))
           << ", \"gti\": " << (r.ai_parsed ? std::to_string(static_cast<unsigned>(r.gti)) : std::string("null"))
           << ", \"address_indicator\": "
           << (r.ai_parsed ? std::to_string(static_cast<unsigned>(r.address_indicator)) : std::string("null"));
        os << ", \"translation_type\": "
           << (shows_tt(r) ? std::to_string(r.translation_type) : std::string("null"));
        os << ", \"numbering_plan\": "
           << (shows_np_es(r) ? std::to_string(r.numbering_plan) : std::string("null"));
        os << ", \"encoding_scheme\": "
           << (shows_np_es(r) ? std::to_string(r.encoding_scheme) : std::string("null"));
        os << ", \"nature_of_address\": "
           << (shows_nai(r) ? std::to_string(r.nature_of_address) : std::string("null"));
        os << ", \"odd_flag\": " << (shows_nai(r) ? true_false(r.odd_flag) : "null");
        os << ", \"ssn\": " << (r.has_ssn ? std::to_string(r.ssn) : std::string("null"));
        os << ", \"point_code\": " << (r.has_point_code ? std::to_string(r.point_code) : std::string("null"));
        os << ", \"digits\": " << json_str(report->mask_identifiers ? mask_identifier_digits(r.digits) : r.digits);
        os << ", \"padding_octets\": " << r.padding_octets;
        os << ", \"header_offset_nibbles\": " << r.header_offset_nibbles;
        os << ", \"header_offset_bytes\": " << r.header_offset_bytes;
        os << ", \"skipped_header_hex\": " << json_str(r.skipped_header_hex);
        if (r.mtp3.valid) {
            os << ", \"mtp3\": {\"valid\": true, \"opc\": " << r.mtp3.opc << ", \"dpc\": " << r.mtp3.dpc
               << ", \"sls\": " << static_cast<unsigned>(r.mtp3.sls) << "}";
        } else {
            os << ", \"mtp3\": {\"valid\": false}";
        }
        os << ", \"matched_prefix\": " << (r.matched ? json_str(report->mask_identifiers && r.matched_prefix.size() > 5
            ? mask_identifier_digits(r.matched_prefix) : r.matched_prefix) : std::string("null"));
        os << ", \"route_target\": " << (r.matched ? json_str(r.route_target) : std::string("null"));
        os << ", \"issues\": " << json_str_array(r.issues);
        os << ", \"warnings\": " << json_str_array(r.warnings) << "}";
    }
    os << (report->records.empty() ? "],\n" : "\n  ],\n");

    os << "  \"findings\": [";
    for (std::size_t i = 0; i < report->findings.size(); ++i) {
        const DuplicateFinding& f = report->findings[i];
        std::vector<std::string> line_numbers;
        for (std::size_t index : f.record_indices) {
            if (index < report->records.size()) {
                line_numbers.push_back(std::to_string(report->records[index].line_no));
            }
        }
        os << (i == 0 ? "\n" : ",\n");
        os << "    {\"gt_digits\": " << json_str(report->mask_identifiers ? mask_identifier_digits(f.gt_digits) : f.gt_digits)
           << ", \"route_pair\": " << json_str(f.route_pair)
           << ", \"occurrences\": " << f.occurrences
           << ", \"ping_pong\": " << true_false(f.ping_pong)
           << ", \"record_lines\": [" << join_strings(line_numbers, ", ") << "]"
           << ", \"detail\": " << json_str(f.detail) << "}";
    }
    os << (report->findings.empty() ? "],\n" : "\n  ],\n");
    const RoutingAuditStats& audit = report->routing_audit_stats;
    os << "  \"routing_audit\": {\n"
       << "    \"stats\": {\"matches\": " << audit.matches
       << ", \"mismatches\": " << audit.mismatches
       << ", \"no_entry\": " << audit.no_entry
       << ", \"insufficient_data\": " << audit.insufficient_data << "},\n"
       << "    \"findings\": [";
    for (std::size_t i = 0; i < report->routing_audit_findings.size(); ++i) {
        const RoutingAuditFinding& finding = report->routing_audit_findings[i];
        const std::string gt = report->mask_identifiers ? mask_identifier_digits(finding.gt_digits) : finding.gt_digits;
        os << (i == 0 ? "\n" : ",\n")
           << "      {\"line\": " << finding.line_no
           << ", \"gt_digits\": " << json_str(gt)
           << ", \"status\": " << json_str(routing_audit_status_name(finding.status))
           << ", \"prefix\": " << json_str(report->mask_identifiers && finding.matched_prefix.size() > 5
                   ? mask_identifier_digits(finding.matched_prefix) : finding.matched_prefix)
           << ", \"expected_dpc\": " << (finding.matched_prefix.empty() ? "null" : std::to_string(finding.expected_dpc))
           << ", \"observed_dpc\": " << (finding.has_observed_dpc ? std::to_string(finding.observed_dpc) : "null")
           << ", \"expected_ssn\": " << (finding.matched_prefix.empty() ? "null" : std::to_string(static_cast<unsigned>(finding.expected_ssn)))
           << ", \"observed_ssn\": " << (finding.has_observed_ssn ? std::to_string(static_cast<unsigned>(finding.observed_ssn)) : "null")
           << ", \"action\": " << json_str(finding.action)
           << ", \"notes\": " << json_str(finding.notes)
           << ", \"detail\": " << json_str(finding.detail) << "}";
    }
    os << (report->routing_audit_findings.empty() ? "]\n  }\n" : "\n    ]\n  }\n");
    os << "}\n";

    *out = os.str();
    return true;
}

// ---------------------------------------------------------------------------
// CSV
// ---------------------------------------------------------------------------

bool render_csv(const InspectorReport* report, std::string* out) {
    if (report == nullptr || out == nullptr) {
        return false;
    }
    std::ostringstream os;
    os << "line,valid,dup_status,framing_used,format,gti,address_indicator,translation_type,numbering_plan,"
          "encoding_scheme,nature_of_address,odd_flag,ssn,digits,digit_count,padding_octets,opc,dpc,sls,"
          "header_offset_nibbles,header_offset_bytes,matched_prefix,route_target,framing_issues,framing_notes,"
          "issues,warnings,audit_status,audit_prefix,audit_expected_dpc,audit_observed_dpc,"
          "audit_expected_ssn,audit_observed_ssn,audit_action,audit_notes,audit_detail\n";

    for (const GtRecord& r : report->records) {
        std::vector<std::string> f;
        f.push_back(std::to_string(r.line_no));
        f.push_back(true_false(r.valid));
        f.push_back(dup_status_name(r.dup_status));
        f.push_back(r.framing_used);
        f.push_back(format_name(r.format));
        f.push_back(r.ai_parsed ? std::to_string(static_cast<unsigned>(r.gti)) : std::string());
        f.push_back(r.ai_parsed ? std::to_string(static_cast<unsigned>(r.address_indicator)) : std::string());
        f.push_back(shows_tt(r) ? std::to_string(r.translation_type) : std::string());
        f.push_back(shows_np_es(r) ? std::to_string(r.numbering_plan) : std::string());
        f.push_back(shows_np_es(r) ? std::to_string(r.encoding_scheme) : std::string());
        f.push_back(shows_nai(r) ? std::to_string(r.nature_of_address) : std::string());
        f.push_back(shows_nai(r) ? std::string(true_false(r.odd_flag)) : std::string());
        f.push_back(r.has_ssn ? std::to_string(r.ssn) : std::string());
        f.push_back(report->mask_identifiers ? mask_identifier_digits(r.digits) : r.digits);
        f.push_back(std::to_string(r.digits.size()));
        f.push_back(std::to_string(r.padding_octets));
        f.push_back(r.mtp3.valid ? std::to_string(r.mtp3.opc) : std::string());
        f.push_back(r.mtp3.valid ? std::to_string(r.mtp3.dpc) : std::string());
        f.push_back(r.mtp3.valid ? std::to_string(static_cast<unsigned>(r.mtp3.sls)) : std::string());
        f.push_back(std::to_string(r.header_offset_nibbles));
        f.push_back(std::to_string(r.header_offset_bytes));
        f.push_back(r.matched ? (report->mask_identifiers && r.matched_prefix.size() > 5
                                   ? mask_identifier_digits(r.matched_prefix) : r.matched_prefix) : std::string());
        f.push_back(r.matched ? r.route_target : std::string());
        f.push_back(join_strings(r.framing_issues, "; "));
        f.push_back(join_strings(r.framing_notes, "; "));
        f.push_back(join_strings(r.issues, "; "));
        f.push_back(join_strings(r.warnings, "; "));
        const RoutingAuditFinding* audit_finding = nullptr;
        for (const RoutingAuditFinding& candidate : report->routing_audit_findings) {
            if (candidate.line_no == r.line_no) { audit_finding = &candidate; break; }
        }
        if (audit_finding != nullptr) {
            f.push_back(routing_audit_status_name(audit_finding->status));
            f.push_back(report->mask_identifiers && audit_finding->matched_prefix.size() > 5
                            ? mask_identifier_digits(audit_finding->matched_prefix) : audit_finding->matched_prefix);
            f.push_back(audit_finding->matched_prefix.empty() ? std::string() : std::to_string(audit_finding->expected_dpc));
            f.push_back(audit_finding->has_observed_dpc ? std::to_string(audit_finding->observed_dpc) : std::string());
            f.push_back(audit_finding->matched_prefix.empty() ? std::string() : std::to_string(static_cast<unsigned>(audit_finding->expected_ssn)));
            f.push_back(audit_finding->has_observed_ssn ? std::to_string(static_cast<unsigned>(audit_finding->observed_ssn)) : std::string());
            f.push_back(audit_finding->action);
            f.push_back(audit_finding->notes);
            f.push_back(audit_finding->detail);
        } else {
            for (int i = 0; i < 9; ++i) f.emplace_back();
        }

        for (std::size_t i = 0; i < f.size(); ++i) {
            if (i > 0) {
                os << ',';
            }
            os << csv_field(f[i]);
        }
        os << '\n';
    }

    *out = os.str();
    return true;
}

// ---------------------------------------------------------------------------
// Dispatcher
// ---------------------------------------------------------------------------

bool render_export(const InspectorReport* report, OutputFormat fmt, const MermaidOptions* mermaid_opts,
                   bool color, std::string* out, std::string* err_msg) {
    if (report == nullptr || out == nullptr) {
        set_err(err_msg, "internal error: null report or output buffer");
        return false;
    }
    switch (fmt) {
        case OutputFormat::Table: return render_table(report, color, out);
        case OutputFormat::Json: return render_json(report, out);
        case OutputFormat::Csv: return render_csv(report, out);
        case OutputFormat::Markdown: return render_markdown_report(report, mermaid_opts, out);
    }
    set_err(err_msg, "unknown output format");
    return false;
}

// Quoted and escaped JSON string literal; used by the optional GUI to build responses.
std::string json_string_literal(const std::string& text) {
    return json_str(text);
}

}  // namespace gti
