# Changelog

Notable project changes are recorded here. Release downloads and tag-specific
change summaries are published through GitHub Releases.

## [1.0.0] - 2026-12-22

### Added

- C++17 SCCP Global Title inspection with GTI 1–4 field decoding, BCD digit
  packing checks, odd/even parity validation, and configurable SCCP header
  offsets.
- Optional partial ITU and ANSI MTP3 routing-label extraction, with inferred
  OPC, DPC, and SLS context.
- Longest-prefix CSV routing, duplicate Global Title grouping, reverse-route
  and ping-pong findings, and table, JSON, CSV, Markdown, and Mermaid output.
- Linux command-line application and interactive mode, optional
  `127.0.0.1`-only browser GUI, and native Windows Win32 GUI.
- Shared portable model and parser/analysis/report implementation used by all
  front ends.
- Synthetic GT and prefix fixtures plus core, model, and localhost GUI tests.
- GitHub Actions CI for Linux tests, ASan/UBSan checks, optional GUI tests, and
  an x86_64 MinGW-w64 Windows cross-build.
- Tag-triggered Linux and Windows x86_64 release packaging with SHA-256
  checksums and structured GitHub Release notes.
- MIT license, security policy, release procedure, and synthetic-data guidance.

### Changed

- MinGW-w64 Windows CLI and Win32 GUI releases statically link the GCC and C++
  runtimes so the packaged executables do not require additional MinGW runtime
  DLLs.
- Repository ignore rules explicitly exclude build outputs, binaries, release
  archives, patches, and diffs.
