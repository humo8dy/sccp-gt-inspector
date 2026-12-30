// main.cpp
//
// Entry point for sccp-gt-inspector: non-interactive batch mode and the
// interactive menu.

#include "cli.hpp"
#include "gt_inspector.hpp"

#if !defined(_WIN32)
#include <unistd.h>
#endif

#include <cctype>
#include <cstddef>
#include <fstream>
#include <iostream>
#include <ostream>
#include <string>
#include <vector>

namespace gti {

namespace {

constexpr int kExitOk = 0;
constexpr int kExitRuntime = 1;
constexpr std::size_t kMaxInteractiveOffsetBytes = 4096;

bool stdout_is_terminal() {
#if defined(_WIN32)
    // The classic Windows console does not interpret the ANSI colour codes this
    // tool writes, so colour output is off on Windows.
    return false;
#else
    return ::isatty(STDOUT_FILENO) == 1;
#endif
}

bool write_text_file(const std::string& path, const std::string& content, std::string* err) {
    std::ofstream file(path, std::ios::out | std::ios::trunc | std::ios::binary);
    if (!file.is_open()) {
        *err = "cannot write file: " + path;
        return false;
    }
    file << content;
    if (!file.good()) {
        *err = "write failed for file: " + path;
        return false;
    }
    file.close();
    if (file.fail()) {
        *err = "close failed for file: " + path;
        return false;
    }
    return true;
}

// Writes the main output (stdout or --output) and the optional Markdown report.
bool emit_outputs(const InspectorReport& report, const CliOptions& opts, std::string* err) {
    if (!opts.report_md_file.empty()) {
        std::string md;
        if (!render_markdown_report(&report, &opts.mermaid, &md)) {
            *err = "failed to render Markdown report";
            return false;
        }
        if (!write_text_file(opts.report_md_file, md, err)) {
            return false;
        }
    }

    const bool color = !opts.no_color && opts.output_file.empty() && stdout_is_terminal();
    std::string body;
    if (!render_export(&report, opts.format, &opts.mermaid, color, &body, err)) {
        return false;
    }
    if (opts.output_file.empty()) {
        std::cout << body;
        std::cout.flush();
        return true;
    }
    return write_text_file(opts.output_file, body, err);
}

int run_batch(const CliOptions& opts) {
    std::vector<PrefixRule> rules;
    std::vector<RoutingAuditRule> routing_rules;
    std::vector<GtInputLine> lines;
    std::string err;
    std::string prefix_label = "none";
    std::string input_label = "none";

    if (!opts.prefix_file.empty()) {
        if (!load_prefix_file(opts.prefix_file, &rules, &err)) {
            std::cerr << "error: " << err << "\n";
            return kExitRuntime;
        }
        prefix_label = opts.prefix_file;
    }
    if (!opts.routing_table_file.empty() &&
        !load_routing_audit_file(opts.routing_table_file, &routing_rules, &err)) {
        std::cerr << "error: " << err << "\n";
        return kExitRuntime;
    }

    if (opts.has_hex) {
        GtInputLine line;
        line.line_no = 1;
        line.text = opts.hex_input;
        lines.push_back(line);
        input_label = "--hex argument";
    } else if (opts.has_file) {
        if (!read_gt_file(opts.gt_file, &lines, &err)) {
            std::cerr << "error: " << err << "\n";
            return kExitRuntime;
        }
        input_label = opts.gt_file;
    }

    InspectorReport report = build_report(lines, opts.offset, rules, input_label, prefix_label);
    report.mask_identifiers = opts.mask_identifiers;
    apply_routing_audit(&report, routing_rules);
    if (!emit_outputs(report, opts, &err)) {
        std::cerr << "error: " << err << "\n";
        return kExitRuntime;
    }
    if (opts.offset.strict && report.stats.invalid > 0) {
        std::cerr << "error: strict mode: " << report.stats.invalid << " invalid record(s)\n";
        return kExitRuntime;
    }
    return kExitOk;
}

// ---------------------------------------------------------------------------
// Interactive mode
// ---------------------------------------------------------------------------

struct Session {
    CliOptions options;
    std::vector<PrefixRule> rules;
    std::vector<RoutingAuditRule> routing_rules;
    std::vector<GtInputLine> lines;
    std::string input_label = "none";
    std::string prefix_label = "none";
    InspectorReport report;
};

void rebuild(Session& session) {
    session.report = build_report(session.lines, session.options.offset, session.rules,
                                  session.input_label, session.prefix_label);
    session.report.mask_identifiers = session.options.mask_identifiers;
    apply_routing_audit(&session.report, session.routing_rules);
}

std::string trim_copy(const std::string& text) {
    return trim_text(text);
}

// Prints a prompt and reads one trimmed line. Returns false at end of input.
bool read_prompt(const std::string& prompt, std::string* out) {
    std::cout << prompt << std::flush;
    if (!std::getline(std::cin, *out)) {
        if (std::cin.bad() || !std::cin.eof()) {
            std::cin.clear();
        }
        return false;
    }
    *out = trim_copy(*out);
    return true;
}

// Uses the text after the command letter when present ("F 12"), otherwise prompts for it.
bool command_argument(const std::string& line, const std::string& prompt, std::string* out) {
    const std::string rest = (line.size() > 1) ? trim_copy(line.substr(1)) : std::string();
    if (!rest.empty()) {
        *out = rest;
        return true;
    }
    return read_prompt(prompt, out);
}

void print_menu(std::ostream& os) {
    os << "\n== sccp-gt-inspector interactive menu ==\n"
       << "  P  load prefix table         G  load GT input file\n"
       << "  A  set header offset (bytes only)\n"
       << "  M  set legacy MTP3 extraction (itu|ansi|off)\n"
       << "  C  toggle strict byte-alignment handling\n"
       << "  S  show statistics           L  list decoded records\n"
       << "  F  inspect a record by line  D  show duplicate / loop findings\n"
       << "  E  export Markdown report    R  toggle identifier masking\n"
       << "  T  load expected DPC/SSN routing audit CSV\n"
       << "  H  menu    Q  quit\n"
       << "  Note: use CLI --offset-nibbles for exact nibble offsets; --framing selects explicit framing modes.\n";
}

void print_stats(std::ostream& os, const InspectorReport& report) {
    const InspectorStats& s = report.stats;
    os << "total " << s.total << ", valid " << s.valid << ", invalid " << s.invalid << "\n"
       << "matched " << s.matched << ", unmatched " << s.unmatched << "\n"
       << "unique GT digit strings " << s.unique_digits << ", duplicate hits " << s.duplicates << "\n"
       << "digit length min " << s.min_digit_len << ", max " << s.max_digit_len << ", mean "
       << s.mean_digit_len << "\n";
}

void print_findings(std::ostream& os, const InspectorReport& report) {
    if (report.findings.empty()) {
        os << "No duplicate or loop findings.\n";
        return;
    }
    for (std::size_t i = 0; i < report.findings.size(); ++i) {
        const DuplicateFinding& f = report.findings[i];
        os << "#" << (i + 1) << "  " << (f.ping_pong ? "ping-pong " : "duplicate ")
           << (report.mask_identifiers ? mask_identifier_digits(f.gt_digits) : f.gt_digits)
           << "  x" << f.occurrences;
        if (!f.route_pair.empty()) {
            os << "  route " << f.route_pair;
        }
        os << "  -- " << f.detail << "\n";
    }
}

void print_record_detail(std::ostream& os, const GtRecord& r, bool mask_identifiers) {
    os << "Line " << r.line_no << " | valid: " << (r.valid ? "yes" : "no") << " | format: "
       << format_name(r.format) << "\n";
    os << "  raw hex       : " << (mask_identifiers ? std::string("[redacted]") : r.raw_hex) << "\n";
    os << "  header offset : " << r.header_offset_bytes << " byte(s), skipped "
       << (r.skipped_header_hex.empty() ? std::string("-") : r.skipped_header_hex) << "\n";
    if (r.mtp3.valid) {
        os << "  MTP3 (inferred): OPC " << r.mtp3.opc << ", DPC " << r.mtp3.dpc << ", SLS "
           << static_cast<unsigned>(r.mtp3.sls) << "\n";
    }
    os << "  AI " << static_cast<unsigned>(r.address_indicator) << ", GTI " << static_cast<unsigned>(r.gti)
       << ", SSN " << (r.has_ssn ? std::to_string(static_cast<unsigned>(r.ssn)) : std::string("-")) << "\n";
    if (!r.digits.empty()) {
        os << "  digits        : " << (mask_identifiers ? mask_identifier_digits(r.digits) : r.digits) << "\n";
    }
    if (r.matched) {
        const std::string prefix = mask_identifiers && r.matched_prefix.size() > 5
                                       ? mask_identifier_digits(r.matched_prefix) : r.matched_prefix;
        os << "  route         : " << r.route_target << " (prefix " << prefix << ")\n";
    }
    for (const std::string& issue : r.issues) {
        os << "  issue         : " << issue << "\n";
    }
    for (const std::string& warning : r.warnings) {
        os << "  warning       : " << warning << "\n";
    }
}

int run_interactive(const CliOptions& opts) {
    Session session;
    session.options = opts;
    std::string msg;

    if (!opts.prefix_file.empty()) {
        std::vector<PrefixRule> fresh;
        if (load_prefix_file(opts.prefix_file, &fresh, &msg)) {
            session.rules = fresh;
            session.prefix_label = opts.prefix_file;
        } else {
            std::cout << "warning: " << msg << "\n";
        }
    }
    if (!opts.routing_table_file.empty()) {
        if (load_routing_audit_file(opts.routing_table_file, &session.routing_rules, &msg)) {
            std::cout << "loaded " << session.routing_rules.size() << " routing audit rule(s)\n";
        } else {
            std::cout << "warning: " << msg << "\n";
        }
    }
    if (opts.has_hex) {
        GtInputLine line;
        line.line_no = 1;
        line.text = opts.hex_input;
        session.lines.push_back(line);
        session.input_label = "--hex argument";
    } else if (opts.has_file) {
        std::vector<GtInputLine> fresh;
        if (read_gt_file(opts.gt_file, &fresh, &msg)) {
            session.lines = fresh;
            session.input_label = opts.gt_file;
        } else {
            std::cout << "warning: " << msg << "\n";
        }
    }
    rebuild(session);

    std::cout << "sccp-gt-inspector interactive mode. Type H for the menu.\n";

    bool running = true;
    do {
        std::string line;
        if (!read_prompt("\nCommand> ", &line)) {
            std::cout << "\n";
            break;
        }
        const char cmd = line.empty() ? '\0' : static_cast<char>(std::toupper(static_cast<unsigned char>(line[0])));

        switch (cmd) {
            case 'H': {
                print_menu(std::cout);
                break;
            }
            case 'P': {
                std::string path;
                if (!command_argument(line, "Prefix table path: ", &path)) {
                    running = false;
                    break;
                }
                std::vector<PrefixRule> fresh;
                if (!load_prefix_file(path, &fresh, &msg)) {
                    std::cout << "error: " << msg << "\n";
                    break;
                }
                session.rules = fresh;
                session.prefix_label = path;
                rebuild(session);
                std::cout << "loaded " << session.rules.size() << " prefix rule(s)\n";
                break;
            }
            case 'G': {
                std::string path;
                if (!command_argument(line, "GT input file path: ", &path)) {
                    running = false;
                    break;
                }
                std::vector<GtInputLine> fresh;
                if (!read_gt_file(path, &fresh, &msg)) {
                    std::cout << "error: " << msg << "\n";
                    break;
                }
                session.lines = fresh;
                session.input_label = path;
                rebuild(session);
                std::cout << "loaded " << session.lines.size() << " input line(s)\n";
                break;
            }
            case 'A': {
                std::string text;
                if (!command_argument(line, "Header offset in bytes (0 disables): ", &text)) {
                    running = false;
                    break;
                }
                std::size_t bytes = 0;
                if (!parse_size_text(text, &bytes) || bytes > kMaxInteractiveOffsetBytes) {
                    std::cout << "error: enter a whole number from 0 to " << kMaxInteractiveOffsetBytes << "\n";
                    break;
                }
                session.options.offset.offset_nibbles = bytes * 2;
                session.options.offset.nibble_unit = false;
                rebuild(session);
                std::cout << "resolved offset: " << session.report.resolved_offset_nibbles << " nibble(s)\n";
                if (!session.report.offset_note.empty()) {
                    std::cout << "note: " << session.report.offset_note << "\n";
                }
                if (!session.report.records.empty()) {
                    const GtRecord& first = session.report.records.front();
                    std::cout << "first record skipped header: "
                              << (first.skipped_header_hex.empty() ? std::string("-") : first.skipped_header_hex)
                              << " (valid: " << (first.valid ? "yes" : "no") << ")\n";
                }
                break;
            }
            case 'M': {
                std::string text;
                if (!command_argument(line, "MTP3 mode [itu|ansi|off]: ", &text)) {
                    running = false;
                    break;
                }
                if (text == "off") {
                    session.options.offset.extract_mtp3 = false;
                } else if (text == "itu") {
                    session.options.offset.extract_mtp3 = true;
                    session.options.offset.mtp3_variant = Mtp3Variant::Itu;
                } else if (text == "ansi") {
                    session.options.offset.extract_mtp3 = true;
                    session.options.offset.mtp3_variant = Mtp3Variant::Ansi;
                } else {
                    std::cout << "error: expected itu, ansi, or off\n";
                    break;
                }
                rebuild(session);
                std::cout << "MTP3 extraction: " << (session.options.offset.extract_mtp3 ? "on" : "off")
                          << ", variant " << variant_name(session.options.offset.mtp3_variant) << "\n";
                break;
            }
            case 'C': {
                session.options.offset.strict = !session.options.offset.strict;
                rebuild(session);
                std::cout << "strict mode: " << (session.options.offset.strict ? "on" : "off") << "\n";
                break;
            }
            case 'S': {
                print_stats(std::cout, session.report);
                break;
            }
            case 'L': {
                std::string table;
                if (render_table(&session.report, stdout_is_terminal(), &table)) {
                    std::cout << table;
                }
                break;
            }
            case 'F': {
                std::string text;
                if (!command_argument(line, "Record line number: ", &text)) {
                    running = false;
                    break;
                }
                std::size_t wanted = 0;
                if (!parse_size_text(text, &wanted)) {
                    std::cout << "error: enter a line number\n";
                    break;
                }
                bool found = false;
                for (const GtRecord& r : session.report.records) {
                    if (r.line_no == wanted) {
                        print_record_detail(std::cout, r, session.report.mask_identifiers);
                        found = true;
                        break;
                    }
                }
                if (!found) {
                    std::cout << "no record on line " << wanted << "\n";
                }
                break;
            }
            case 'D': {
                print_findings(std::cout, session.report);
                break;
            }
            case 'E': {
                std::string path;
                if (!command_argument(line, "Markdown output path: ", &path)) {
                    running = false;
                    break;
                }
                std::string md;
                std::string err;
                if (!render_markdown_report(&session.report, &session.options.mermaid, &md) ||
                    !write_text_file(path, md, &err)) {
                    std::cout << "error: " << (err.empty() ? "failed to render report" : err) << "\n";
                    break;
                }
                std::cout << "report written to " << path << "\n";
                break;
            }
            case 'T': {
                std::string path;
                if (!command_argument(line, "Routing audit CSV path: ", &path)) {
                    running = false;
                    break;
                }
                std::vector<RoutingAuditRule> fresh;
                if (!load_routing_audit_file(path, &fresh, &msg)) {
                    std::cout << "error: " << msg << "\n";
                    break;
                }
                session.routing_rules = fresh;
                rebuild(session);
                std::cout << "loaded " << fresh.size() << " routing audit rule(s)\n";
                break;
            }
            case 'R': {
                session.options.mask_identifiers = !session.options.mask_identifiers;
                rebuild(session);
                std::cout << "Identifier masking: "
                          << (session.options.mask_identifiers ? "on" : "off") << "\n";
                break;
            }
            case 'Q': {
                running = false;
                break;
            }
            case '\0': {
                break;
            }
            default: {
                std::cout << "unknown command; type H for the menu\n";
                break;
            }
        }
    } while (running);

    std::cout << "bye\n";
    return kExitOk;
}

}  // namespace

}  // namespace gti

int main(int argc, char** argv) {
    gti::CliOptions opts;
    std::string err;
    const gti::CliStatus status = gti::parse_cli(argc, argv, &opts, &err);
    if (status == gti::CliStatus::Version) {
        std::cout << gti::kToolName << " " << gti::kToolVersion << "\n";
        return 0;
    }
    if (status == gti::CliStatus::Help) {
        gti::print_usage(std::cout);
        return 0;
    }
    if (status == gti::CliStatus::UsageError) {
        std::cerr << "error: " << err << "\n\n";
        gti::print_usage(std::cerr);
        return 2;
    }
    if (opts.interactive) {
        return gti::run_interactive(opts);
    }
    return gti::run_batch(opts);
}
