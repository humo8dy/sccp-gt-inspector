# sccp-gt-inspector

**Inspect, decode, validate, and audit SS7/SCCP Global Title (GT) records.**

`sccp-gt-inspector` is a C++17 toolkit for Core Mobile Network engineers,
learners, and researchers who need to inspect SCCP called-party addresses and
GT data from sanitized hexadecimal records. It provides a Linux command-line
interface, an optional Linux localhost web GUI, and a native Windows Win32 GUI.
All front ends reuse the same parsing, analysis, routing, and report code.

**Author:** Hussain Mohamed (`humo8dy` / `ZOSAR`)

> [!WARNING]
> **Synthetic or sanitized data only.** The fixtures in `data/` are invented
> examples. Do not commit, upload, or share live signalling captures,
> subscriber identifiers, production Global Titles, or operator routing data.
> The program does not anonymize or redact records for you.

[![CI](https://github.com/humo8dy/sccp-gt-inspector/actions/workflows/ci.yml/badge.svg)](https://github.com/humo8dy/sccp-gt-inspector/actions/workflows/ci.yml)
[![License: MIT](https://img.shields.io/badge/License-MIT-blue.svg)](LICENSE)

## At a glance

| Capability | What it does |
|---|---|
| SCCP GT decoding | Reads the Address Indicator, optional point code and SSN, GTI, GT format fields, and BCD digits (GTI 1–4). |
| MTP3 context | Optionally interprets the skipped header as a partial ITU (4-byte) or ANSI (7-byte) routing label. Values are explicitly marked inferred. |
| BCD validation | Checks low-nibble-first digit packing, odd-digit filler, NAI odd/even parity, and encoding-scheme parity. |
| Prefix routing | Applies a CSV routing table using longest-prefix matching. |
| Network findings | Groups duplicate GTs and reports reverse-route / ping-pong or loop patterns across OPC/DPC pairs. |
| Reports | Writes table, JSON, CSV, and Markdown, including Mermaid `flowchart LR` and `sequenceDiagram` blocks. |
| Interfaces | Linux CLI and interactive menu, optional `127.0.0.1` web GUI, and native Windows Win32 GUI. |

The Linux GUI and the Windows GUI are separate front ends. The Linux web GUI
uses a local browser and HTTP listener; the Windows Win32 GUI is a native
window and does not start a web server. Neither front end contains a second
copy of the parser or analysis pipeline.

## Quick start from GitHub Releases

Each tagged release provides two platform-specific assets and a checksum file.
Download the matching archive and `SHA256SUMS.txt` from the same GitHub Release.

| Platform | Release asset | Included applications |
|---|---|---|
| Linux x86_64 | `sccp-gt-inspector-<version>-linux-x86_64.tar.gz` | `sccp-gt-inspector` CLI and optional `sccp-gt-gui` localhost GUI |
| Windows x86_64 | `sccp-gt-inspector-<version>-windows-x86_64.zip` | `sccp-gt-inspector.exe` CLI and `sccp-gt-win32.exe` native GUI |

Replace `<version>` with the release version without the leading `v`, for
example `1.0.0` for tag `v1.0.0`.

### Linux

```sh
# Verify only the Linux asset against the checksum manifest.
grep 'sccp-gt-inspector-1.0.0-linux-x86_64.tar.gz' SHA256SUMS.txt | sha256sum -c -

tar -xzf sccp-gt-inspector-1.0.0-linux-x86_64.tar.gz
cd sccp-gt-inspector-1.0.0-linux-x86_64

# Run the bundled synthetic example.
./sccp-gt-inspector \
  --file data/sample_gt.txt \
  --offset-bytes 4 \
  --extract-mtp3 \
  --prefixes data/sample_prefixes.csv \
  --no-color
```

To run the optional browser GUI without diagrams:

```sh
./sccp-gt-gui
```

It prints a one-time local URL. Open that exact URL in a browser on the same
machine. To render diagrams in the browser, obtain and verify Mermaid
`mermaid.min.js` separately, then start the GUI with its local path:

```sh
./sccp-gt-gui --mermaid-js /absolute/path/to/mermaid.min.js
```

### Windows

In PowerShell, after downloading the Windows ZIP and `SHA256SUMS.txt`:

```powershell
$asset = 'sccp-gt-inspector-1.0.0-windows-x86_64.zip'
$line = Select-String -Path .\SHA256SUMS.txt -Pattern ([regex]::Escape($asset))
$expected = ($line.Line -split '\s+')[0].ToLowerInvariant()
$actual = (Get-FileHash -Algorithm SHA256 -Path ".\$asset").Hash.ToLowerInvariant()
if ($actual -ne $expected) { throw 'SHA-256 mismatch' }

Expand-Archive -Path ".\$asset" -DestinationPath .\sccp-gt-inspector-1.0.0-windows-x86_64
Set-Location .\sccp-gt-inspector-1.0.0-windows-x86_64

.\sccp-gt-inspector.exe `
  --file data\sample_gt.txt `
  --offset-bytes 4 `
  --extract-mtp3 `
  --prefixes data\sample_prefixes.csv `
  --no-color
```

Launch the native GUI with:

```powershell
.\sccp-gt-win32.exe
```

The Windows Release executables are cross-compiled with MinGW-w64 and link the
MinGW GCC/C++ runtimes statically. The release ZIP does not require extra
MinGW runtime DLLs; Windows system DLLs remain normal operating-system
requirements. Check [`docs/RELEASES.md`](docs/RELEASES.md) for asset layout and
verification details.

## Build from source

### Linux / Arch Linux

Requirements: a C++17 compiler (GCC or Clang) and GNU Make. On Arch Linux:

```sh
sudo pacman -S --needed base-devel gcc
```

Build and run the CLI tests:

```sh
make
make test model-test
make demo
```

The main targets are:

| Command | Result |
|---|---|
| `make` / `make all` | Build `build/sccp-gt-inspector`. |
| `make test` | Run the core parser / analysis / export test suite. |
| `make model-test` | Run the portable GUI model tests. |
| `make demo` | Run the CLI against the bundled synthetic GT and prefix fixtures. |
| `make install` | Install the CLI to `$(PREFIX)/bin` (default `/usr/local/bin`; `DESTDIR` is supported). |
| `make gui` | Build the optional Linux localhost GUI as `build/sccp-gt-gui`. |
| `make gui-test` | Run the GUI request-layer tests. |
| `make clean` | Remove the default `build/` directory. |

The GUI is deliberately a separate target and is not built by `make` or
`make all`. To build and test it:

```sh
make gui gui-test
```

To start it after building, run `build/sccp-gt-gui`. The optional
`--mermaid-js PATH` argument is a **runtime option**, not a Make variable:
`make gui` builds the program, and `build/sccp-gt-gui --mermaid-js PATH` starts
it with a local Mermaid JavaScript file. The project does not download or ship
Mermaid. Without that file, the interface still shows the generated Mermaid
source text.

Install the CLI under a custom prefix, for example:

```sh
make PREFIX="$HOME/.local" install
```

### Sanitizer build

The Makefile allows an alternate `BUILD_DIR`, so sanitizer objects do not mix
with normal objects:

```sh
make BUILD_DIR=build-sanitize \
  CXXFLAGS='-std=c++17 -Wall -Wextra -Wpedantic -O1 -g -fno-omit-frame-pointer -fsanitize=address,undefined' \
  test model-test
```

### Windows with MinGW-w64 cross-compilation

On Arch Linux:

```sh
sudo pacman -S --needed cmake mingw-w64-gcc
```

On Debian or Ubuntu:

```sh
sudo apt-get update
sudo apt-get install --no-install-recommends cmake gcc-mingw-w64-x86-64 g++-mingw-w64-x86-64
```

Build the 64-bit Windows CLI, tests, and native Win32 GUI from Linux:

```sh
cmake -S . -B build-mingw \
  -DCMAKE_TOOLCHAIN_FILE=cmake/toolchains/mingw-w64-x86_64.cmake \
  -DCMAKE_BUILD_TYPE=Release
cmake --build build-mingw --parallel
```

The CMake build produces `sccp-gt-inspector.exe` and
`sccp-gt-win32.exe` in `build-mingw/`. The Win32 target uses the Windows GUI
subsystem and Unicode entry point. MinGW builds statically link the GCC and
C++ runtime libraries for both executables.

### Windows with MSVC

Use a Visual Studio Developer PowerShell with the x64 C++ build tools and CMake
available:

```powershell
cmake -S . -B build-msvc -A x64 -DCMAKE_BUILD_TYPE=Release
cmake --build build-msvc --config Release --parallel
ctest --test-dir build-msvc -C Release --output-on-failure
```

The MSVC build creates the CLI and native Win32 GUI. The Linux localhost GUI
uses POSIX sockets and is intentionally not a Windows target.

## What the decoder examines

### SCCP address and Global Title fields

The input is one hexadecimal record per physical file line. After the selected
header offset, the decoder examines the SCCP Address Indicator, optional point
code and subsystem number (SSN), Global Title Indicator (GTI), and the
corresponding GT format fields. Supported GT formats are GTI 1 through 4.

| GTI | Format | GT fields following the Address Indicator and optional PC/SSN |
|---|---|---|
| 1 | F1 | Nature of Address (NAI, including the odd/even bit), then BCD digits |
| 2 | F2 | Translation Type (TT), then BCD digits |
| 3 | F3 | TT, Numbering Plan / Encoding Scheme (NP/ES), then BCD digits |
| 4 | F4 | TT, NP/ES, NAI, then BCD digits |

The decoder reports truncated or unsupported fields as record issues rather
than silently discarding the affected input. Unsupported GTI values (0 and
5–15) are invalid.

### BCD digit packing and parity

BCD decoding uses the first digit in the low nibble of each octet. For an odd
number of digits, the final high nibble is the filler value `F`. A filler nibble
in any other position is an error. Nibble values `A` through `E` are rendered
as `*`, `#`, `a`, `b`, and `c` with a warning.

The decoder checks the odd/even bit in the NAI where applicable and the
encoding-scheme value (1 = odd, 2 = even) against the decoded digit count. A
mismatch invalidates the record. More than 15 GT digits is invalid.

### Header offsets and MTP3 routing labels

Use `--offset-bytes N` or `--offset-nibbles N` to skip a leading header before
the SCCP address. An odd nibble offset is not byte aligned: it is truncated to
whole bytes with a warning, or rejected in `--strict` mode.

With `--extract-mtp3`, the application interprets the beginning of the skipped
header as a routing label:

| Variant | Size | Layout interpreted by this project |
|---|---:|---|
| ITU (default) | 4 bytes | 14-bit DPC, 14-bit OPC, and 4-bit SLS in one 32-bit word. |
| ANSI | 7 bytes | 24-bit DPC, 24-bit OPC, and 8-bit SLS. |

This is deliberately **partial extraction**, not a full MTP3/MSU decoder. The
Service Information Octet and full message framing are not parsed. The label
is assumed to be the first bytes of the skipped header. Extracted routing
values are marked inferred, and a too-short skipped header produces a warning
rather than fabricated routing context.

### Longest-prefix routing and network findings

An optional CSV prefix table uses `prefix,target[,note]` columns. Prefixes are
decimal digit strings. The longest matching prefix wins; duplicate prefixes
are rejected. A header row is allowed as the first non-comment row, and quoted
fields may contain commas.

The report groups records by GT digits and route pair. It surfaces duplicate
GT occurrences and reverse-route / ping-pong loop patterns across OPC/DPC
pairs. These findings are analysis of the supplied records, not proof of live
network behaviour or a protocol trace correlation over time.

## CLI examples

```sh
# Decode the synthetic fixture and apply longest-prefix routing.
build/sccp-gt-inspector \
  --file data/sample_gt.txt \
  --offset-bytes 4 \
  --extract-mtp3 \
  --prefixes data/sample_prefixes.csv

# Inspect one synthetic record as JSON.
build/sccp-gt-inspector \
  --hex '02 48 00 51 12 06 00 12 08 99 09 10 21 32 43' \
  --offset-bytes 4 --extract-mtp3 --format json

# Write a Markdown report containing both Mermaid diagram styles.
build/sccp-gt-inspector \
  --file data/sample_gt.txt \
  --offset-bytes 4 --extract-mtp3 \
  --prefixes data/sample_prefixes.csv \
  --format md --mermaid-style both \
  --output build/sample-report.md

# Write CSV to stdout and a separate Markdown report.
build/sccp-gt-inspector \
  --file data/sample_gt.txt \
  --offset-bytes 4 --extract-mtp3 \
  --prefixes data/sample_prefixes.csv \
  --format csv --report-md build/sample-report.md

# Strict CI gate: exits non-zero when a record is invalid.
build/sccp-gt-inspector \
  --file data/sample_gt.txt \
  --offset-bytes 4 --strict --format csv --output build/strict.csv
```

Input files accept one hex dump per line. Spaces, colons, and hyphens are
ignored; a leading `0x` is allowed; `#` starts a comment. Blank lines are
skipped, but report line numbers remain the **physical file line numbers**.
Use `build/sccp-gt-inspector --help` for the complete option list.

## Markdown and Mermaid reports

Markdown reports are rendered from the same `InspectorReport` used by the
terminal table, JSON, and CSV exporters. They include summary KPIs, a decoded
record table, findings, and Mermaid diagrams. The routing / matching view is a
`flowchart LR`; the duplicate / loop-hop view is a `sequenceDiagram`. Select
`--mermaid-style flow`, `sequence`, or `both`. The diagram node/message budget
is configurable with `--mermaid-max-nodes` (3–1000, default 25); truncation is
reported in the generated diagram source and report.

The report is deterministic for the same input and options: records are
ordered consistently and timestamps are not embedded. The generated diagram
source can be reviewed in Markdown-compatible viewers even when Mermaid is
not rendered.

## Interactive CLI

Start the menu with:

```sh
build/sccp-gt-inspector --interactive \
  --file data/sample_gt.txt \
  --prefixes data/sample_prefixes.csv
```

Commands accept an argument on the same line (for example `A 4`, `F 12`, or
`M itu`) or prompt for one:

| Key | Action |
|---|---|
| `P` | Load a prefix table. |
| `G` | Load a GT input file. |
| `A` | Set the header offset in bytes and inspect the first record's skipped header. |
| `M` | Set MTP3 mode: `itu`, `ansi`, or `off`. |
| `C` | Toggle strict mode. |
| `S` | Show statistics. |
| `L` | List decoded records. |
| `F` | Show one record by physical file line number. |
| `D` | Show duplicate and loop findings. |
| `E` | Export a Markdown report. |
| `H` | Show the menu. |
| `Q` | Quit. |

End-of-file exits cleanly. Unknown or malformed commands display an error
without ending the session.

## Architecture and repository layout

Parsing, analysis, routing, and rendering live in the shared core. The CLI and
both GUIs call that code; no GUI maintains a second parser or report engine.

```text
include/
  gt_inspector.hpp       Public parser, analysis, and report API
  cli.hpp                CLI option model and argument parser API
  gt_model.hpp           Portable GUI model shared by GUI front ends
  gui_server.hpp         Optional Linux localhost GUI request/server API
  gui_assets.hpp         Embedded localhost GUI asset declarations
src/
  gt_inspector.cpp       Hex input, offsets, MTP3 context, BCD and GT parsing
  gt_analysis.cpp        Statistics, prefix routing, duplicates and loop findings
  gt_export.cpp          Table, JSON, CSV, Markdown and Mermaid rendering
  cli.cpp                Command-line argument parser and help text
  gt_model.cpp           Portable model / view-state operations
  main.cpp               Linux and Windows console CLI entry point
  gui_server.cpp         Optional Linux localhost HTTP server and request routing
  gui_assets.cpp         Embedded localhost HTML, CSS and browser JavaScript
  gui_main.cpp           Optional localhost GUI entry point
  win32/                 Native Windows GUI, text helpers and resources
cmake/
  toolchains/mingw-w64-x86_64.cmake
  CMakeLists.txt
 tests/
  test_runner.cpp        Core parser, analysis and exporter tests
  test_model.cpp         Portable model tests
  test_gui.cpp           Localhost GUI request/security tests
 data/
  sample_gt.txt          Synthetic GT records
  sample_prefixes.csv    Synthetic longest-prefix routing table
.github/workflows/
  ci.yml                 Push / pull-request validation
  release.yml            Version-tagged platform packaging and GitHub Release
```

## Threat model and safe-use boundaries

The CLI and native Win32 GUI are local applications. They read files selected
or named by the operator and produce reports that can include the decoded GT
values and routing labels. They do not provide subscriber-data redaction.

The optional Linux web GUI is narrower in scope: it binds to `127.0.0.1`,
validates the `Host` header and same-origin `Origin` when present, uses a
per-run token in the URL fragment and `X-GUI-Token` header, and sends restrictive
CSP / same-origin response headers. It has **no TLS** and is not designed for
remote, multi-user, forwarded, proxied, or public access. Its resource limits
and implementation details are documented in [`SECURITY.md`](SECURITY.md).

Use only synthetic or sanitized input when demonstrating the project,
committing fixtures, creating CI logs, or sharing screenshots and reports.
The included sample data is invented and must not be treated as an operational
routing plan or real subscriber range.

## Troubleshooting

| Symptom | Check |
|---|---|
| `make` cannot find a C++ compiler | Install GCC or Clang with C++17 support; on Arch use `base-devel` and `gcc`. |
| A record is invalid | Check physical input line, hex character count, the SCCP header offset, GTI format length, BCD filler position, and odd/even parity. |
| MTP3 values are missing | Confirm that the skipped header starts with a full 4-byte ITU or 7-byte ANSI label and remember that extraction is partial / inferred. |
| No prefix target appears | Check that the CSV prefix is decimal, the table loaded successfully, and a matching prefix exists; longest-prefix matching selects the most specific match. |
| Strict mode exits with code 1 | The sample fixture intentionally contains invalid records; strict mode fails when any record is invalid. |
| GUI reports a busy port | Start it again with a different `--port N`, or stop the process that owns the current port. |
| Mermaid diagrams are not drawn in the web GUI | Pass a verified local Mermaid v10+ bundle with `--mermaid-js PATH`; without it, the page still displays Mermaid source. |
| Browser GUI URL stops working after reload | The token is read from the fragment and removed from the address bar. Reopen the exact URL printed by the GUI process. |
| Windows GUI fails to launch | Use the x86_64 Windows release asset on 64-bit Windows. The packaged MinGW build should not require MinGW runtime DLLs; Windows system libraries are still required. |

## Exit codes

| Code | Meaning |
|---:|---|
| `0` | Success. |
| `1` | Runtime or parse error, output failure, or strict mode detected invalid records. |
| `2` | Command-line usage error. |

The optional `sccp-gt-gui` has its own process exit behaviour: `0` for normal
stop, `1` for setup/runtime errors (such as an occupied port or unreadable
Mermaid bundle), and `2` for usage errors.

## Releases and contribution notes

Release artifact names, checksum verification, reproducible local build
commands, and the tag-triggered workflow are described in
[`docs/RELEASES.md`](docs/RELEASES.md). Security-sensitive reports should follow
[`SECURITY.md`](SECURITY.md). Contributions must preserve the shared core and
must use synthetic fixtures only.

## License

This project is distributed under the MIT License. See [`LICENSE`](LICENSE).
