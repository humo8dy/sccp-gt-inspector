# sccp-gt-inspector

**Version 1.0.2** · C++17 · MIT · Offline SCCP / Global Title inspection

<p align="center">
  <a href="docs/SHOWCASE.md"><img src="assets/banner.svg" alt="SCCP Global Title Inspector" width="100%"></a>
</p>

A shared-core toolkit for decoding and validating SCCP Global Titles (GTI 1–4), inspecting inferred MTP3 routing labels, classifying duplicate GTs, and comparing decoded digits with a longest-prefix CSV route table. It runs as a Linux CLI, an optional loopback-only web GUI, and a native Win32 GUI.

> **Synthetic-data policy:** all repository fixtures are invented. Never commit or share production Global Titles, subscriber identifiers, live signalling captures, or operator routing data. Use the opt-in masking mode for safer presentation, but always sanitize source files separately.

**[Visual showcase](docs/SHOWCASE.md)** · **[User guide](docs/USER_GUIDE.md)** · **[Privacy and masking](docs/privacy.md)** · **[Routing audit](docs/routing-audit.md)** · **[Security boundary](SECURITY.md)** · **[Release notes](CHANGELOG.md)** · **[v1.0.2 preparation status](docs/V1.0.2_IMPLEMENTATION_STATUS.md)**

## Features

- SCCP address and GTI 1–4 decoding with BCD, filler, parity, SSN and point-code fields.
- Raw SCCP and inferred MTP3 ITU/ANSI framing, exact byte/nibble offsets, and auto framing.
- Longest-prefix routing, opt-in expected DPC/SSN routing audit, duplicate classification, and OPC/DPC pair findings.
- Deterministic terminal, JSON, CSV and Markdown/Mermaid reports.
- Optional loopback-only web GUI and native Win32 desktop GUI sharing the same C++ core.
- Opt-in GT digit masking across visible results and all report/export formats.

**Current limitations:** PCAP/PCAPNG ingestion, timestamped multi-hop cycle detection, severity-aware SSN/TT/NP/NAI correlation, and production-grade subscriber identifier discovery are not implemented in v1.0.2. Existing OPC/DPC loop findings are heuristics; see [detection limitations](docs/analysis-limitations.md). MTP3 routing label extraction is inferred/partial and does not parse complete MSU framing or SIO. The expected DPC/SSN audit is CSV-driven and only compares metadata already decoded from the input.

## Quick start

Linux build and tests:

```sh
make --jobs="$(nproc)" all gui
make test model-test gui-test
```

Inspect the bundled synthetic sample:

```sh
./build/sccp-gt-inspector --file data/sample_gt.txt --format table --framing auto
```

Export JSON with masking enabled:

```sh
./build/sccp-gt-inspector --file data/sample_gt.txt \
  --format json --mask-identifiers --output report.json
```

Audit expected DPC/SSN routing with the bundled synthetic table:

```sh
./build/sccp-gt-inspector --file data/sample_gt.txt \
  --offset-bytes 4 --extract-mtp3 \
  --routing-table data/sample_routing_expectations.csv --format markdown
```

See [routing audit format and semantics](docs/routing-audit.md).

Start the optional local GUI:

```sh
./build/sccp-gt-gui
```

The server binds to `127.0.0.1` only and prints a per-run tokenized URL. It is a local single-user tool, not a network service.

For CMake, Windows cross-builds, framing semantics, export schema, and detailed usage, see the [user guide](docs/USER_GUIDE.md).

## Releases

Release archives are published at [GitHub Releases](https://github.com/humo8dy/sccp-gt-inspector/releases). Each supported release should provide Linux and Windows binary archives plus `SHA256SUMS.txt`. Verify checksums before extraction.

## Contributing

See [CONTRIBUTING.md](CONTRIBUTING.md). **Only synthetic fixtures and test data are accepted.**
