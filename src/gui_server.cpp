// gui_server.cpp
//
// Localhost HTTP front end for sccp-gt-inspector. Request routing and the security
// checks are pure functions (handle_request and friends), so the unit tests drive
// the same code path the socket loop uses. Analysis calls the core library directly:
// read_gt_stream, parse_prefix_csv, build_report, render_json, and
// render_markdown_report. No parser logic is duplicated here.
//
// The socket loop is deliberately small: one request per connection, Connection:
// close, a 5 second idle timeout, and a single listener thread.

#include "gui_server.hpp"

#include "cli.hpp"
#include "gt_inspector.hpp"
#include "gui_assets.hpp"

#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <sys/types.h>
#include <unistd.h>

#include <cctype>
#include <cerrno>
#include <cstdint>
#include <cstring>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <random>
#include <sstream>
#include <system_error>
#include <vector>

namespace gti::gui {

namespace {

const char kFormContentType[] = "application/x-www-form-urlencoded";

// Scripts and styles come only from this origin. style-src allows inline styles
// because Mermaid writes style attributes into the SVGs it draws.
const char kContentSecurityPolicy[] =
    "default-src 'none'; script-src 'self'; style-src 'self' 'unsafe-inline'; "
    "img-src 'self' data: blob:; connect-src 'self'; font-src 'none'; object-src 'none'; "
    "base-uri 'none'; form-action 'none'; frame-ancestors 'none'";

void set_err(std::string* err, const std::string& msg) {
    if (err != nullptr) {
        *err = msg;
    }
}

std::string to_lower(std::string text) {
    for (char& c : text) {
        c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    }
    return text;
}

int hex_digit_value(char c) {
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

// Compares tokens without an early exit on the first differing byte.
bool constant_time_equal(const std::string& a, const std::string& b) {
    if (a.size() != b.size()) {
        return false;
    }
    unsigned char diff = 0;
    for (std::size_t i = 0; i < a.size(); ++i) {
        diff = static_cast<unsigned char>(diff | static_cast<unsigned char>(a[i] ^ b[i]));
    }
    return diff == 0;
}

std::string replace_all(std::string text, const std::string& from, const std::string& to) {
    std::size_t pos = 0;
    while ((pos = text.find(from, pos)) != std::string::npos) {
        text.replace(pos, from.size(), to);
        pos += to.size();
    }
    return text;
}

const char* status_text(int status) {
    switch (status) {
        case 200: return "OK";
        case 400: return "Bad Request";
        case 403: return "Forbidden";
        case 404: return "Not Found";
        case 405: return "Method Not Allowed";
        case 411: return "Length Required";
        case 413: return "Payload Too Large";
        case 415: return "Unsupported Media Type";
        case 431: return "Request Header Fields Too Large";
        case 500: return "Internal Server Error";
        case 501: return "Not Implemented";
        default: return "Error";
    }
}

HttpResponse text_response(int status, const std::string& content_type, const std::string& body) {
    HttpResponse res;
    res.status = status;
    res.content_type = content_type;
    res.body = body;
    return res;
}

HttpResponse json_error(int status, const std::string& message) {
    return text_response(status, "application/json; charset=utf-8",
                         "{\"ok\":false,\"error\":" + json_string_literal(message) + "}\n");
}

bool origin_is_this_gui(const std::string& origin, std::uint16_t port) {
    const std::string p = std::to_string(port);
    return origin == "http://127.0.0.1:" + p || origin == "http://localhost:" + p;
}

// Random 128-bit token rendered as 32 lower-case hex digits.
std::string make_token() {
    std::random_device rd;
    static const char kHex[] = "0123456789abcdef";
    std::string token;
    token.reserve(32);
    for (int word = 0; word < 4; ++word) {
        const std::uint32_t value = rd();
        for (int shift = 28; shift >= 0; shift -= 4) {
            token.push_back(kHex[(value >> shift) & 0x0F]);
        }
    }
    return token;
}

// Printable copy of client-supplied text for the terminal log.
std::string log_safe(const std::string& text) {
    std::string out;
    for (std::size_t i = 0; i < text.size() && i < 200; ++i) {
        const unsigned char c = static_cast<unsigned char>(text[i]);
        out.push_back((c >= 0x20 && c < 0x7F) ? static_cast<char>(c) : '?');
    }
    return out;
}

std::string form_field(const std::map<std::string, std::string>& form, const std::string& key,
                       const std::string& fallback) {
    const auto it = form.find(key);
    return it == form.end() ? fallback : it->second;
}

// Runs the same core pipeline as the CLI and returns the JSON envelope for the page.
HttpResponse analyze_form(const std::map<std::string, std::string>& form) {
    const std::string hex_text = form_field(form, "hex", "");
    if (trim_text(hex_text).empty()) {
        return json_error(400, "paste or load at least one hex record");
    }

    std::string err;
    std::vector<GtInputLine> lines;
    std::istringstream hex_stream(hex_text);
    if (!read_gt_stream(hex_stream, &lines, &err)) {
        return json_error(400, err);
    }
    if (lines.empty()) {
        return json_error(400, "no records remain after removing blank lines and # comments");
    }
    if (lines.size() > kMaxRecordLines) {
        return json_error(400, "too many records; the GUI accepts up to " + std::to_string(kMaxRecordLines));
    }
    for (const GtInputLine& line : lines) {
        if (line.text.size() > kMaxHexLineChars) {
            return json_error(400, "line " + std::to_string(line.line_no) + " is longer than " +
                                       std::to_string(kMaxHexLineChars) + " characters");
        }
    }

    HeaderOffsetConfig cfg;
    const std::string unit = form_field(form, "offset_unit", "bytes");
    const std::string offset_text = trim_text(form_field(form, "offset_value", "0"));
    std::size_t offset_value = 0;
    if (!offset_text.empty() && !parse_size_text(offset_text, &offset_value)) {
        return json_error(400, "header offset must be a whole number");
    }
    if (unit == "bytes") {
        if (offset_value > kMaxHeaderOffsetBytes) {
            return json_error(400, "header offset in bytes must be from 0 to 4096");
        }
        cfg.offset_nibbles = offset_value * 2;
        cfg.nibble_unit = false;
    } else if (unit == "nibbles") {
        if (offset_value > kMaxHeaderOffsetBytes * 2) {
            return json_error(400, "header offset in nibbles must be from 0 to 8192");
        }
        cfg.offset_nibbles = offset_value;
        cfg.nibble_unit = true;
    } else {
        return json_error(400, "offset unit must be bytes or nibbles");
    }

    // v1.0.1: "framing" selects the input framing. Older clients send mtp3=off|itu|ansi,
    // which means legacy framing with an optional MTP3 label from the skipped header.
    const std::string framing_text = trim_text(form_field(form, "framing", ""));
    if (!framing_text.empty()) {
        if (!parse_framing_name(framing_text, &cfg.framing)) {
            return json_error(400, "framing must be auto, raw, mtp3-itu, mtp3-ansi, or legacy");
        }
        if (cfg.framing == FramingMode::Mtp3Itu) {
            cfg.mtp3_variant = Mtp3Variant::Itu;
        } else if (cfg.framing == FramingMode::Mtp3Ansi) {
            cfg.mtp3_variant = Mtp3Variant::Ansi;
        }
    } else {
        const std::string mtp3 = form_field(form, "mtp3", "off");
        if (mtp3 == "off") {
            cfg.extract_mtp3 = false;
        } else if (mtp3 == "itu" || mtp3 == "ansi") {
            cfg.extract_mtp3 = true;
            cfg.mtp3_variant = (mtp3 == "ansi") ? Mtp3Variant::Ansi : Mtp3Variant::Itu;
        } else {
            return json_error(400, "MTP3 label must be off, itu, or ansi");
        }
    }
    cfg.strict = (form_field(form, "strict", "") == "1");
    const std::string mask_value = form_field(form, "mask_identifiers", "0");
    if (mask_value != "0" && mask_value != "1") {
        return json_error(400, "mask_identifiers must be 0 or 1");
    }

    MermaidOptions mermaid;
    const std::string style = form_field(form, "mermaid_style", "both");
    if (style == "flow") {
        mermaid.style = MermaidStyle::Flow;
    } else if (style == "sequence") {
        mermaid.style = MermaidStyle::Sequence;
    } else if (style == "both") {
        mermaid.style = MermaidStyle::Both;
    } else {
        return json_error(400, "diagram style must be flow, sequence, or both");
    }

    std::vector<PrefixRule> rules;
    std::string prefix_label = "none";
    const std::string prefix_text = form_field(form, "prefix", "");
    if (!trim_text(prefix_text).empty()) {
        if (prefix_text.size() > kMaxPrefixCsvBytes) {
            return json_error(400, "prefix table is larger than 256 KiB");
        }
        std::istringstream prefix_stream(prefix_text);
        if (!parse_prefix_csv(prefix_stream, &rules, &err)) {
            return json_error(400, "prefix table: " + err);
        }
        prefix_label = "pasted prefix table (" + std::to_string(rules.size()) + " rule(s))";
    }

    InspectorReport report = build_report(lines, cfg, rules, "pasted input", prefix_label);
    report.mask_identifiers = (mask_value == "1");
    std::string report_json;
    std::string markdown;
    if (!render_json(&report, &report_json) || !render_markdown_report(&report, &mermaid, &markdown)) {
        return json_error(500, "report rendering failed");
    }
    return text_response(200, "application/json; charset=utf-8",
                         "{\"ok\":true,\"mermaid_style\":" +
                             json_string_literal(mermaid_style_name(mermaid.style)) +
                             ",\"report\":" + report_json +
                             ",\"markdown\":" + json_string_literal(markdown) + "}\n");
}

bool load_mermaid_bundle(const std::string& path, std::string* out, std::string* err_msg) {
    std::error_code ec;
    const std::uintmax_t size = std::filesystem::file_size(path, ec);
    if (ec) {
        set_err(err_msg, "cannot read Mermaid bundle '" + path + "': " + ec.message());
        return false;
    }
    if (size == 0 || size > kMaxMermaidJsBytes) {
        set_err(err_msg, "Mermaid bundle must be non-empty and at most 8 MiB");
        return false;
    }
    std::ifstream file(path, std::ios::binary);
    if (!file) {
        set_err(err_msg, "cannot open Mermaid bundle '" + path + "'");
        return false;
    }
    std::ostringstream content;
    content << file.rdbuf();
    *out = content.str();
    return true;
}

bool send_all(int fd, const std::string& data) {
    std::size_t sent = 0;
    while (sent < data.size()) {
        const ssize_t n = ::send(fd, data.data() + sent, data.size() - sent, MSG_NOSIGNAL);
        if (n < 0) {
            if (errno == EINTR) {
                continue;
            }
            return false;
        }
        sent += static_cast<std::size_t>(n);
    }
    return true;
}

bool recv_some(int fd, std::string* buf) {
    char chunk[4096];
    for (;;) {
        const ssize_t n = ::recv(fd, chunk, sizeof chunk, 0);
        if (n < 0 && errno == EINTR) {
            continue;
        }
        if (n <= 0) {
            return false;
        }
        buf->append(chunk, static_cast<std::size_t>(n));
        return true;
    }
}

// Reads one request, routes it, writes the response, and closes the connection.
void serve_connection(int fd, const GuiState& state) {
    timeval timeout{};
    timeout.tv_sec = static_cast<time_t>(kMaxSocketIdleSeconds);
    ::setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &timeout, sizeof timeout);
    ::setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, &timeout, sizeof timeout);

