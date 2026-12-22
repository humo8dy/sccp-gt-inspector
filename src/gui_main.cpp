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
       << "Serves the sccp-gt-inspector web GUI on 127.0.0.1.\n\n"
       << "  --port N            TCP port; 0 (the default) picks a free port\n"
       << "  --mermaid-js PATH   local mermaid.min.js (v10 or later) used to draw diagrams.\n"
       << "                      Nothing is downloaded; without it the diagram source is shown.\n"
       << "  -h, --help          show this help\n\n"
       << "The GUI listens on 127.0.0.1 only and has no host option. Open the URL it prints\n"
       << "in a browser on this machine. Use synthetic or sanitized dumps only.\n\n"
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
