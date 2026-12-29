# sccp-gt-inspector

Version 1.0.2.

A command-line tool for inspecting, decoding, validating, and auditing SS7/SCCP
Global Title (GT) records from sanitized text or hex dumps, with optional
longest-prefix routing from a CSV table.

**Author:** Hussain Mohamed (`humo8dy`)

It writes terminal tables, deterministic JSON and CSV, and Markdown reports that
embed Mermaid flowcharts and sequence diagrams generated from the actual matching
and duplicate findings.

> **Synthetic data only.** Every sample in `data/` is invented for testing and
> uses reserved or drama-style number ranges. Do not feed live captures that
> contain subscriber or operator information into shared reports or repositories.

<p align="center">
  <a href="SHOWCASE.md"><img src="../assets/logo.svg" width="68" height="68" alt="sccp-gt-inspector routing emblem"></a>
  <a href="SHOWCASE.md"><img src="https://img.shields.io/badge/Visual_Showcase-Explore-0F8B78?style=for-the-badge" alt="Explore the visual showcase"></a>
</p>
<p align="center">
  <a href="SHOWCASE.md"><img src="https://img.shields.io/badge/C%2B%2B-17-00599C?style=flat-square&amp;logo=cplusplus&amp;logoColor=white" alt="C++17"></a>
  <a href="SHOWCASE.md"><img src="https://img.shields.io/badge/Linux-CLI-FCC624?style=flat-square&amp;logo=linux&amp;logoColor=161616" alt="Linux CLI"></a>
  <a href="SHOWCASE.md"><img src="https://img.shields.io/badge/Optional-Localhost_GUI-0F8B78?style=flat-square" alt="Optional localhost GUI"></a>
  <a href="SHOWCASE.md"><img src="https://img.shields.io/badge/Native-Win32_v1.0.2-2676C7?style=flat-square&amp;logo=windows11&amp;logoColor=white" alt="Native Win32 GUI v1.0.2"></a>
  <a href="SHOWCASE.md"><img src="https://img.shields.io/badge/Synthetic-Fixtures_Only-D68A2E?style=flat-square" alt="Synthetic fixtures only"></a>
</p>

**[Open the visual showcase →](SHOWCASE.md)**

Target: Linux with GCC, C++17. Built with `g++ -std=c++17 -Wall -Wextra -Wpedantic -O2`
with zero warnings.

## Features