    auto finish = [fd](const HttpResponse& res) {
        send_all(fd, serialize_response(res));
        ::close(fd);
    };

    std::string buf;
    std::size_t head_end = std::string::npos;
    while ((head_end = buf.find("\r\n\r\n")) == std::string::npos) {
        if (buf.size() > kMaxRequestHeadBytes) {
            finish(json_error(431, "request head is too large"));
            return;
        }
        if (!recv_some(fd, &buf)) {
            ::close(fd);
            return;
        }
    }

    HttpRequest req;
    std::string err;
    if (!parse_request_head(buf.substr(0, head_end), &req, &err)) {
        finish(json_error(400, err));
        return;
    }

    std::string body = buf.substr(head_end + 4);
    if (req.method == "POST") {
        if (req.headers.count("transfer-encoding") != 0) {
            finish(json_error(501, "chunked request bodies are not supported"));
            return;
        }
        const auto length_header = req.headers.find("content-length");
        if (length_header == req.headers.end()) {
            finish(json_error(411, "Content-Length is required"));
            return;
        }
        std::size_t length = 0;
        if (!parse_size_text(length_header->second, &length)) {
            finish(json_error(400, "Content-Length must be a whole number"));
            return;
        }
        if (length > kMaxRequestBodyBytes) {
            finish(json_error(413, "request body is larger than 4 MiB"));
            return;
        }
        while (body.size() < length) {
            if (!recv_some(fd, &body)) {
                finish(json_error(400, "request body ended early"));
                return;
            }
        }
        body.resize(length);
    }
    req.body = body;

