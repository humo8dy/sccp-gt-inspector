// gui_server.hpp
//
// Optional localhost web GUI for sccp-gt-inspector (built by `make gui`).
//
// Security boundary:
//   * listens on 127.0.0.1 only; there is no host option
//   * every request must send a Host header naming 127.0.0.1 or localhost on the
//     bound port, which blocks DNS-rebinding pages
//   * POST /api/analyze requires the per-run token in the X-GUI-Token header. The
//     token is printed to the terminal as a URL fragment, so it is never sent by
//     the index page and other local users cannot read it from the server
//   * a request that carries an Origin header must name this GUI's origin
//   * the server never opens paths on behalf of the browser: pasted or uploaded
//     text arrives in the request body and is parsed by the core library
//   * no outbound network access; the optional mermaid.min.js is read from a path
//     the operator passes on the command line
//   * request head, body, record count, line length, and field count are capped
//   * responses carry a restrictive Content-Security-Policy and no-store caching
//
// Use with synthetic or sanitized data only.

#ifndef SCCP_GT_INSPECTOR_GUI_SERVER_HPP
#define SCCP_GT_INSPECTOR_GUI_SERVER_HPP

#include <cstddef>
#include <cstdint>
#include <map>
#include <string>

namespace gti::gui {

constexpr std::size_t kMaxRequestHeadBytes = 16 * 1024;
constexpr std::size_t kMaxRequestBodyBytes = 4 * 1024 * 1024;
constexpr std::size_t kMaxFormFields = 32;
constexpr std::size_t kMaxHexLineChars = 8192;
constexpr std::size_t kMaxRecordLines = 10000;
constexpr std::size_t kMaxPrefixCsvBytes = 256 * 1024;
constexpr std::size_t kMaxMermaidJsBytes = 8 * 1024 * 1024;
constexpr std::size_t kMaxHeaderOffsetBytes = 4096;
constexpr std::size_t kMaxSocketIdleSeconds = 5;

struct GuiOptions {
    std::uint16_t port = 0;           // 0 selects an ephemeral port
    std::string mermaid_js_path;      // optional local mermaid.min.js, served at /vendor/mermaid.min.js
};

struct HttpRequest {
    std::string method;
    std::string path;                                  // request target without the query string
    std::map<std::string, std::string> headers;        // lower-case header names
    std::string body;
};

struct HttpResponse {
    int status = 200;
    std::string content_type;
    std::string body;
    std::string allow;                                 // filled for 405 responses
};

struct GuiState {
    std::uint16_t port = 0;                            // bound port, used for Host and Origin checks
    std::string token;                                 // per-run session token
    std::string index_html;                            // rendered index page
    std::string mermaid_js;                            // contents of the optional Mermaid bundle
    bool mermaid_available = false;
};

// Parses the request line and headers (without the final blank line).
bool parse_request_head(const std::string& head, HttpRequest* out, std::string* err_msg);

// Percent-decoding for application/x-www-form-urlencoded values ('+' becomes a space).
bool url_decode_component(const std::string& in, std::string* out);

bool parse_form_urlencoded(const std::string& body, std::map<std::string, std::string>* out,
                           std::string* err_msg);

bool host_header_allowed(const HttpRequest& req, std::uint16_t port);

std::string render_index_html(bool mermaid_available);

// Routes one request. Pure: no sockets, so it is shared by the server and the tests.
HttpResponse handle_request(const HttpRequest& req, const GuiState& state);

std::string serialize_response(const HttpResponse& res);

// Builds the session state, binds 127.0.0.1, prints the URL with the token in its
// fragment, and serves connections until the process is stopped.
bool run_gui_server(const GuiOptions& opts, std::string* err_msg);

}  // namespace gti::gui

#endif  // SCCP_GT_INSPECTOR_GUI_SERVER_HPP