- Decodes SCCP Address Indicator, point code, SSN, and GT Formats 1 to 4 (GTI 1-4, Q.713).
- BCD digit decoding with first-digit-in-low-nibble packing, filler handling, and odd/even parity checks.
- Optional MTP3 routing label extraction (ITU 4-byte or ANSI 7-byte), flagged as inferred and partial.
- Framing modes (`--framing legacy|raw|mtp3-itu|mtp3-ansi|auto`) and exact byte or nibble header offsets.
- Longest-prefix routing from a CSV table, plus opt-in expected DPC/SSN auditing using `--routing-table`.
- Duplicate classification by decoded GT digits (Unique, First, Repeat), plus heuristic repeated/reverse OPC-DPC route-pair findings. These findings do not establish a signalling loop.
- Output as aligned terminal table, JSON, CSV, or Markdown.
- Markdown reports with KPI tables, Mermaid flowcharts (`flowchart LR`) and sequence diagrams, findings, and a full decoded-record table.
- Interactive menu for loading data, changing offsets at runtime, and exporting reports.
- Optional localhost web GUI (`make gui`) that reuses the same core code: paste or load dumps, filter records, preview the report and its Mermaid diagrams. See [Optional local GUI](#optional-local-gui).
- Unit tests covering valid and invalid input, offsets, BCD parity, prefix matching, duplicates, and rendering. Also passes under AddressSanitizer and UndefinedBehaviorSanitizer.

## Repository layout

```
include/gt_inspector.hpp   public structs, enums, and library API
include/cli.hpp            CLI option model and parser API
include/gui_server.hpp     optional GUI: request handling, security checks, socket server
include/gui_assets.hpp     declarations for the embedded GUI front end
include/gt_model.hpp         portable model layer shared by the GUIs and tests
src/gt_inspector.cpp       hex handling, header offsets, MTP3, BCD, GT parsing, readers, prefix lookup
src/gt_analysis.cpp        statistics, duplicate classification and heuristic route-pair findings, report builder
src/gt_export.cpp          Mermaid generation, Markdown, table, JSON, and CSV exporters
src/cli.cpp                argument parser and usage text
src/main.cpp               batch mode and interactive menu
src/gui_server.cpp        GUI request routing, analysis through the core library, socket loop
src/gui_assets.cpp        embedded HTML, CSS, and browser script (same-origin only)
src/gui_main.cpp          sccp-gt-gui entry point
src/gt_model.cpp            portable model: analysis pipeline, filters, record cells, KPI text
src/win32/win32_main.cpp     native Win32 window, controls, layout and dialogs (Windows only)
src/win32/win32_text.cpp     UTF-8/UTF-16 conversion, file and clipboard helpers (Windows only)
src/win32/sccp-gt-win32.rc  resource script embedding the manifest (Windows only)
tests/test_runner.cpp      dependency-free core unit tests
tests/test_gui.cpp         GUI request-layer tests (make gui-test)
tests/test_model.cpp        model layer tests (make model-test)
CMakeLists.txt              alternative build: CLI, tests, and the Win32 GUI on Windows
cmake/toolchains/          MinGW-w64 cross-compile toolchain file
data/sample_gt.txt         synthetic GT dump with valid, duplicate, and invalid records
data/sample_prefixes.csv   synthetic longest-prefix table
data/sample_routing_expectations.csv synthetic expected DPC/SSN audit table
fuzz/parser_fuzz.cpp       opt-in Clang libFuzzer parser harness
fuzz/corpus/sample_gt.txt synthetic fuzzer seed
Makefile                   CLI, core/model/web-GUI tests, demo, install, clean
```

## Build, test, and run

### Linux with GNU Make

The Makefile is the primary Linux build. Run these targets from the repository root:

```sh
make -j"$(nproc)"       # build build/sccp-gt-inspector
make test               # core parser / analysis / export tests
make model-test         # portable GUI model tests
make gui-test           # optional localhost GUI request-layer tests
make demo               # run the synthetic sample batch
make gui                # build build/sccp-gt-gui; does not start it
```

Start the optional web GUI separately with `./build/sccp-gt-gui`. The `gui` target is not part of `make` / `make all`. The `install` target installs only the CLI to `$(PREFIX)/bin` (default `/usr/local/bin`); `DESTDIR` is supported. `make clean` removes the Makefile's `build/` directory.

### Portable CMake build and CTest

CMake is an alternative build for the CLI and portable tests:

```sh
cmake -S . -B build-cmake -DCMAKE_BUILD_TYPE=Release
cmake --build build-cmake -j"$(nproc)"
cd build-cmake
ctest --output-on-failure
cd ..
```

The default CMake build creates `sccp-gt-inspector`, `test_runner`, and `test_model`. CTest registers `core_tests` and `model_tests`. The localhost web GUI and its request-layer test are Makefile-only targets (`make gui` and `make gui-test`); CMake does not create `sccp-gt-gui`.

On a native Windows build, use `ctest -C Release --output-on-failure` after building the Release configuration. Cross-compiled Windows test executables cannot be run directly on Linux; run CTest on Windows or in a suitable Windows execution environment.

### Build target map

| Command / target | Result |
| --- | --- |
| `make` / `make all` | Linux CLI: `build/sccp-gt-inspector` |
| `make test` | Core test runner: `build/test_runner` |
| `make model-test` | Portable model tests: `build/test_model` |
| `make gui` | Optional loopback web GUI: `build/sccp-gt-gui` |
| `make gui-test` | GUI request-layer tests: `build/test_gui` |
| `make demo` | Runs the built CLI against synthetic sample data |
| CMake `ctest` | Runs `core_tests` and `model_tests` |
| CMake on Windows | Also provides the native `sccp-gt-win32` GUI target when enabled |

## Architecture

The library is split into three layers, with the CLI and interactive menu on top.

1. **Parsing** (`gt_inspector.cpp`). Each input line is normalized, converted to bytes,
   sliced past the header offset, and decoded into a `GtRecord`. A failed record is
   kept with its reasons in `issues`, so it still appears in reports.
2. **Analysis** (`gt_analysis.cpp`). Valid records are matched against the prefix table
   using longest-prefix lookup. Duplicate status is assigned by decoded GT digits (valid
   records only); route pairs add the findings detail.
3. **Rendering** (`gt_export.cpp`). Every output is built from the same `InspectorReport`.
   Ordering comes from `std::map` and `std::stable_sort`, and no timestamps are embedded,
   so identical input always produces byte-identical output.

All report-producing functions take pointers and return `bool`. Null inputs are
rejected with a clear result rather than dereferenced.

## Header offset and MTP3/SCCP execution rules

Header offsets are applied to each normalized hexadecimal record before SCCP decoding. Spaces, colons, and hyphens are ignored in the input; the offset counts hexadecimal nibbles, not characters in the formatted text.

| Option | Exact meaning |
| --- | --- |
| `--offset-bytes N` | Skip exactly `N` whole octets (that is, `2 × N` hex nibbles). The next position is byte-aligned. |
| `--offset-nibbles N` | Skip exactly `N` hex nibbles. Odd values are not rounded down: the SCCP address begins halfway through an octet in the original dump. |
| `--strict` | Reject a non-byte-aligned (odd) nibble offset. In batch mode, also return exit code `1` if any record is invalid. |

Use only one offset option; the CLI rejects a command that supplies both. A byte offset is always byte-aligned. An odd nibble offset is accepted in normal (lenient) mode and adds an informational entry to `framing_notes`; it is not, by itself, a GT issue. The remainder after the selected framing must still contain whole SCCP octets. If it contains an odd number of nibbles, the record is invalid and receives a `framing_issues` entry. With `--strict`, the odd offset is rejected before decoding.

`--strict` is an offset-alignment rule, not a switch that turns every warning into an error. In batch mode, the CLI exits with code `1` when strict mode is enabled and the report contains one or more invalid records. Warnings and framing notes remain non-fatal.

### Framing modes and MTP3 label position

A record is interpreted as a skipped prefix followed by an SCCP address, or (in explicit MTP3 modes) a skipped prefix, an MTP3 routing label, and then an SCCP address.

| `--framing` mode | Behavior |
| --- | --- |
| `legacy` (default) | The offset skips leading bytes. Without `--extract-mtp3`, parse SCCP at the offset. With `--extract-mtp3`, read the MTP3 label from the beginning of the skipped header, then parse SCCP at the offset. |
| `raw` | Parse an SCCP address immediately after the offset; no MTP3 label is read. |
| `mtp3-itu` | Require a 4-byte ITU routing label immediately after the offset, then parse the SCCP address that follows. |
| `mtp3-ansi` | Require a 7-byte ANSI routing label immediately after the offset, then parse the SCCP address that follows. |
| `auto` | Try raw SCCP first; if it does not decode, try an ITU MTP3 label followed by SCCP. Auto does not try ANSI framing. |

The legacy extraction switches are `--extract-mtp3` and `--mtp3-variant itu|ansi`. They apply only with `--framing legacy`; the CLI rejects `--extract-mtp3` combined with another framing mode. The explicit `mtp3-itu` and `mtp3-ansi` modes read their own label and do not need `--extract-mtp3`.

The MTP3 values are partial and inferred. The extractor assumes the label is at the documented position; it does not parse the Service Information Octet or the complete MTP3/MSU frame.

### Bounds checks and short headers

- An offset beyond the available record length is a framing error. An offset that consumes the complete record also fails because no SCCP address remains.
- In explicit `mtp3-itu` or `mtp3-ansi` mode, the complete 4-byte or 7-byte label must be present after the offset. A short label is an invalid record and is listed in `framing_issues`.
- After an explicit MTP3 label is consumed, at least one SCCP octet must remain. SCCP decoding then checks the Address Indicator, any indicated point-code / SSN fields, the GT header required by GTI, and the address digits. Truncated fields are invalid.
- In `legacy` mode with `--extract-mtp3`, a skipped header shorter than the selected label (or an offset of zero) produces a `framing_notes` entry and no inferred routing context. The parser still attempts SCCP decoding at the selected offset. The short label alone is not a GT issue; the SCCP portion can still be invalid if it is missing or truncated.

Framing failures are stored in `framing_issues`; informational framing observations are stored in `framing_notes`. SCCP / GT decoding failures are stored in `issues`. These categories are kept separate in reports.

## GT decoding, BCD parity, and warning interpretation

| GTI | Format | GT header fields after the Address Indicator, optional point code, and optional SSN |
| --- | --- | --- |
| 1 | F1 | NAI octet (bit 8 carries the odd/even indicator; bits 7–1 carry nature of address), then BCD digits |
| 2 | F2 | Translation Type, then BCD digits |
| 3 | F3 | Translation Type, NP/ES octet, then BCD digits |
| 4 | F4 | Translation Type, NP/ES octet, NAI octet, then BCD digits |

BCD and validation rules:

- The first digit is stored in the low nibble, followed by the high nibble.
- A single `F` filler nibble is allowed only as the final high nibble; it terminates an odd digit count and is not counted as a digit. An `F` nibble anywhere else is a decoding issue and makes the record invalid.
- Trailing `0xFF` octets are treated as padding, ignored for digit decoding, counted in `padding_octets`, and reported as a non-fatal warning. If only padding remains and there are no digits, the record is invalid.
- The E.164 digit-length limit is 15 decoded digits, excluding the filler nibble. More than 15 digits is an issue and makes the record invalid.
- For GTI 1 / F1 and GTI 4 / F4, the NAI odd/even indicator must agree with the actual number of decoded digits. A mismatch is a GT issue and makes the record invalid.
- For GTI 3 / F3 and GTI 4 / F4, encoding scheme `1` means odd and `2` means even. If either value disagrees with the decoded digit count, the record is invalid. Other encoding-scheme values are not interpreted as BCD odd/even: parity is not checked and a warning is emitted.
- BCD values `A` to `E` are decoded using the TBCD symbols `*`, `#`, `a`, `b`, and `c`. Their presence is reported as a warning, not a validation failure.
- The Address Indicator national-use bit and trailing padding are also reported as warnings; they do not by themselves make a record invalid.

In reports, `issues` and `framing_issues` indicate invalid input / records. `warnings` and `framing_notes` are non-fatal observations. A parity or 15-digit-length mismatch is an issue; trailing padding, non-decimal TBCD symbols, an unsupported non-parity encoding scheme, and the Address Indicator national-use bit are warnings.

## Duplicates (version 1.0.2)

Only valid records are compared. Records are grouped by decoded GT digits, regardless of route:

- a group of one is `Unique`;
- in a group of two or more, the first record is `First` and every later record is `Repeat`.

The counters come from the same groups, so they always agree with the rows:

- `Unique GT digit strings` = distinct digits; `Duplicate hits (repeats)` = `Repeat` rows;
- `Duplicate groups` = digit strings that occur more than once;
- `Rows in duplicate groups` = `First` + `Repeat` rows, which is what the Duplicates filter shows;
- invariants: valid = unique + duplicate hits, and rows in duplicate groups = duplicate hits + duplicate groups.

Route findings (the same GT on the same OPC/DPC pair, or a reverse OPC/DPC pair) are a separate, heuristic detail layer. Their records are always duplicate rows, but a duplicate need not have a route finding. Reverse-pair observations may reflect legitimate response routing; the detector does not correlate timestamps, dialogue state, retransmissions, SSN, TT, NP, or NAI and must not be treated as proof of a loop.

## Quick start and invocation workflows

Build the Linux CLI first:

```sh
make
```

### Batch CLI: terminal table, JSON, CSV, and Markdown

The bundled input and prefix table are synthetic examples. This invocation uses the 4-byte ITU label at the start of the skipped header and prints the aligned terminal table:

```sh
./build/sccp-gt-inspector \
  --file data/sample_gt.txt \
  --offset-bytes 4 --extract-mtp3 --mtp3-variant itu \
  --prefixes data/sample_prefixes.csv --format table
```

Write JSON to a file:

```sh
./build/sccp-gt-inspector \
  --file data/sample_gt.txt --offset-bytes 4 --extract-mtp3 \
  --prefixes data/sample_prefixes.csv \
  --format json --output build/sample.json
```

Run the independent expected-route audit with the bundled synthetic table:

```sh
./build/sccp-gt-inspector \
  --file data/sample_gt.txt --offset-bytes 4 --extract-mtp3 \
  --routing-table data/sample_routing_expectations.csv \
  --mask-identifiers --format markdown --output build/routing-audit.md
```
See [routing audit](routing-audit.md) for the CSV schema and the `match`, `mismatch`, `no-entry`, and `insufficient-data` states.

Write CSV and a full Markdown report in the same run. The Markdown report includes both the Mermaid routing flowchart (`flowchart LR`) and the finding sequence view (`sequenceDiagram`):

```sh
./build/sccp-gt-inspector \
  --file data/sample_gt.txt --offset-bytes 4 --extract-mtp3 \
  --prefixes data/sample_prefixes.csv \
  --format csv --output build/sample.csv \
  --report-md build/sample-report.md --mermaid-style both
```

To write Markdown as the main output, use `--format md --output PATH`. The accepted Mermaid styles are `flow`, `sequence`, and `both` (default: `flow`). `--report-md PATH` writes an additional Markdown report alongside the selected main output format.

The raw framing mode is appropriate when each input line begins directly with the SCCP address:

```sh
./build/sccp-gt-inspector --file path/to/raw_sccp_hex.txt --framing raw --format csv
```

### Interactive CLI

Start with the sample input and prefix table loaded:

```sh
./build/sccp-gt-inspector --interactive \
  --file data/sample_gt.txt --prefixes data/sample_prefixes.csv
```

At the `Command>` prompt, type `H` to display the menu. Commands accept their argument on the same line or prompt for it:

| Key | Action |
| --- | --- |
| `P` | Load / replace the prefix table |
| `G` | Load / replace the GT input file |
| `A` | Set the header offset in whole bytes and inspect the first record's skipped header |
| `M` | Set legacy MTP3 extraction: `itu`, `ansi`, or `off` |
| `C` | Toggle strict byte-alignment handling |
| `S` | Show statistics |
| `L` | List decoded records |
| `F` | Inspect a record by its physical input line number |
| `D` | Show duplicate / heuristic route-pair findings |
| `E` | Export a Markdown report |
| `R` | Toggle identifier masking |
| `T` | Load / replace expected DPC/SSN routing-audit CSV |
| `H` | Show the menu |
| `Q` | Quit |

The interactive `A` command accepts bytes only; use the batch CLI's `--offset-nibbles N` for exact nibble offsets. The interactive `M` command changes the legacy `--extract-mtp3` setting; it is not a replacement for the CLI's `--framing` selector (`legacy`, `raw`, `mtp3-itu`, `mtp3-ansi`, or `auto`). If the session was started with a non-legacy `--framing` value, that selected framing remains active.

Example commands: `A 4`, `M itu`, `F 12`, `D`, and `E build/report.md`.

### CLI option reference

```sh
./build/sccp-gt-inspector --help
./build/sccp-gt-inspector --version
```

The CLI accepts one input source (`--hex HEX` or `--file PATH`) or `--interactive`. It does not accept both `--hex` and `--file` in one invocation. Use `--offset-bytes` or `--offset-nibbles`, not both. `--routing-table PATH` loads expected DPC/SSN rules; `--mask-identifiers` enables output masking without changing the default unmasked behavior.

## Sample output

Table (`--format table`, abbreviated):

```
Line  Valid  Format   Digits        OPC   DPC   SLS  Dup     Prefix  Target         Framing                                                                                                              Issues
12    yes    F4       999001122334  1025  2050  5    first   99900   ROUTE-CHARLIE  legacy                                                                                                               -
19    no     unknown  -             1025  2050  5    n/a     -       -              legacy: odd number of nibbles (21) after the framing: the SCCP address is not whole octets; check the header offset  -
21    no     F4       -             1025  2050  5    n/a     -       -              legacy                                                                                                               truncated GT header: format F4 needs 3 octet(s), 1 available
23    yes    F3       23456789      4000  2050  1    unique  2345    ROUTE-ECHO     legacy                                                                                                               -

Total 13 | valid 9 | invalid 4 | matched 8 | unmatched 1 | unique 7 | duplicate hits 2 | duplicate rows 3 | route findings 2
```

Markdown report, Mermaid flowchart (`--format md`, `--mermaid-style flow`):

```mermaid
flowchart LR
    batch["Input Batch: 13 records"]
    subgraph grp_matched ["Matched Prefixes"]
        rt0["ROUTE-BRAVO (1 GT)"]
        rt1["ROUTE-CHARLIE (5 GT)"]
        rt2["ROUTE-DELTA (1 GT)"]
        rt3["ROUTE-ECHO (1 GT)"]
    end
    subgraph grp_unmatched ["Unmatched"]
        unm["Unmatched: 1 record(s)"]
    end
    subgraph grp_invalid ["Invalid or Offset Errors"]
        inv["Invalid or offset errors: 4 record(s)"]
    end
    subgraph grp_duplicate ["Duplicate Clusters"]
        dup0["GT 999001122334 x2 1025 to 2050 duplicate"]
        dup1["GT 999001122334 x3 1025 to 2050 / 2050 to 1025 reverse-pair heuristic"]
    end
    batch --> rt0
    batch --> rt1
    batch --> rt2
    batch --> rt3
    batch --> unm
    batch --> inv
    rt1 -.-> dup0
    rt1 -.->|"heuristic pair"| dup1
```

Mermaid sequence hops (`--mermaid-style sequence`) show the top findings, ordered by
occurrences, as `Client -> GT Inspector -> Route` exchanges. When the node budget
(`--mermaid-max-nodes`, default 25) cuts content, both a Mermaid comment and a visible
Markdown note say so.

CSV (`--format csv`, first rows):

```
line,valid,dup_status,framing_used,format,gti,address_indicator,translation_type,numbering_plan,encoding_scheme,nature_of_address,odd_flag,ssn,digits,digit_count,padding_octets,opc,dpc,sls,header_offset_nibbles,header_offset_bytes,matched_prefix,route_target,framing_issues,framing_notes,issues,warnings
12,true,first,legacy,F4,4,18,0,1,2,4,false,6,999001122334,12,0,1025,2050,5,8,4,99900,ROUTE-CHARLIE,,,,
13,true,unique,legacy,F4,4,18,0,1,1,4,true,8,99900112233,11,0,2050,1025,3,8,4,99900,ROUTE-CHARLIE,,,,
```

JSON (`--format json`): fixed key order. It includes `tool` (name and version), `framing`, `header_offset` (exact nibbles and bytes), `mtp3`, `stats` (with the duplicate counters), `records` (each with `dup_status`, `framing_used`, `framing_issues`, `framing_notes`, `issues` and `warnings`), and `findings`. `null` marks fields that do not apply to a record's GT format.

## Native Windows GUI (`sccp-gt-win32.exe`)

The native Win32 GUI is a desktop application, not a web view or command-line mode. It uses the same parser, analysis, portable model, and report-generation code as the CLI. It does not accept the CLI's `--file`, `--format`, `--framing`, or `--strict` switches; use its controls instead.

The window provides:

- A hex input box, **Load File...**, and **Load Prefixes CSV...**.
- A numeric header offset with **bytes** or **nibbles** selection. Nibble values are skipped exactly; an odd nibble offset is reported as a framing note unless **Strict** is checked, in which case it is rejected.
- A framing selector: **auto**, **raw SCCP address**, **mtp3-itu**, **mtp3-ansi**, or **legacy**. The default is **auto**.
- A **Strict** checkbox, **Analyze** action, summary KPIs, and record filters for All, Matched, Unmatched, Invalid, and Duplicates.
- A read-only Markdown report with **Copy Report** and **Save .md...**.

Use synthetic or sanitized inputs only. The application does not sanitize original subscriber or operator data. Its opt-in masking mode masks decoded GT digits and longer route prefixes in displayed results and exports, and suppresses raw-hex fields where applicable; it is not source anonymization. It reads the selected local files and makes no network connections. Hex input files are limited to 8 MiB and prefix tables to 256 KiB. Analysis runs on the window thread, so very large inputs can temporarily make the window unresponsive.

### Build with MSVC (native Windows)

Requirements: Visual Studio 2022 with the **Desktop development with C++** workload and CMake 3.21 or newer (the Visual Studio 17 2022 generator requires CMake 3.21).

```bat
cmake -S . -B build-msvc -G "Visual Studio 17 2022" -A x64
cmake --build build-msvc --config Release
build-msvc\Release\sccp-gt-win32.exe
```

The same CMake build also creates the console CLI and portable test executables (unless their CMake options are disabled). Run the native tests from the build directory:

```bat
cd build-msvc
ctest -C Release --output-on-failure
cd ..
```

### Cross-compile the Win32 GUI from Linux with MinGW-w64

Install CMake and MinGW-w64:

- Arch Linux: `sudo pacman -S --needed cmake mingw-w64-gcc`
- Debian / Ubuntu: `sudo apt install cmake g++-mingw-w64-x86-64`

Configure and build only the native GUI target:

```sh
cmake -S . -B build-win \
  -DCMAKE_TOOLCHAIN_FILE=cmake/toolchains/mingw-w64-x86_64.cmake \
  -DCMAKE_BUILD_TYPE=Release
cmake --build build-win --target sccp-gt-win32 -j"$(nproc)"
```

The output is `build-win/sccp-gt-win32.exe`. The CMake MinGW configuration also links the console CLI statically against the MinGW GCC/C++ runtimes, so a default all-target build produces both `build-win/sccp-gt-inspector.exe` and `build-win/sccp-gt-win32.exe` without MinGW runtime DLL dependencies. Windows system libraries remain operating-system dependencies. A cross-compiled Windows executable cannot be launched natively on Linux; copy it to Windows to run it. For a native MSYS2 MinGW64 build, configure with `-G "MinGW Makefiles"` and omit the Linux cross-toolchain file.

The local web GUI (`sccp-gt-gui`) is a separate Makefile target and is not the native Win32 application.

## Optional localhost web GUI

The optional `sccp-gt-gui` executable serves a local browser interface and is built by the Makefile, not by CMake:

```sh
make gui
./build/sccp-gt-gui
```

The server binds to `127.0.0.1` only. The default `--port 0` asks the OS for a free port; the program prints the selected address and a per-run session URL:

```text
sccp-gt-gui listening on 127.0.0.1:52817
open: http://127.0.0.1:52817/#token=...
Keep this URL private. Press Ctrl-C to stop.
```

Open the exact URL printed by the running process in a browser on the same machine. The token is carried in the URL fragment and is sent by the page with analysis requests. Keep the URL private. The page removes the fragment from the address bar after reading it; if you reload and the token is no longer present, reopen the URL printed in the terminal. There is no `--host` option and the listener must not be exposed through port forwarding, a reverse proxy, or a container-published port.

### GUI command-line options

```sh
./build/sccp-gt-gui --help
./build/sccp-gt-gui --port 8765
./build/sccp-gt-gui --mermaid-js /path/to/mermaid.min.js
./build/sccp-gt-gui --port 8765 --mermaid-js /path/to/mermaid.min.js
```

- `--port N`: TCP port from 0 to 65535; 0 (the default) chooses a free port.
- `--mermaid-js PATH`: read a local `mermaid.min.js` bundle, version 10 or later, to render diagrams. The project does not download or ship Mermaid. Without this option, the page displays the Mermaid source instead of drawing it.
- `-h` / `--help`: show GUI help.
- `--host` is deliberately unsupported; the server always binds to loopback.

The browser GUI supports byte or nibble offsets, the framing modes `auto`, `raw`, `mtp3-itu`, `mtp3-ansi`, and `legacy`, strict alignment handling, prefix routing, record filters, and Markdown / JSON downloads. It uses the shared C++ core.

Run its request-layer tests with:

```sh
make gui-test
```

The `make gui` target builds the server but does not start it. Press Ctrl-C in the server terminal to stop a running instance.

### Security boundary

| Control | What it prevents |
| --- | --- |
| Binds `127.0.0.1` only; there is no `--host` option | Access from other machines |
| Validates the `Host` header against loopback and the selected port | Requests through an unexpected host name |
| Per-run token in the printed URL fragment, required in `X-GUI-Token` for analysis requests | Unauthenticated analysis requests |
| Validates `Origin` when present and sends no CORS headers | Cross-origin form posts and reads |
| Uses `script-src 'self'`, no inline scripts / event handlers, and renders report text with `textContent` | Script injection through input or report text |
| Browser reads selected files and sends their text; the server does not open arbitrary client paths | Server-side file disclosure |

The GUI is a local single-user tool, not a network service. Requests are handled one at a time. There is no TLS; traffic stays on the loopback interface. Use synthetic or sanitized dumps. The GUI includes an opt-in identifier-masking toggle. Masking is off by default and masks successfully decoded GT digits and long GT prefixes in visible records and reports; it does not sanitize source input, arbitrary identifiers hidden in files, or visible OPC/DPC, SSN, short prefixes, and protocol metadata. Do not publish reports based on real subscriber data.

## Published release v1.0.2

Version 1.0.2 was published on **2026-12-29**. The GitHub Release provides the Linux x86_64 archive, Windows x86_64 archive, and `SHA256SUMS.txt` manifest:

- [Linux CLI + localhost GUI archive](https://github.com/humo8dy/sccp-gt-inspector/releases/download/v1.0.2/sccp-gt-inspector-1.0.2-linux-x86_64.tar.gz)
- [Windows CLI + native Win32 GUI archive](https://github.com/humo8dy/sccp-gt-inspector/releases/download/v1.0.2/sccp-gt-inspector-1.0.2-windows-x86_64.zip)
- [SHA256SUMS.txt](https://github.com/humo8dy/sccp-gt-inspector/releases/download/v1.0.2/SHA256SUMS.txt)

Download the files from the [v1.0.2 GitHub Release](https://github.com/humo8dy/sccp-gt-inspector/releases/tag/v1.0.2), then verify the archives before extracting:

```sh
gh release download v1.0.2 --repo humo8dy/sccp-gt-inspector --dir "$HOME/Downloads/sccp-gt-inspector-v1.0.2"
cd "$HOME/Downloads/sccp-gt-inspector-v1.0.2"
sha256sum -c SHA256SUMS.txt
tar -xzf sccp-gt-inspector-1.0.2-linux-x86_64.tar.gz
```

The release workflow is now configured to create GitHub build-provenance attestations for future tags. The published v1.0.2 assets predate that enhancement. A provenance attestation is not an SBOM or a detached cryptographic signature. See [Privacy and masking](privacy.md), [release details](RELEASES.md), and [SECURITY.md](../SECURITY.md).

## Exit codes

| Code | Meaning |
| --- | --- |
| 0 | Success |
| 1 | Runtime or parse error (unreadable file, bad prefix table, write failure), or `--strict` with invalid records |
| 2 | Command-line usage error |

## Roadmap

The dated, prioritized roadmap is maintained in [docs/roadmap.md](roadmap.md). It distinguishes planned capture ingestion, loop-detection improvements, report snapshots/coverage, Docker packaging, and provenance/SBOM work from capabilities shipped in v1.0.2.


## Expected routing audit (v1.0.2)

Use `--routing-table data/sample_routing_expectations.csv` to compare observed MTP3 DPC and SCCP SSN values using longest-prefix matching. See [routing audit format](routing-audit.md).
