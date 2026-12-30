// libFuzzer entry point for malformed SCCP/hex input. All inputs are arbitrary bytes;
// no real subscriber data belongs in this harness or its corpus.
#include "gt_inspector.hpp"

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* data, std::size_t size) {
    if (data == nullptr && size != 0) return 0;
    std::string candidate;
    if (size != 0) candidate.assign(reinterpret_cast<const char*>(data), size);
    gti::HeaderOffsetConfig cfg;
    cfg.framing = gti::FramingMode::Raw;
    gti::GtRecord record;
    std::string error;
    (void)gti::parse_gt_hex(candidate, &cfg, &record, &error);

    gti::GtInputLine line;
    line.line_no = 1;
    line.text = candidate;
    std::vector<gti::GtInputLine> lines{line};
    const gti::InspectorReport report = gti::build_report(lines, cfg, {}, "fuzzer", "none");
    (void)report;
    return 0;
}