    const HttpResponse res = handle_request(req, state);
    const std::string method = (req.method == "GET" || req.method == "POST") ? req.method : std::string("other");
    std::cerr << "gui: " << method << " " << log_safe(req.path) << " -> " << res.status << "\n";
    finish(res);
}

}  // namespace

bool url_decode_component(const std::string& in, std::string* out) {
    if (out == nullptr) {
        return false;
    }
    out->clear();
    out->reserve(in.size());
    for (std::size_t i = 0; i < in.size(); ++i) {
        const char c = in[i];
        if (c == '+') {
            out->push_back(' ');
        } else if (c == '%') {
            if (i + 2 >= in.size()) {
                return false;
            }
            const int hi = hex_digit_value(in[i + 1]);
            const int lo = hex_digit_value(in[i + 2]);
            if (hi < 0 || lo < 0) {
                return false;
            }
            out->push_back(static_cast<char>((hi << 4) | lo));
            i += 2;
        } else {
            out->push_back(c);
        }
    }
    return true;
}

bool parse_form_urlencoded(const std::string& body, std::map<std::string, std::string>* out,
                           std::string* err_msg) {
    if (out == nullptr) {
        return false;
    }
    out->clear();
    std::size_t fields = 0;
    std::size_t start = 0;
    while (start < body.size()) {
        std::size_t amp = body.find('&', start);
        if (amp == std::string::npos) {
            amp = body.size();
        }
        const std::string part = body.substr(start, amp - start);
        start = amp + 1;
        if (part.empty()) {
            continue;
        }
        if (++fields > kMaxFormFields) {
            set_err(err_msg, "too many form fields");
            return false;
        }
        const std::size_t eq = part.find('=');
        const std::string raw_key = (eq == std::string::npos) ? part : part.substr(0, eq);
        const std::string raw_value = (eq == std::string::npos) ? std::string() : part.substr(eq + 1);
        std::string key;
        std::string value;
        if (!url_decode_component(raw_key, &key) || !url_decode_component(raw_value, &value)) {
            set_err(err_msg, "malformed percent-encoding in form data");
            return false;
        }
        if (!key.empty()) {
            (*out)[key] = value;
        }
    }
    return true;
}

