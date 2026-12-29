# Changelog

## 1.0.2

Privacy controls, release packaging hardening, and parser fuzz-test scaffolding. Existing input flags and export columns/formats remain compatible; the new masking flag is opt-in.

### Added

- `--mask-identifiers` masks decoded GT digit strings in terminal output, interactive details/findings, JSON, CSV, Markdown, and Mermaid. The option is off by default. The web GUI and native Win32 GUI expose matching toggles; interactive CLI mode uses `R`.
- Masking retains the first three and last two digits for GTs longer than five digits, replaces middle digits with `*`, and fully masks shorter GTs. Short route prefixes (five digits or fewer), OPC/DPC, SSN, and protocol metadata remain visible.
- JSON exports include `identifiers_masked`; existing JSON/CSV fields and ordering remain unchanged.
- `docs/privacy.md` explains the masking scope and limitations. `docs/analysis-limitations.md` documents existing loop-detection behavior and unsupported capture-ingestion features.
- `--routing-table PATH` imports an expected-route CSV (`prefix,expected_dpc,ssn,action[,notes]`) and compares valid decoded records using longest-prefix matching. It reports match, mismatch, no-entry, and insufficient-data outcomes. The interactive CLI adds `T` to load this table; CSV audit columns are appended and JSON gains `routing_audit`.
- An opt-in Clang libFuzzer parser harness is available through `-DSCCP_BUILD_FUZZER=ON`, with a seed corpus copied from the synthetic sample input.
- **Contributors:** GitHub attributes the v1.0.2 implementation commit (`e85c173`) to `shubh2294`; the commit was pushed by `humo8dy`, which maintains the repository and published the release. Both accounts appear in the public project history.

### Fixed / Release

- The Windows release linkage check now rejects the specific dynamic MinGW runtime DLLs (`libgcc`, `libstdc++`, and `libwinpthread`) rather than every DLL whose name begins with `lib`.
- Release archives include the README, SECURITY.md, docs, assets, synthetic fixtures, and platform binaries. Release notes are extracted from this changelog section, and `gh release create` is given an explicit repository and verified tag.
- Current version metadata is aligned to 1.0.2 across CMake, CLI/library, embedded web GUI, and native Win32 title.

### Validation and known gaps

- Added masking regression checks for table, JSON, CSV, Markdown, Mermaid, GUI response output, and the GUI model.
- PCAP/PCAPNG ingestion, timestamp-aware multi-hop cycle detection, severity-aware SSN/TT/NP/NAI rules, and golden-file snapshots are not implemented in this release. The fuzzer is a harness/smoke target, not a claim of exhaustive fuzz coverage.
- Masking applies to successfully decoded GT digits, long GT prefixes, duplicate/audit findings, and raw-hex fields in JSON. It is not a substitute for sanitizing source captures or arbitrary identifier-bearing text.

## 1.0.1

Fixes and clarifications for the parser, the duplicate model and the reports, found while
using the web GUI and the CLI.

### Fixed

- **Offset 0 and MTP3 warnings.** A zero offset with MTP3 extraction no longer emits an
  "MTP3 routing label not extracted" warning. It is a framing note, and the record is judged
  on its SCCP content. A label that is too short for the chosen framing makes the record
  invalid only in the explicit `mtp3-itu` and `mtp3-ansi` modes, and it is reported as a
  framing issue, not a GT issue.
- **Odd nibble offsets.** `--offset-nibbles` skips exactly N nibbles. The old behaviour
  truncated the offset to whole bytes, which misaligned the SCCP address and then failed with
  "odd number of hex digits". `--strict` still rejects odd nibble offsets.
- **Filler false positives.** Trailing `0xFF` octets are padding. They are ignored, counted in
  `padding_octets`, and reported as a warning. They no longer cause
  "filler nibble found before the final address digit". A filler nibble in any other position
  is still an error, and its message points at the framing.
- **Duplicate consistency.** Duplicate hits, unique GT, the per-row Dup flag and the Duplicates
  filter all come from one rule: valid records grouped by decoded GT digits. Before, duplicate
  hits counted repeated digits while the row flags came from OPC/DPC findings, so a GT repeated
  on two routes was counted as a hit but no row was flagged.
- **Prefix tables.** A first row is treated as a header only when its first field is
  `prefix` (any case). Before, any non-numeric first row was silently dropped, and its route
  never matched. A leading `+` on a prefix is accepted.

### Added

- `--framing legacy|raw|mtp3-itu|mtp3-ansi|auto` in the CLI, a `framing` field in the web
  GUI, and a Framing choice in the Windows GUI. The CLI default stays `legacy`.
- `--version` prints `sccp-gt-inspector 1.0.1`.
- Per-record fields: `dup_status` (`unique`, `first`, `repeat`, `n/a`), `framing_used`,
  `framing_issues`, `framing_notes`, `header_offset_nibbles`, `padding_octets`.
- Statistics: `duplicate_groups`, `duplicate_rows`, `duplicate_hits` (an alias of
  `duplicates`); the JSON output has a `tool` object with the version and a `framing` object.
- Dup and Framing columns in the terminal table, the Markdown report, the web page and the
  Windows list.
- Regression tests for zero offsets, exact nibble offsets, BCD filler and padding, the 15-digit
  boundary, duplicate consistency, and prefix CSV matching.

### Changed (output compatibility)

- **CSV** column order changed. `issues` now holds GT issues only; warnings have their own
  `warnings` column; `framing_issues` and `framing_notes` are new; `header_offset_nibbles`
  is added and `header_offset_bytes` is kept. Consumers that read CSV columns by position must
  be updated.
- **JSON**: `header_offset.resolved_nibbles` is new and `resolved_bytes` is kept.
  `stats.duplicates` keeps its meaning (duplicate hits); `duplicate_hits` is an explicit alias.
  Records gain the fields listed above.
- **Dup values** are `first`, `repeat`, `unique` and `n/a` instead of `yes` and `-`.
- **Terminal table** gains Dup and Framing columns. Framing notes no longer appear in the Issues
  column.
- **Web GUI** defaults to offset 0 and framing `auto` (it was offset 4 with MTP3 itu).
- **Windows GUI** shows a Framing combo in place of the MTP3 combo, and its title shows the version.
- **Interactive mode** reports the resolved offset in nibbles.

### Compatibility

- The legacy options `--offset-bytes`, `--offset-nibbles`, `--extract-mtp3` and
  `--mtp3-variant` keep their meaning.
- The web API still accepts `mtp3=off|itu|ansi` when `framing` is absent.
