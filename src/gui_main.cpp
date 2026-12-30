// gui_main.cpp
//
// Entry point for the optional sccp-gt-gui binary (built by `make gui`). The CLI
// entry point in main.cpp is unchanged.

#include "cli.hpp"
#include "gui_server.hpp"

#include <cstddef>
#include <cstdint>
#include <iostream>
#include <string>

namespace {

void print_gui_usage(std::ostream& os) {
    os << "Usage: sccp-gt-gui [--port N] [--mermaid-js PATH]\n\n"
       << "Serves the optional sccp-gt-inspector browser GUI on 127.0.0.1 only.\n\n"
       << "Options:\n"
       << "  --port N            TCP port from 0 to 65535; 0 (default) selects a free port\n"
       << "  --mermaid-js PATH   local mermaid.min.js bundle (v10 or later) for diagram rendering\n"
       << "  -h, --help          show this help\n\n"
       << "The server always binds to 127.0.0.1; there is no --host option.\n"
       << "It prints a per-run URL containing a session token in the URL fragment.\n"
       << "Open that exact URL in a browser on this machine and keep it private.\n"
       << "The token is sent with analysis requests. If a reload loses the token,\n"
       << "reopen the URL printed in the server terminal. Press Ctrl-C to stop.\n\n"
       << "Mermaid is not downloaded or bundled. Without --mermaid-js, diagram source is shown.\n"
       << "Use synthetic or sanitized dumps only; optional masking does not sanitize the original input.\n\n"
       << "Exit codes: 0 normal stop, 1 setup or runtime error, 2 usage error.\n";
}

}  // namespace

int main(int argc, char** argv) {
    gti::gui::GuiOptions opts;

    for (int i = 1; i < argc; ++i) {
        const std::string arg = argv[i];
        std::string name = arg;
        std::string inline_value;
        bool has_inline = false;
        if (arg.size() > 2 && arg.compare(0, 2, "--") == 0) {
            const std::size_t eq = arg.find('=');
            if (eq != std::string::npos) {
                name = arg.substr(0, eq);
                inline_value = arg.substr(eq + 1);
                has_inline = true;
            }
        }

        auto take_value = [&](std::string* dst) -> bool {
            if (has_inline) {
                *dst = inline_value;
                return true;
            }
            if (i + 1 >= argc) {
                std::cerr << "error: missing value for " << name << "\n";
                return false;
            }
            *dst = argv[++i];
            return true;
        };

        if (name == "-h" || name == "--help") {
            print_gui_usage(std::cout);
            return 0;
        }
        if (name == "--port") {
            std::string text;
            std::size_t port = 0;
            if (!take_value(&text)) {
                print_gui_usage(std::cerr);
                return 2;
            }
            if (!gti::parse_size_text(text, &port) || port > 65535) {
                std::cerr << "error: --port expects a number from 0 to 65535\n";
                return 2;
            }
            opts.port = static_cast<std::uint16_t>(port);
        } else if (name == "--mermaid-js") {
            if (!take_value(&opts.mermaid_js_path)) {
                print_gui_usage(std::cerr);
                return 2;
            }
        } else if (name == "--host") {
            std::cerr << "error: the GUI listens on 127.0.0.1 only; --host is not supported\n";
            return 2;
        } else {
            std::cerr << "error: unknown option '" << name << "'\n\n";
            print_gui_usage(std::cerr);
            return 2;
        }
    }

    std::string err;
    if (!gti::gui::run_gui_server(opts, &err)) {
        std::cerr << "error: " << err << "\n";
        return 1;
    }
    return 0;
}
