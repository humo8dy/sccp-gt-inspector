# sccp-gt-inspector

**Version 1.0.2** · Published 2026-12-29 · C++17 · MIT · Offline SCCP / Global Title inspection

<a href="https://ko-fi.com/humo8dy" target="_blank" rel="noopener noreferrer"><img src="https://img.shields.io/badge/Support%20on-Ko--fi-FF5E5B?style=flat-square&logo=ko-fi&logoColor=white" alt="Support on Ko-fi"></a>

<p align="center">
  <a href="docs/SHOWCASE.md"><img src="assets/banner.svg" alt="SCCP Global Title Inspector" width="100%"></a>
</p>

A shared-core toolkit for decoding and validating SCCP Global Titles (GTI 1–4) from **sanitized textual hexadecimal records**. It inspects inferred MTP3 routing labels, classifies duplicate GTs, compares observed DPC/SSN values with an expected CSV routing table, and produces deterministic reports. It runs as a Linux CLI, an optional loopback-only web GUI, and a native Win32 GUI. It is an offline hex-record auditor, **not a PCAP or live-capture analysis tool**.

> **Synthetic-data policy:** all repository fixtures are invented. Never commit or share production Global Titles, subscriber identifiers, live signalling captures, or operator routing data. Masking helps control report presentation; it does not make real subscriber data safe to publish.

> **Before sharing a report or export outside your team:** masking is **off by default**. Pass `--mask-identifiers` or enable the corresponding web/Win32 GUI toggle before exporting. For GTs longer than five digits, masking keeps the first three and last two digits and masks the middle; GTs of five digits or fewer are fully masked. Matched route prefixes of five digits or fewer, OPC/DPC, SSN, SLS, and other protocol metadata remain visible. This is presentation masking, not source-data anonymization. Do not publish reports derived from real subscriber data, even when masking is enabled; sanitize the source or use synthetic input.

**[Visual showcase](docs/SHOWCASE.md)** · **[User guide](docs/USER_GUIDE.md)** · **[Privacy and masking](docs/privacy.md)** · **[Routing audit](docs/routing-audit.md)** · **[Detection limitations](docs/analysis-limitations.md)** · **[Roadmap](docs/roadmap.md)** · **[Security boundary](SECURITY.md)** · **[Release notes](CHANGELOG.md)** · **[v1.0.2 release record](docs/V1.0.2_IMPLEMENTATION_STATUS.md)**

## Features

- SCCP Address Indicator and GTI 1–4 decoding with BCD, filler, parity, SSN, and point-code fields.
- Raw SCCP and inferred/partial MTP3 ITU/ANSI framing, exact byte/nibble offsets, and auto framing.
- Longest-prefix routing and an expected-versus-observed DPC/SSN CSV audit using longest-prefix match.
- Duplicate-GT classification plus **heuristic** repeated/reverse OPC-DPC route-pair findings.
- Deterministic terminal, JSON, CSV, and Markdown/Mermaid reports.
- Opt-in `--mask-identifiers` support in CLI output, web GUI, native Win32 GUI, and supported exports.
- Optional loopback-only web GUI and native Win32 desktop GUI sharing the same C++ core.
- Clang libFuzzer parser harness; ASan/UBSan tests and a bounded fuzz smoke run in PR CI. A separate [gcovr coverage workflow](.github/workflows/coverage.yml) uploads XML/HTML artifacts; a weekly [extended synthetic fuzz campaign](.github/workflows/fuzz-scheduled.yml) is configured separately.

## Current limitations

