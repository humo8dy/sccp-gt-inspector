// test_gui.cpp
//
// Unit tests for the optional GUI request layer. No sockets are used: requests are
// built in memory and passed to handle_request, the same routing code the server
// uses. Run with `make gui-test`.

#include "gt_inspector.hpp"
#include "gui_server.hpp"

#include <iostream>
#include <map>
#include <string>

namespace {

int g_checks = 0;
int g_failures = 0;

#define EXPECT_TRUE(expr)                                                   \
    do {                                                                    \
        ++g_checks;                                                         \
        if (!(expr)) {                                                      \
            ++g_failures;                                                   \
            std::cerr << __FILE__ << ":" << __LINE__                        \
                      << ": expectation failed: " #expr "\n";               \
        }                                                                   \
    } while (0)

using namespace gti;
using namespace gti::gui;

const std::string kToken = "0123456789abcdef0123456789abcdef";
const std::string kHost = "127.0.0.1:18080";
const std::size_t kNpos = std::string::npos;

GuiState make_state(bool mermaid) {
    GuiState state;
    state.port = 18080;
    state.token = kToken;
    state.mermaid_available = mermaid;
    state.mermaid_js = mermaid ? "/* stub bundle */" : std::string();
    state.index_html = render_index_html(mermaid);
    return state;
}

HttpRequest get_request(const std::string& path) {
    HttpRequest req;
    req.method = "GET";
    req.path = path;
    req.headers["host"] = kHost;
    return req;
}

HttpRequest post_request(const std::string& form_body) {
    HttpRequest req;
    req.method = "POST";
    req.path = "/api/analyze";
    req.headers["host"] = kHost;
    req.headers["content-type"] = "application/x-www-form-urlencoded";
    req.headers["x-gui-token"] = kToken;
    req.body = form_body;
    return req;
}

// The sample record used in the CLI docs: GTI 4, 12 digits, OPC 1025, DPC 2050.
const char kSampleForm[] =
    "hex=02+48+00+51+12+06+00+12+08+99+09+10+21+32+43"
    "&offset_unit=bytes&offset_value=4&mtp3=itu&mermaid_style=both";

void test_url_and_form_parsing() {
    std::string out;
    EXPECT_TRUE(url_decode_component("a+b%2Fc%3D", &out) && out == "a b/c=");
    EXPECT_TRUE(!url_decode_component("abc%2", &out));
    EXPECT_TRUE(!url_decode_component("%zz", &out));

    std::map<std::string, std::string> form;
    std::string err;
    EXPECT_TRUE(parse_form_urlencoded("hex=02+48&offset_value=4&empty=", &form, &err));
    EXPECT_TRUE(form["hex"] == "02 48");
    EXPECT_TRUE(form["offset_value"] == "4");
    EXPECT_TRUE(form.count("empty") == 1 && form["empty"].empty());

    std::string many;
    for (int i = 0; i < 40; ++i) {
        many += "k" + std::to_string(i) + "=1&";
    }
    EXPECT_TRUE(!parse_form_urlencoded(many, &form, &err));
    EXPECT_TRUE(err.find("too many") != kNpos);
    EXPECT_TRUE(!parse_form_urlencoded("hex=%ZZ", &form, &err));
}

void test_request_head_parsing() {
    HttpRequest req;
    std::string err;
    EXPECT_TRUE(parse_request_head("GET /app.js?v=1 HTTP/1.1\r\nHost: 127.0.0.1:18080\r\nX-Test:  v \r\n",
                                   &req, &err));
    EXPECT_TRUE(req.method == "GET");
    EXPECT_TRUE(req.path == "/app.js");
    EXPECT_TRUE(req.headers["host"] == "127.0.0.1:18080");
    EXPECT_TRUE(req.headers["x-test"] == "v");

    EXPECT_TRUE(!parse_request_head("GET\r\n", &req, &err));
    EXPECT_TRUE(!parse_request_head("GET / HTTP/2.0\r\n", &req, &err));
    EXPECT_TRUE(!parse_request_head("GET relative HTTP/1.1\r\n", &req, &err));
    EXPECT_TRUE(!parse_request_head("GET / HTTP/1.1\r\nBadHeader\r\n", &req, &err));
    EXPECT_TRUE(!parse_request_head("POST / HTTP/1.1\r\nContent-Length: 1\r\nContent-Length: 2\r\n", &req, &err));
    EXPECT_TRUE(err.find("duplicate") != kNpos);
}

void test_host_and_routing() {
    GuiState state = make_state(false);
    HttpRequest req = get_request("/");

    EXPECT_TRUE(handle_request(req, state).status == 200);

    req.headers["host"] = "localhost:18080";
    EXPECT_TRUE(handle_request(req, state).status == 200);

    req.headers["host"] = "evil.example:18080";
    EXPECT_TRUE(handle_request(req, state).status == 403);

    req.headers["host"] = "127.0.0.1:9999";
    EXPECT_TRUE(handle_request(req, state).status == 403);

    req.headers.erase("host");
    EXPECT_TRUE(handle_request(req, state).status == 403);

    req = get_request("/nope");
    EXPECT_TRUE(handle_request(req, state).status == 404);

    req = get_request("/vendor/mermaid.min.js");
    EXPECT_TRUE(handle_request(req, state).status == 404);

    GuiState with_mermaid = make_state(true);
    HttpResponse bundle = handle_request(req, with_mermaid);
    EXPECT_TRUE(bundle.status == 200);
    EXPECT_TRUE(bundle.body == "/* stub bundle */");

    HttpRequest put = get_request("/");
    put.method = "PUT";
    HttpResponse refused = handle_request(put, state);
    EXPECT_TRUE(refused.status == 405);
    EXPECT_TRUE(refused.allow == "GET, POST");
}

void test_index_and_assets() {
    const std::string with = render_index_html(true);
    const std::string without = render_index_html(false);

    EXPECT_TRUE(with.find("/vendor/mermaid.min.js") != kNpos);
    EXPECT_TRUE(without.find("/vendor/mermaid.min.js") == kNpos);
    EXPECT_TRUE(with.find("__GUI_") == kNpos && without.find("__GUI_") == kNpos);
    EXPECT_TRUE(with.find("content=\"1\"") != kNpos);
    EXPECT_TRUE(without.find("content=\"0\"") != kNpos);

    // No inline scripts or handlers: the page must work under script-src 'self'.
    EXPECT_TRUE(with.find("<script>") == kNpos);
    EXPECT_TRUE(with.find("onclick") == kNpos);

    // The session token must never appear in the index page.
    EXPECT_TRUE(with.find(kToken) == kNpos);

    GuiState state = make_state(false);
    HttpResponse page = handle_request(get_request("/"), state);
    EXPECT_TRUE(page.body.find(kToken) == kNpos);
    EXPECT_TRUE(page.content_type.find("text/html") == 0);
}

void test_post_security_checks() {
    GuiState state = make_state(false);
    HttpRequest ok = post_request(kSampleForm);
    HttpResponse res = handle_request(ok, state);
    EXPECT_TRUE(res.status == 200);
    EXPECT_TRUE(res.body.find("\"ok\":true") != kNpos);

    HttpRequest no_token = ok;
    no_token.headers.erase("x-gui-token");
    EXPECT_TRUE(handle_request(no_token, state).status == 403);

    HttpRequest wrong_token = ok;
    wrong_token.headers["x-gui-token"] = "deadbeefdeadbeefdeadbeefdeadbeef";
    EXPECT_TRUE(handle_request(wrong_token, state).status == 403);

    HttpRequest short_token = ok;
    short_token.headers["x-gui-token"] = "0123";
    EXPECT_TRUE(handle_request(short_token, state).status == 403);

    HttpRequest cross_origin = ok;
    cross_origin.headers["origin"] = "https://attacker.example";
    EXPECT_TRUE(handle_request(cross_origin, state).status == 403);

    HttpRequest same_origin = ok;
    same_origin.headers["origin"] = "http://127.0.0.1:18080";
    EXPECT_TRUE(handle_request(same_origin, state).status == 200);

    HttpRequest bad_host = ok;
    bad_host.headers["host"] = "evil.example:18080";
    EXPECT_TRUE(handle_request(bad_host, state).status == 403);

    HttpRequest wrong_type = ok;
    wrong_type.headers["content-type"] = "text/plain";
    EXPECT_TRUE(handle_request(wrong_type, state).status == 415);

    HttpRequest wrong_path = ok;
    wrong_path.path = "/api/other";
    EXPECT_TRUE(handle_request(wrong_path, state).status == 404);
}

void test_analysis_results_match_core() {
    GuiState state = make_state(false);
    HttpResponse res = handle_request(post_request(kSampleForm), state);
    EXPECT_TRUE(res.status == 200);
    EXPECT_TRUE(res.body.find("\"total\": 1") != kNpos);
    EXPECT_TRUE(res.body.find("\"digits\": \"999001122334\"") != kNpos);
    EXPECT_TRUE(res.body.find("\"opc\": 1025") != kNpos);
    EXPECT_TRUE(res.body.find("\"markdown\":\"# SCCP Global Title Inspector Report") != kNpos);
    EXPECT_TRUE(res.body.find("```mermaid") != kNpos);

    // Prefix table routes the record, and the nibble offset is reported as requested.
    HttpResponse routed = handle_request(
        post_request("hex=02+48+00+51+12+06+00+12+08+99+09+10+21+32+43"
                     "&prefix=99900%2CROUTE-CHARLIE&offset_unit=nibbles&offset_value=8&mtp3=itu"),
        state);
    EXPECT_TRUE(routed.status == 200);
    EXPECT_TRUE(routed.body.find("\"route_target\": \"ROUTE-CHARLIE\"") != kNpos);
    EXPECT_TRUE(routed.body.find("\"requested_nibbles\": 8") != kNpos);

    // A misaligned nibble offset is truncated with a warning, not rejected (as in the CLI).
    HttpResponse odd = handle_request(
        post_request("hex=02+48+00+51+12+06+00+12+08+99+09+10+21+32+43&offset_unit=nibbles&offset_value=7"),
        state);
    EXPECT_TRUE(odd.status == 200);
    EXPECT_TRUE(odd.body.find("not byte aligned") != kNpos);

    // Invalid records stay in the report and are counted.
    HttpResponse invalid = handle_request(post_request("hex=0G"), state);
    EXPECT_TRUE(invalid.status == 200);
    EXPECT_TRUE(invalid.body.find("\"invalid\": 1") != kNpos);
    EXPECT_TRUE(invalid.body.find("non-hex character") != kNpos);

    // Mermaid style is echoed so the page knows what it received.
    HttpResponse flow = handle_request(
        post_request("hex=02+48+00+51+12+06+00+12+08+99+09+10+21+32+43&mermaid_style=flow"), state);
    EXPECT_TRUE(flow.body.find("\"mermaid_style\":\"flow\"") != kNpos);
    EXPECT_TRUE(flow.body.find("sequenceDiagram") == kNpos);
}

void test_analysis_rejects_bad_input() {
    GuiState state = make_state(false);
    struct Case {
        const char* name;
        const char* body;
    };
    const Case cases[] = {
        {"empty hex", "hex=+++"},
        {"comment only", "hex=%23+comment+only"},
        {"bad offset unit", "hex=02+48&offset_unit=lines"},
        {"bytes over limit", "hex=02+48&offset_value=5000"},
        {"nibbles over limit", "hex=02+48&offset_unit=nibbles&offset_value=9000"},
        {"non-numeric offset", "hex=02+48&offset_value=x"},
        {"bad MTP3 label", "hex=02+48&mtp3=sctp"},
        {"bad diagram style", "hex=02+48&mermaid_style=pie"},
        {"bad prefix row", "hex=02+48&prefix=999%2CA%0A99x%2CB"},
        {"bad percent encoding", "hex=02%ZZ"},
        {"bad framing", "hex=02+48&framing=bogus"},
        {"bad masking value", "hex=02+48&mask_identifiers=yes"},
    };
    for (const Case& c : cases) {
        const HttpResponse res = handle_request(post_request(c.body), state);
        if (res.status != 400) {
            ++g_failures;
            std::cerr << "expected 400 for case: " << c.name << " (got " << res.status << ")\n";
        }
        ++g_checks;
    }

    // Oversized record lines are refused before any analysis runs.
    const std::string long_line(kMaxHexLineChars + 1, '0');
    const HttpResponse huge = handle_request(post_request("hex=" + long_line), state);
    EXPECT_TRUE(huge.status == 400);
}

void test_json_and_serialization() {
    EXPECT_TRUE(json_string_literal("a\"b\n") == "\"a\\\"b\\n\"");

    HttpResponse res;
    res.status = 200;
    res.content_type = "text/plain";
    res.body = "hi";
    const std::string wire = serialize_response(res);
    EXPECT_TRUE(wire.rfind("HTTP/1.1 200 OK\r\n", 0) == 0);
    EXPECT_TRUE(wire.find("Content-Length: 2\r\n") != kNpos);
    EXPECT_TRUE(wire.find("Content-Security-Policy: default-src 'none'") != kNpos);
    EXPECT_TRUE(wire.find("Cache-Control: no-store") != kNpos);
    EXPECT_TRUE(wire.size() >= 2 && wire.compare(wire.size() - 2, 2, "hi") == 0);
}


void test_framing_field_and_duplicate_status() {
    GuiState state = make_state(false);

    HttpResponse raw = handle_request(post_request("hex=12+06+00+12+08+99+09+10+21+32+43&framing=raw"), state);
    EXPECT_TRUE(raw.status == 200);
    EXPECT_TRUE(raw.body.find("\"framing_used\": \"raw\"") != kNpos);
    EXPECT_TRUE(raw.body.find("\"framing\": {\"mode\": \"raw\"}") != kNpos);
    EXPECT_TRUE(raw.body.find("\"digits\": \"999001122334\"") != kNpos);

    HttpResponse itu = handle_request(post_request("hex=12+06&framing=mtp3-itu"), state);
    EXPECT_TRUE(itu.status == 200);
    EXPECT_TRUE(itu.body.find("\"framing_issues\": [\"record too short") != kNpos);

    // Older clients send mtp3=off: legacy framing.
    HttpResponse legacy = handle_request(post_request("hex=12+06+00+12+08+99+09+10+21+32+43&mtp3=off"), state);
    EXPECT_TRUE(legacy.status == 200 && legacy.body.find("\"framing_used\": \"legacy\"") != kNpos);

    // Two identical GTs: the first is First, the second Repeat, and the rows count is 2.
    HttpResponse dup = handle_request(
        post_request("hex=12+06+00+12+08+99+09+10+21+32+43%0A12+06+00+12+08+99+09+10+21+32+43&framing=raw"), state);
    EXPECT_TRUE(dup.status == 200);
    EXPECT_TRUE(dup.body.find("\"dup_status\": \"first\"") != kNpos);
    EXPECT_TRUE(dup.body.find("\"dup_status\": \"repeat\"") != kNpos);
    EXPECT_TRUE(dup.body.find("\"duplicate_rows\": 2") != kNpos);
    EXPECT_TRUE(dup.body.find("\"tool\": {\"name\": \"sccp-gt-inspector\", \"version\": \"1.0.2\"}") != kNpos);

    HttpResponse masked = handle_request(
        post_request("hex=12+06+00+12+08+99+09+10+21+32+43&framing=raw&mask_identifiers=1"), state);
    EXPECT_TRUE(masked.status == 200);
    EXPECT_TRUE(masked.body.find("999001122334") == kNpos);
    EXPECT_TRUE(masked.body.find("999*******34") != kNpos);
    EXPECT_TRUE(masked.body.find("\"identifiers_masked\": true") != kNpos);
}

}  // namespace

int main() {
    test_url_and_form_parsing();
    test_request_head_parsing();
    test_host_and_routing();
    test_index_and_assets();
    test_post_security_checks();
    test_analysis_results_match_core();
    test_analysis_rejects_bad_input();
    test_json_and_serialization();
    test_framing_field_and_duplicate_status();

    std::cout << g_checks << " GUI checks, " << g_failures << " failure(s)\n";
    return g_failures == 0 ? 0 : 1;
}
