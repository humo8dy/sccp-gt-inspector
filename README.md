# sccp-gt-inspector

Version 1.0.1.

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

Target: Linux with GCC, C++17. Built with `g++ -std=c++17 -Wall -Wextra -Wpedantic -O2`
with zero warnings.

## Features

- Decodes SCCP Address Indicator, point code, SSN, and GT Formats 1 to 4 (GTI 1-4, Q.713).
- BCD digit decoding with first-digit-in-low-nibble packing, filler handling, and odd/even parity checks.
- Optional MTP3 routing label extraction (ITU 4-byte or ANSI 7-byte), flagged as inferred and partial.
- Framing modes (`--framing legacy|raw|mtp3-itu|mtp3-ansi|auto`) and exact byte or nibble header offsets.
- Longest-prefix routing from a CSV table.
- Duplicate classification by decoded GT digits (Unique, First, Repeat), plus ping-pong or loop detection across OPC/DPC pairs.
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
src/gt_analysis.cpp        statistics, duplicate and ping-pong detection, report builder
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
tests/test_runner.cpp      dependency-free unit tests (142 checks)
tests/test_gui.cpp         GUI request-layer tests (make gui-test)
tests/test_model.cpp        model layer tests (make model-test)
CMakeLists.txt              alternative build: CLI, tests, and the Win32 GUI on Windows
cmake/toolchains/          MinGW-w64 cross-compile toolchain file
data/sample_gt.txt         synthetic GT dump with valid, duplicate, and invalid records
data/sample_prefixes.csv   synthetic longest-prefix table
Makefile                   all, test, demo, install, clean
```

## Build, test, and run

```sh
make            # build build/sccp-gt-inspector
make test       # build and run the unit tests
make demo       # run against data/sample_gt.txt
make install    # install to $(PREFIX)/bin (default /usr/local); DESTDIR supported
make gui        # optional: build build/sccp-gt-gui (not part of make all)
make gui-test   # optional: run the GUI request-layer tests
make model-test   # run the portable model layer tests
make clean
```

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

## Header offsets and MTP3 assumptions

`--offset-bytes N` skips N bytes at the start of each record. `--offset-nibbles N` skips
exactly N nibbles. An odd count is kept exact: the SCCP address then starts mid-octet and
the remaining nibbles are re-packed into whole octets. `--strict` rejects odd nibble offsets.

Each record is expected to look like this:

```
[ skipped header ][ SCCP address ]
                   AI (1)  [PC (2)]  [SSN (1)]  GT header  BCD digits
```

If `--extract-mtp3` is set, the skipped header is read as an MTP3 routing label:

| Variant | Label size | Layout (little-endian) |
| --- | --- | --- |
| `itu` (default) | 4 bytes | 14-bit DPC, 14-bit OPC, 4-bit SLS in one 32-bit word |
| `ansi` | 7 bytes | 24-bit DPC, 24-bit OPC, 8-bit SLS |

Limits of this extraction:

- The label is assumed to be the first bytes of the skipped header.
- The Service Information Octet and full MSU framing are not parsed.
- Routing values are always marked `inferred`, and reports state the partial scope.
- A zero offset, or a skipped header shorter than the label, adds a framing note and no routing context. It is never a warning or a GT issue.

### Framing modes (version 1.0.1)

| Mode | What it means | Routing label |
| --- | --- | --- |
| `legacy` (default) | The offset skips bytes; with `--extract-mtp3` the label is read from the skipped header. | optional |
| `raw` | The line is an SCCP address after the offset. | none |
| `mtp3-itu` | A 4-byte ITU label follows the offset, then the SCCP address. | required |
| `mtp3-ansi` | A 7-byte ANSI label follows the offset, then the SCCP address. | required |
| `auto` | Raw first; if that does not decode and an ITU label followed by an SCCP address does, that is used and marked `(auto)`. | detected |

Framing problems (for example a record too short for the chosen label) make the record invalid and appear in
`framing_issues`. Framing notes appear in `framing_notes` and never make a record invalid. GT problems appear in
`issues`, and non-fatal observations in `warnings`. The three lists are reported separately everywhere.

## GT decoding notes

| GTI | Format | Octets after the Address Indicator, point code, and SSN |
| --- | --- | --- |
| 1 | F1 | NAI (bit 8 odd/even, bits 7 to 1 nature of address), digits |
| 2 | F2 | Translation type, digits |
| 3 | F3 | Translation type, NP/ES (high nibble NP, low nibble ES), digits |
| 4 | F4 | Translation type, NP/ES, NAI, digits |

Digit rules:

- BCD packing puts the first digit in the low nibble. A final high-nibble `F` is filler and marks an odd digit count.
- A filler nibble anywhere else is an error; the message points at the framing, which is the usual cause.
- Trailing 0xFF octets are padding: they are ignored, counted in `padding_octets`, and reported as a warning.
- The 15-digit E.164 maximum is counted on decoded digits. The filler nibble is not counted.
- Values `A` to `E` decode as `*`, `#`, `a`, `b`, `c` and produce a warning.
- The odd/even flag from the NAI octet and the encoding scheme (1 = odd, 2 = even) must agree with the decoded digit count. A mismatch makes the record invalid.
- More than 15 digits is invalid.
- Unsupported GTI values (0 and 5 to 15) are invalid.