bool parse_request_head(const std::string& head, HttpRequest* out, std::string* err_msg) {
    if (out == nullptr) {
        return false;
    }
    *out = HttpRequest{};
    std::istringstream in(head);
    std::string line;
    if (!std::getline(in, line)) {
        set_err(err_msg, "empty request");
        return false;
    }
    if (!line.empty() && line.back() == '\r') {
        line.pop_back();
    }

    std::istringstream request_line(line);
    std::string target;
    std::string version;
    request_line >> out->method >> target >> version;
    if (out->method.empty() || target.empty() || version.empty()) {
        set_err(err_msg, "malformed request line");
        return false;
    }
    if (version != "HTTP/1.1" && version != "HTTP/1.0") {
        set_err(err_msg, "unsupported HTTP version");
        return false;
    }
    if (target.front() != '/') {
        set_err(err_msg, "only origin-form request targets are supported");
        return false;
    }
    const std::size_t query = target.find('?');
    out->path = (query == std::string::npos) ? target : target.substr(0, query);

    std::size_t count = 0;
    while (std::getline(in, line)) {
        if (!line.empty() && line.back() == '\r') {
            line.pop_back();
        }
        if (line.empty()) {
            continue;
        }
        if (++count > 64) {
            set_err(err_msg, "too many request headers");
            return false;
        }
        const std::size_t colon = line.find(':');
        if (colon == std::string::npos || colon == 0) {
            set_err(err_msg, "malformed header line");
            return false;
        }
        const std::string name = to_lower(trim_text(line.substr(0, colon)));
        const std::string value = trim_text(line.substr(colon + 1));
        const bool singular = (name == "host" || name == "content-length" || name == "origin" ||
                               name == "x-gui-token");
        if (singular && out->headers.count(name) != 0) {
            set_err(err_msg, "duplicate " + name + " header");
            return false;
        }
        out->headers[name] = value;
    }
    return true;
}

