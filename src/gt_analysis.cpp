// gt_analysis.cpp
//
// Analysis layer (version 1.0.2).
//
// Duplicate rule, used by every duplicate figure in the report:
//   * only valid records are compared
//   * records are grouped by decoded GT digits (filler nibble excluded)
//   * a group of one is Unique
//   * in a group of two or more, the first record is First and every later record is Repeat
//
// Statistics follow from the same groups:
//   valid            == unique_digits + duplicates
//   duplicate_rows   == duplicates + duplicate_groups
//   Duplicates filter rows == duplicate_rows (First + Repeat)
// Route-level findings (OPC/DPC pairs and ping-pong) are a detail layer. Each of their
// records is a duplicate row, but the findings do not define the duplicate count.

#include "gt_inspector.hpp"

#include <algorithm>
#include <map>
#include <string>
#include <utility>
#include <vector>

namespace gti {

const char* dup_status_name(DupStatus status) {
    switch (status) {
        case DupStatus::NotApplicable: return "n/a";
        case DupStatus::Unique: return "unique";
        case DupStatus::First: return "first";
        case DupStatus::Repeat: return "repeat";
    }
    return "n/a";
}

const char* routing_audit_status_name(RoutingAuditStatus status) {
    switch (status) {
        case RoutingAuditStatus::Match: return "match";
        case RoutingAuditStatus::Mismatch: return "mismatch";
        case RoutingAuditStatus::NoEntry: return "no-entry";
        case RoutingAuditStatus::InsufficientData: return "insufficient-data";
    }
    return "insufficient-data";
}

void apply_routing_audit(InspectorReport* report, const std::vector<RoutingAuditRule>& rules) {
    if (report == nullptr) return;
    report->routing_audit_findings.clear();
    report->routing_audit_stats = RoutingAuditStats{};
    if (rules.empty()) return;

    for (const GtRecord& record : report->records) {
        if (!record.valid || record.digits.empty()) continue;
        const RoutingAuditRule* selected = nullptr;
        for (const RoutingAuditRule& rule : rules) {
            if (rule.prefix.empty() || rule.prefix.size() > record.digits.size()) continue;
            if (record.digits.compare(0, rule.prefix.size(), rule.prefix) != 0) continue;
            if (selected == nullptr || rule.prefix.size() > selected->prefix.size()) selected = &rule;
        }

        RoutingAuditFinding finding;
        finding.line_no = record.line_no;
        finding.gt_digits = record.digits;
        if (selected == nullptr) {
            finding.status = RoutingAuditStatus::NoEntry;
            finding.detail = "no routing-table prefix matched this GT";
            ++report->routing_audit_stats.no_entry;
        } else {
            finding.matched_prefix = selected->prefix;
            finding.action = selected->action;
            finding.notes = selected->notes;
            finding.expected_dpc = selected->expected_dpc;
            finding.expected_ssn = selected->expected_ssn;
            finding.has_observed_dpc = record.mtp3.valid;
            finding.observed_dpc = record.mtp3.dpc;
            finding.has_observed_ssn = record.has_ssn;
            finding.observed_ssn = record.ssn;

            if (!finding.has_observed_dpc || !finding.has_observed_ssn) {
                finding.status = RoutingAuditStatus::InsufficientData;
                std::vector<std::string> missing;
                if (!finding.has_observed_dpc) missing.push_back("MTP3 DPC");
                if (!finding.has_observed_ssn) missing.push_back("SCCP SSN");
                finding.detail = "cannot fully compare: missing observed " + join_strings(missing, " and ");
                ++report->routing_audit_stats.insufficient_data;
            } else if (finding.observed_dpc != finding.expected_dpc ||
                       finding.observed_ssn != finding.expected_ssn) {
                finding.status = RoutingAuditStatus::Mismatch;
                std::vector<std::string> differences;
                if (finding.observed_dpc != finding.expected_dpc) differences.push_back("DPC differs");
                if (finding.observed_ssn != finding.expected_ssn) differences.push_back("SSN differs");
                finding.detail = join_strings(differences, "; ");
                ++report->routing_audit_stats.mismatches;
            } else {
                finding.status = RoutingAuditStatus::Match;
                finding.detail = "observed DPC and SSN match the selected longest-prefix entry";
                ++report->routing_audit_stats.matches;
            }
        }
        report->routing_audit_findings.push_back(std::move(finding));
    }
}

void assign_duplicate_status(std::vector<GtRecord>* records) {
    if (records == nullptr) {
        return;
    }
    std::map<std::string, std::size_t> totals;
    for (GtRecord& rec : *records) {
        rec.dup_status = DupStatus::NotApplicable;
        if (rec.valid && !rec.digits.empty()) {
            ++totals[rec.digits];
        }
    }

    std::map<std::string, std::size_t> seen;
    for (GtRecord& rec : *records) {
        if (!rec.valid || rec.digits.empty()) {
            continue;
        }
        const std::size_t total = totals[rec.digits];
        if (total < 2) {
            rec.dup_status = DupStatus::Unique;
        } else if (seen[rec.digits] == 0) {
            rec.dup_status = DupStatus::First;
            seen[rec.digits] = 1;
        } else {
            rec.dup_status = DupStatus::Repeat;
            ++seen[rec.digits];
        }
    }
}

InspectorStats compute_stats(const std::vector<GtRecord>& records) {
    InspectorStats stats;
    stats.total = records.size();

    std::map<std::string, std::size_t> digit_counts;
    std::size_t length_sum = 0;
    std::size_t length_samples = 0;

    for (const GtRecord& rec : records) {
        if (!rec.valid) {
            ++stats.invalid;
            continue;
        }
        ++stats.valid;
        if (rec.matched) {
            ++stats.matched;
        } else {
            ++stats.unmatched;
        }

        ++digit_counts[rec.digits];

        const std::size_t len = rec.digits.size();
        if (length_samples == 0) {
            stats.min_digit_len = len;
            stats.max_digit_len = len;
        } else {
            stats.min_digit_len = std::min(stats.min_digit_len, len);
            stats.max_digit_len = std::max(stats.max_digit_len, len);
        }
        length_sum += len;
        ++length_samples;
    }

    stats.unique_digits = digit_counts.size();
    for (const auto& entry : digit_counts) {
        if (entry.second > 1) {
            ++stats.duplicate_groups;
            stats.duplicate_rows += entry.second;
            stats.duplicates += entry.second - 1;
        }
    }
    if (length_samples > 0) {
        stats.mean_digit_len = static_cast<double>(length_sum) / static_cast<double>(length_samples);
    }
    return stats;
}

std::vector<DuplicateFinding> detect_duplicates(const std::vector<GtRecord>& records) {
    using RouteMap = std::map<std::string, std::vector<std::size_t>>;

    // digits -> route label -> record indices (std::map keeps output deterministic)
    std::map<std::string, RouteMap> groups;
    for (std::size_t i = 0; i < records.size(); ++i) {
        const GtRecord& rec = records[i];
        if (!rec.valid || rec.digits.empty()) {
            continue;
        }
        const std::string label = rec.mtp3.valid ? route_label(rec.mtp3.opc, rec.mtp3.dpc) : std::string();
        groups[rec.digits][label].push_back(i);
    }

    std::vector<DuplicateFinding> findings;
    for (const auto& group : groups) {
        const std::string& digits = group.first;
        const RouteMap& routes = group.second;

        // Repeated GT on the same OPC/DPC pair.
        for (const auto& route : routes) {
            if (route.second.size() < 2) {
                continue;
            }
            DuplicateFinding finding;
            finding.gt_digits = digits;
            finding.route_pair = route.first;
            finding.occurrences = route.second.size();
            finding.record_indices = route.second;
            finding.ping_pong = false;
            finding.detail = route.first.empty() ? "repeated GT digits without routing label"
                                                 : "repeated GT and OPC/DPC pair";
            findings.push_back(std::move(finding));
        }

        // Forward and reverse routes seen for the same GT, or a self-route.
        for (const auto& route : routes) {
            if (route.first.empty()) {
                continue;
            }
            const GtRecord& first = records[route.second.front()];
            const std::string reverse = route_label(first.mtp3.dpc, first.mtp3.opc);

            DuplicateFinding finding;
            finding.gt_digits = digits;
            finding.ping_pong = true;

            if (reverse == route.first) {
                finding.route_pair = route.first;
                finding.occurrences = route.second.size();
                finding.record_indices = route.second;
                finding.detail = "self-routed GT (OPC equals DPC)";
                findings.push_back(std::move(finding));
                continue;
            }

            const auto other = routes.find(reverse);
            if (other == routes.end() || route.first > reverse) {
                continue;  // reported once, from the lexically smaller side
            }
            finding.route_pair = route.first + " / " + reverse;
            finding.occurrences = route.second.size() + other->second.size();
            finding.record_indices = route.second;
            finding.record_indices.insert(finding.record_indices.end(), other->second.begin(), other->second.end());
            std::sort(finding.record_indices.begin(), finding.record_indices.end());
            finding.detail = "bidirectional routing observed for the same GT (possible loop)";
            findings.push_back(std::move(finding));
        }
    }
    return findings;
}

InspectorReport build_report(const std::vector<GtInputLine>& lines, const HeaderOffsetConfig& cfg,
                             const std::vector<PrefixRule>& rules, const std::string& input_label,
                             const std::string& prefix_label) {
    InspectorReport report;
    report.input_label = input_label;
    report.prefix_label = prefix_label;
    report.offset_cfg = cfg;

    std::string offset_err;
    if (resolve_header_offset(cfg, &report.resolved_offset_nibbles, &report.offset_note, &offset_err)) {
        // resolved_offset_nibbles and offset_note are set by the call above.
    } else {
        report.resolved_offset_nibbles = 0;
        report.offset_note = offset_err;
    }

    report.records.reserve(lines.size());
    for (const GtInputLine& line : lines) {
        GtRecord rec;
        std::string parse_err;
        // parse_gt_hex fills the record even on failure; invalid records are kept for reporting.
        parse_gt_hex(line.text, &cfg, &rec, &parse_err);
        rec.line_no = line.line_no;

        if (rec.valid && !rec.digits.empty()) {
            const PrefixRule* rule = nullptr;
            if (match_longest_prefix(rules, rec.digits, &rule) && rule != nullptr) {
                rec.matched = true;
                rec.matched_prefix = rule->prefix;
                rec.route_target = rule->target;
            }
        }
        report.records.push_back(std::move(rec));
    }

    assign_duplicate_status(&report.records);
    report.findings = detect_duplicates(report.records);
    report.stats = compute_stats(report.records);
    return report;
}

}  // namespace gti