Records with a truncated header are reported with the number of octets expected and available.

## Duplicates (version 1.0.1)

Only valid records are compared. Records are grouped by decoded GT digits, regardless of route:

- a group of one is `Unique`;
- in a group of two or more, the first record is `First` and every later record is `Repeat`.

The counters come from the same groups, so they always agree with the rows:

- `Unique GT digit strings` = distinct digits; `Duplicate hits (repeats)` = `Repeat` rows;
- `Duplicate groups` = digit strings that occur more than once;
- `Rows in duplicate groups` = `First` + `Repeat` rows, which is what the Duplicates filter shows;
- invariants: valid = unique + duplicate hits, and rows in duplicate groups = duplicate hits + duplicate groups.

Route findings (the same GT on the same OPC/DPC pair, or a ping-pong pair) are a separate, more detailed layer. Their records are always duplicate rows, but a duplicate need not have a route finding.

## CLI usage

```sh
# Table output with prefix routing and the MTP3 label skipped
build/sccp-gt-inspector --file data/sample_gt.txt --offset-bytes 4 --extract-mtp3 \
    --prefixes data/sample_prefixes.csv

# One record, JSON
build/sccp-gt-inspector --hex "02 48 00 51 12 06 00 12 08 99 09 10 21 32 43" \
    --offset-bytes 4 --extract-mtp3 --format json

# Full Markdown report with flowchart and sequence diagrams, plus CSV on stdout
build/sccp-gt-inspector --file data/sample_gt.txt --offset-bytes 4 --extract-mtp3 \
    --prefixes data/sample_prefixes.csv --report-md build/report.md --mermaid-style both --format csv

# Raw SCCP address dumps (no routing label), version 1.0.1 framing
build/sccp-gt-inspector --file dump.txt --framing raw --format csv

# CI gate: fail if any record is invalid
build/sccp-gt-inspector --file data/sample_gt.txt --offset-bytes 4 --strict --format csv --output build/out.csv
```

Input files: one hex dump per line. Spaces, `:`, and `-` are ignored, and a leading `0x`
is allowed. `#` starts a comment, either on its own line or after data. Blank lines are
skipped. **Line numbers in reports are physical file lines**, so comments and blank
lines are counted.

Prefix tables: `prefix,target[,note]`, with decimal prefixes; a leading `+` is accepted. A header row is
allowed only as the first non-comment row, and its first field must be the word `prefix` (any case). Any other
non-digit prefix is an error, so a rule is never dropped silently. Duplicate prefixes are rejected. Quoted
fields may contain commas.

Full option list: `build/sccp-gt-inspector --help`.

## Interactive mode

```sh
build/sccp-gt-inspector --interactive --file data/sample_gt.txt --prefixes data/sample_prefixes.csv
```

Commands accept an argument on the same line (`F 12`, `A 4`, `M itu`) or prompt for one:

| Key | Action |
| --- | --- |
| `P` | Load a prefix table |
| `G` | Load a GT input file |
| `A` | Set the header offset in bytes and show the first record's skipped header, which is the runtime offset inspection |
| `M` | Set MTP3 mode: `itu`, `ansi`, or `off` |
| `C` | Toggle strict mode |
| `S` | Show statistics |
| `L` | List decoded records as a table |
| `F` | Show one record by its file line number |
| `D` | Show duplicate and loop findings |
| `E` | Export a Markdown report to a path |
| `H` | Show the menu |
| `Q` | Quit |

Typical session:

```
Command> A 4
resolved offset: 8 nibble(s)
first record skipped header: 02480051 (valid: yes)

Command> F 12
Line 12 | valid: yes | format: F4
  raw hex       : 024800511206001208990910213243
  header offset : 4 byte(s), skipped 02480051
```

End of input (Ctrl-D) exits cleanly, and unknown or malformed input shows a message
without stopping the session.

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
        dup1["GT 999001122334 x3 1025 to 2050 / 2050 to 1025 loop suspect"]
    end
    batch --> rt0
    batch --> rt1
    batch --> rt2
    batch --> rt3
    batch --> unm
    batch --> inv
    rt1 -.-> dup0
    rt1 -.->|"loop"| dup1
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

`sccp-gt-win32.exe` is a native Win32 window. It has no web view, no HTTP server and no third-party GUI framework. It uses the same parser, analysis and report code as the CLI, through the shared model layer.

What it shows:

- A hex input box and **Load File...** (standard open dialog) for dumps, and **Load Prefixes CSV...** for the routing table.
- Header offset in bytes or nibbles, a framing choice (auto, raw SCCP address, mtp3-itu, mtp3-ansi, legacy), and a **Strict** toggle.
- Summary cards for total, valid, invalid, unique GT, duplicates, matched, unmatched, and digit-length mean, min, and max.
- A list of decoded records with a **Show** filter for All, Matched, Unmatched, Invalid, and Duplicates.
- A read-only Markdown report, including the Mermaid block, with **Copy Report** (clipboard) and **Save .md...** (standard save dialog).

The window resizes with its contents and follows monitor DPI changes.

### Build with MSVC (Windows)

Requirements: Visual Studio 2022 with the "Desktop development with C++" workload, and CMake 3.16 or newer.

```bat
cmake -S . -B build-msvc -G "Visual Studio 17 2022" -A x64
cmake --build build-msvc --config Release
build-msvc\Release\sccp-gt-win32.exe
```

The console CLI is built as `build-msvc\Release\sccp-gt-inspector.exe`. To run the unit tests:

```bat
cd build-msvc
ctest -C Release
```

### Cross-compile from Linux with MinGW-w64

Install CMake and the MinGW-w64 toolchain:

- Arch Linux: `sudo pacman -S --needed cmake mingw-w64-gcc`
- Debian/Ubuntu: `sudo apt install cmake g++-mingw-w64-x86-64`

Then configure with the toolchain file and build:

```sh
cmake -S . -B build-win -DCMAKE_TOOLCHAIN_FILE=cmake/toolchains/mingw-w64-x86_64.cmake -DCMAKE_BUILD_TYPE=Release
cmake --build build-win -j
```

The output is `build-win/sccp-gt-win32.exe`. It is linked statically against the MinGW runtime, so it can be copied to a Windows machine and run there without extra DLLs.

To build natively with MinGW-w64 on Windows instead, run the same `cmake -S . -B build-mingw -G "MinGW Makefiles"` configure step from an MSYS2 MinGW64 shell, without the toolchain file.

### Using the GUI

1. Click **Load File...** and choose a sanitized hex dump, or paste one into the input box (one record per line; `#` starts a comment).
2. Optionally click **Load Prefixes CSV...** and choose a `prefix,target[,note]` table.
3. Choose the offset unit and value, the MTP3 label, and **Strict** if you want misaligned offsets treated as errors.
4. Click **Analyze**. Use **Show** to filter the record list.
5. Use **Copy Report** or **Save .md...** to keep the Markdown report.

### Input and data handling

Use synthetic or sanitized data only. The program reads the files you choose and makes no network connections. It does not redact anything, so remove subscriber or operator information before loading a dump.