bool host_header_allowed(const HttpRequest& req, std::uint16_t port) {
    const auto it = req.headers.find("host");
    if (it == req.headers.end()) {
        return false;
    }
    const std::string p = std::to_string(port);
    return it->second == "127.0.0.1:" + p || it->second == "localhost:" + p;
}

std::string render_index_html(bool mermaid_available) {
    std::string html = kIndexHtmlTemplate;
    html = replace_all(html, "__GUI_MERMAID_SCRIPT__",
                       mermaid_available ? "<script src=\"/vendor/mermaid.min.js\"></script>" : "");
    html = replace_all(html, "__GUI_MERMAID__", mermaid_available ? "1" : "0");
    return html;
}

HttpResponse handle_request(const HttpRequest& req, const GuiState& state) {
    if (!host_header_allowed(req, state.port)) {
        return json_error(403, "Host header must name 127.0.0.1 or localhost on this port");
    }

    if (req.method == "GET") {
        if (req.path == "/") {
            return text_response(200, "text/html; charset=utf-8", state.index_html);
        }
        if (req.path == "/app.js") {
            return text_response(200, "text/javascript; charset=utf-8", kAppJs);
        }
        if (req.path == "/app.css") {
            return text_response(200, "text/css; charset=utf-8", kAppCss);
        }
        if (req.path == "/vendor/mermaid.min.js") {
            if (!state.mermaid_available) {
                return json_error(404, "Mermaid renderer was not configured (start with --mermaid-js PATH)");
            }
            return text_response(200, "text/javascript; charset=utf-8", state.mermaid_js);
        }
        return json_error(404, "not found");
    }

    if (req.method == "POST") {
        if (req.path != "/api/analyze") {
            return json_error(404, "not found");
        }
        const auto origin = req.headers.find("origin");
        if (origin != req.headers.end() && !origin_is_this_gui(origin->second, state.port)) {
            return json_error(403, "cross-origin request refused");
        }
        const auto token = req.headers.find("x-gui-token");
        if (token == req.headers.end() || !constant_time_equal(token->second, state.token)) {
            return json_error(403, "missing or invalid session token; reopen the URL printed by sccp-gt-gui");
        }
        const auto type = req.headers.find("content-type");
        if (type == req.headers.end() || to_lower(type->second).rfind(kFormContentType, 0) != 0) {
            return json_error(415, "expected application/x-www-form-urlencoded");
        }
        std::map<std::string, std::string> form;
        std::string err;
        if (!parse_form_urlencoded(req.body, &form, &err)) {
            return json_error(400, err);
        }
        return analyze_form(form);
    }

    HttpResponse res = json_error(405, "method not allowed");
    res.allow = "GET, POST";
    return res;
}

