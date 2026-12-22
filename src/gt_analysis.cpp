// gt_analysis.cpp
//
// Analysis layer: statistics, duplicate and loop detection, and report assembly.

#include "gt_inspector.hpp"

#include <algorithm>
#include <map>
#include <string>
#include <utility>
#include <vector>

namespace gti {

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

        // Repeated GT and route pair.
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
    if (!resolve_header_offset(cfg, &report.resolved_offset_bytes, &report.offset_note, &offset_err)) {
        report.resolved_offset_bytes = 0;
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

    report.findings = detect_duplicates(report.records);
    report.stats = compute_stats(report.records);
    return report;
}

}  // namespace gti