Limits: hex files up to 8 MiB, prefix tables up to 256 KiB. Analysis runs on the window's thread, so very large inputs can make the window unresponsive until it finishes.

Colour output is off in the CLI on Windows, because the classic console does not interpret the ANSI colour codes the tool writes.


## Optional local GUI

`sccp-gt-gui` is a separate program that serves a small web interface on `127.0.0.1`. It uses the same parser, analysis, and report code as the CLI and has its own build target. `make`, `make test`, `make demo`, and `make install` are unchanged.

```sh
make gui                                    # build build/sccp-gt-gui
build/sccp-gt-gui                           # free port, diagrams off
build/sccp-gt-gui --port 8765 --mermaid-js /path/to/mermaid.min.js
make gui-test                               # GUI request-layer tests
```

The program prints a URL that carries the session token in its fragment:

```
open: http://127.0.0.1:52817/#token=...
```

Open that exact URL in a browser on the same machine. The page removes the token from the address bar once it has read it, so after a reload, reopen the URL from the terminal. Press Ctrl-C to stop.

What the page does:

- Paste a hex dump or load a file, and paste or load a prefix CSV. The browser reads the file and sends its text. The server never opens a path you name.
- Set the header offset in bytes or nibbles, the framing (auto, raw, mtp3-itu, mtp3-ansi, or legacy), the strict toggle, and the diagram style (flow, sequence, or both). The offset defaults to 0 and the framing to auto.
- Summary cards for total, valid, invalid, unique GT, duplicates, matched, unmatched, and digit-length mean, min, and max.
- A records table with filters for All, Matched, Unmatched, Invalid, and Duplicate.
- A rendered report preview with Mermaid diagrams, a Markdown source view, and buttons to copy the Markdown or download the Markdown or JSON.

### Mermaid diagrams

The project does not download or ship Mermaid. To draw diagrams, get `mermaid.min.js` (version 10 or later) from the Mermaid project, check it against the checksum the project publishes, and pass its path with `--mermaid-js`. Without it the page shows the Mermaid source instead. The page initialises Mermaid with `securityLevel: "strict"`.

### Security boundary

| Control | What it prevents |
| --- | --- |
| Binds `127.0.0.1` only; there is no `--host` option | access from other machines |
| `Host` must be `127.0.0.1` or `localhost` on the bound port | DNS-rebinding pages reading or driving the GUI |
| Per-run token in the URL fragment, required in `X-GUI-Token` for analysis | cross-site requests, and other local users reading the page |
| `Origin` must match when present | cross-site form posts |
| No CORS headers; `script-src 'self'`; no inline scripts or event handlers | cross-origin reads and injected script |
| The server never opens paths; uploads are read by the browser | server-side file disclosure |
| Caps: 16 KiB request head, 4 MiB body, 10,000 records, 8,192 characters per line, 256 KiB prefix table, 5 second socket timeout | resource exhaustion |
| Report text is shown with `textContent`, never parsed as HTML | script injection through record or route names |

Limits to know about:

- It is a local tool, not a service. Requests are handled one at a time, so a slow client can delay others by up to five seconds.
- The token is printed to the terminal. Anyone who can read that terminal, or who runs code as your user, already has access.
- Do not expose the port through SSH port forwarding, a reverse proxy, or a container that publishes it. The protections assume the browser and the server share one machine.
- There is no TLS. Traffic stays on the loopback interface.
- Use synthetic or sanitized dumps. The GUI does not redact anything.

Exit codes for `sccp-gt-gui`: 0 normal stop, 1 setup or runtime error (for example a busy port or an unreadable Mermaid bundle), 2 usage error.


## Exit codes

| Code | Meaning |
| --- | --- |
| 0 | Success |
| 1 | Runtime or parse error (unreadable file, bad prefix table, write failure), or `--strict` with invalid records |
| 2 | Command-line usage error |

## Roadmap

- Parse the Service Information Octet and full MSU framing so MTP3 routing is no longer inferred.
- Support multi-record captures with per-record offsets.
- Add a configurable table of SSN names and translation-type meanings.
- Extend duplicate detection to a time window when timestamps are present.
- Package for Arch Linux (PKGBUILD) and add a CI workflow that runs `make test` under sanitizers.