std::string serialize_response(const HttpResponse& res) {
    std::ostringstream os;
    os << "HTTP/1.1 " << res.status << " " << status_text(res.status) << "\r\n"
       << "Content-Type: " << res.content_type << "\r\n"
       << "Content-Length: " << res.body.size() << "\r\n"
       << "Connection: close\r\n"
       << "Cache-Control: no-store\r\n"
       << "X-Content-Type-Options: nosniff\r\n"
       << "Referrer-Policy: no-referrer\r\n"
       << "Cross-Origin-Resource-Policy: same-origin\r\n"
       << "Content-Security-Policy: " << kContentSecurityPolicy << "\r\n";
    if (!res.allow.empty()) {
        os << "Allow: " << res.allow << "\r\n";
    }
    os << "\r\n" << res.body;
    return os.str();
}

bool run_gui_server(const GuiOptions& opts, std::string* err_msg) {
    GuiState state;
    state.token = make_token();

    std::string err;
    if (!opts.mermaid_js_path.empty()) {
        if (!load_mermaid_bundle(opts.mermaid_js_path, &state.mermaid_js, &err)) {
            set_err(err_msg, err);
            return false;
        }
        state.mermaid_available = true;
    }
    state.index_html = render_index_html(state.mermaid_available);

    const int listener = ::socket(AF_INET, SOCK_STREAM, 0);
    if (listener < 0) {
        set_err(err_msg, std::string("socket: ") + std::strerror(errno));
        return false;
    }
    const int reuse = 1;
    ::setsockopt(listener, SOL_SOCKET, SO_REUSEADDR, &reuse, sizeof reuse);

    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_port = htons(opts.port);
    addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    if (::bind(listener, reinterpret_cast<sockaddr*>(&addr), sizeof addr) != 0) {
        set_err(err_msg, "cannot bind 127.0.0.1:" + std::to_string(opts.port) + ": " + std::strerror(errno));
        ::close(listener);
        return false;
    }
    if (::listen(listener, 16) != 0) {
        set_err(err_msg, std::string("listen: ") + std::strerror(errno));
        ::close(listener);
        return false;
    }
    socklen_t addr_len = sizeof addr;
    if (::getsockname(listener, reinterpret_cast<sockaddr*>(&addr), &addr_len) != 0) {
        set_err(err_msg, std::string("getsockname: ") + std::strerror(errno));
        ::close(listener);
        return false;
    }
    state.port = ntohs(addr.sin_port);

    std::cout << "sccp-gt-gui listening on 127.0.0.1:" << state.port << "\n"
              << "open: http://127.0.0.1:" << state.port << "/#token=" << state.token << "\n"
              << "Keep this URL private. Press Ctrl-C to stop.\n";
    if (!state.mermaid_available) {
        std::cout << "Diagram rendering is off; start with --mermaid-js PATH to enable it.\n";
    }
    std::cout << std::flush;

    for (;;) {
        const int client = ::accept(listener, nullptr, nullptr);
        if (client < 0) {
            if (errno == EINTR || errno == ECONNABORTED) {
                continue;
            }
            set_err(err_msg, std::string("accept: ") + std::strerror(errno));
            ::close(listener);
            return false;
        }
        serve_connection(client, state);
    }
}

}  // namespace gti::gui