- Input is sanitized textual hexadecimal records. There is no PCAP/PCAPNG reader and no M3UA/SCTP/SIGTRAN capture decapsulation or packet metadata import.
- MTP3 routing-label extraction is inferred/partial; full MSU framing and the Service Information Octet are not decoded.
- Loop findings are limited to duplicate classification and reverse OPC/DPC pair heuristics. There is no timestamp-aware multi-hop cycle detection, dialogue correlation, or SSN/TT/NP/NAI severity model. A reverse route can be legitimate response routing and is not proof of a signalling loop.
- The expected DPC/SSN audit compares decoded metadata with the analyst-supplied CSV. It is not an operational route validation or live-network sign-off.
- Masking affects successfully decoded GT digits and longer matched/audit prefixes in supported output surfaces. It does not discover arbitrary IMSI/MSISDN values, sanitize source files, or hide all metadata.

See [detection limitations](docs/analysis-limitations.md), [privacy guidance](docs/privacy.md), and the [dated roadmap](docs/roadmap.md).

## Quick start

Build the Linux CLI and optional localhost GUI, then run the three test suites:

```sh
make --jobs="$(nproc)" all gui
make test model-test gui-test
```

Inspect the bundled synthetic sample:

```sh
./build/sccp-gt-inspector --file data/sample_gt.txt --format table --framing auto
```

Export a masked JSON report:

```sh
./build/sccp-gt-inspector --file data/sample_gt.txt \
  --format json --mask-identifiers --output report.json
```

Compare observed DPC/SSN values with the bundled synthetic expected-route table:

```sh
./build/sccp-gt-inspector --file data/sample_gt.txt \
  --offset-bytes 4 --extract-mtp3 \
  --routing-table data/sample_routing_expectations.csv --format markdown
```

Start the optional local GUI:

```sh
./build/sccp-gt-gui
```

The server binds to `127.0.0.1` only and prints a per-run tokenized URL. It is a local single-user tool, not a network service. Its masking toggle is off by default.

## Validation scope

The v1.0.2 release record reports **477 automated checks**: **289 core + 85 model + 103 GUI**, with zero failures. These are assertion/check counts across the three suites, not 477 end-to-end test scenarios. CI also runs those suites under AddressSanitizer and UndefinedBehaviorSanitizer and runs a bounded 2,000-iteration libFuzzer smoke step; this is not exhaustive fuzz assurance. The separate coverage workflow has produced its first gcovr artifact on a main push. The scheduled extended fuzz campaign is configured but its first weekly run is pending.

## Releases

The [v1.0.2 GitHub Release](https://github.com/humo8dy/sccp-gt-inspector/releases/tag/v1.0.2), published 2026-12-29, provides:
- [Linux x86_64 CLI + localhost GUI archive](https://github.com/humo8dy/sccp-gt-inspector/releases/download/v1.0.2/sccp-gt-inspector-1.0.2-linux-x86_64.tar.gz)
- [Windows x86_64 CLI + native Win32 GUI archive](https://github.com/humo8dy/sccp-gt-inspector/releases/download/v1.0.2/sccp-gt-inspector-1.0.2-windows-x86_64.zip)
- [SHA256SUMS.txt](https://github.com/humo8dy/sccp-gt-inspector/releases/download/v1.0.2/SHA256SUMS.txt)

Verify the downloaded archive against the manifest before extraction. The release workflow is configured to attest future tagged artifacts with GitHub build provenance; the published v1.0.2 assets predate that enhancement.

## Contributors and acknowledgements

GitHub attributes the v1.0.2 implementation commit [`e85c173`](https://github.com/humo8dy/sccp-gt-inspector/commit/e85c173125e437d51ac6e671de6dcca0d0857b64) to **`shubh2294`**. The commit was pushed by **`humo8dy`**, which also maintains the repository and published the v1.0.2 release. The public history shows contributions from both accounts; this note records the commit and release activity without assigning unverified task-specific roles.

## Contributing

See [CONTRIBUTING.md](CONTRIBUTING.md). **Only synthetic fixtures and test data are accepted.** Keep pull requests small and focused, with tests for the concern being changed.


## Support

If `sccp-gt-inspector` helps with your MTP3/SCCP inspection workflow, consider supporting development on <a href="https://ko-fi.com/humo8dy" target="_blank" rel="noopener noreferrer">Ko-fi</a>.
