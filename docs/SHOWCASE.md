# Visual Showcase — sccp-gt-inspector v1.0.1

A visual overview of the C++17 SCCP Global Title Inspector: the parsing pipeline, shared core, three front ends, and the audit/report output.

<p align="center">
  <img src="../assets/logo.svg" width="112" height="112" alt="sccp-gt-inspector geometric routing emblem">
</p>

<p align="center">
  <a href="../README.md">Project README</a> ·
  <a href="https://github.com/humo8dy/sccp-gt-inspector">Source on GitHub</a> ·
  <a href="https://github.com/humo8dy/sccp-gt-inspector/releases/tag/v1.0.1">Release v1.0.1</a>
</p>

## Build identity and targets

<p align="center">
  <a href="https://isocpp.org/"><img src="https://img.shields.io/badge/C%2B%2B-17-00599C?style=flat-square&amp;logo=cplusplus&amp;logoColor=white" alt="C++17"></a>
  <a href="../README.md#linux-with-gnu-make"><img src="https://img.shields.io/badge/Linux-CLI-FCC624?style=flat-square&amp;logo=linux&amp;logoColor=161616" alt="Linux CLI"></a>
  <a href="../README.md#optional-localhost-web-gui"><img src="https://img.shields.io/badge/Optional-Localhost_GUI-0F8B78?style=flat-square" alt="Optional localhost GUI"></a>
  <a href="../README.md#native-windows-gui-sccp-gt-win32exe"><img src="https://img.shields.io/badge/Native-Win32_v1.0.1-2676C7?style=flat-square&amp;logo=windows11&amp;logoColor=white" alt="Native Win32 GUI version 1.0.1"></a>
  <img src="https://img.shields.io/badge/Synthetic-Fixtures_Only-D68A2E?style=flat-square" alt="Synthetic fixtures only">
</p>

![sccp-gt-inspector v1.0.1 pipeline banner](../assets/banner.svg)

> Historical visual showcase for v1.0.1. The optional GT masking controls were added in v1.0.2 and are not depicted in these v1.0.1 mockups.

## Shared architecture

![Shared C++17 core architecture showing the CLI, localhost GUI and Win32 GUI using one parser and analysis pipeline](../assets/architecture.svg)

The front ends share the same C++17 parsing and audit logic:

- **`gt_inspector`** normalizes hex input, applies exact header offsets and framing, reads optional MTP3 routing labels, then validates SCCP / GT fields and BCD digits.
- **`gt_analysis`** applies longest-prefix routing and groups valid records by decoded GT digits. It separately reports repeated OPC/DPC routes and heuristic reverse-route pair findings; these do not prove a signalling loop.
- **`gt_export`** renders the same report model as terminal tables, Markdown, Mermaid flowcharts and sequence diagrams, JSON, and CSV.
- **`gt_model`** is the portable model adapter used by the graphical front ends and tests. It invokes the shared report pipeline and exposes KPIs, filters, and record cells; it is not a second parser.

The Linux CLI uses the core APIs directly. The optional localhost web GUI and native Win32 GUI use the portable model layer, which delegates to that same core. The browser GUI is loopback-only (`127.0.0.1`).

## Visual walkthrough

The cards below are illustrative text mockups of the program's output and controls, not screenshots. The sample GT and route pair shown are taken from the repository's synthetic fixtures.

<table>
  <tr>
    <td width="33%" valign="top">
      <h3>01 / Linux CLI</h3>
      <pre>
$ sccp-gt-inspector --file data/sample_gt.txt \
    --offset-bytes 4 --extract-mtp3 \
    --prefixes data/sample_prefixes.csv

sccp-gt-inspector 1.0.1
TOTAL 13   VALID 9   INVALID 4
UNIQUE 7   DUP HITS 2   DUP ROWS 3

LINE  GT DIGITS       DUP      OPC -> DPC
R1    999001122334    first    1025 -> 2050
R6    999001122334    repeat   1025 -> 2050
R7    999001122334    repeat   2050 -> 1025

Route findings: 2
      </pre>
      <p><strong>Focus:</strong> repeatable batch inspection, offset selection, prefix matching, and readable terminal tables.</p>
    </td>
    <td width="33%" valign="top">
      <h3>02 / Optional localhost GUI</h3>
      <pre>
┌──────────────────────────────────┐
│ SCCP GT INSPECTOR                │
│ Offset: [ 4 ] bytes              │
│ Framing: [ legacy           ▾ ]  │
│                                  │
│ SUMMARY                          │
│ Total 13  Valid 9  Invalid 4     │
│ Unique 7  Repeats 2              │
├──────────────────────────────────┤
│ Records  [All ▾]                 │
│ 999001122334  first              │
│ 999001122334  repeat             │
│ 999001122334  repeat             │
├──────────────────────────────────┤
│ Markdown report preview         │
│ [Copy] [Download .md] [JSON]     │
└──────────────────────────────────┘
      </pre>
      <p><strong>Focus:</strong> browser-based filtering and report preview. The server binds to <code>127.0.0.1</code> and uses a per-run URL-fragment session token.</p>
    </td>
    <td width="33%" valign="top">
      <h3>03 / Native Win32 GUI</h3>
      <pre>
┌ sccp-gt-inspector 1.0.1 ─────────┐
│ Header offset [4] bytes  Strict □│
│ Framing [ auto              ▾ ]  │
│ [Load File] [Prefixes CSV] [Go]  │
├──────────────────────────────────┤
│ SUMMARY                          │
│ 13 total | 9 valid | 4 invalid   │
│ 7 unique | 2 repeat hits         │
├──────────────────────────────────┤
│ Show [Duplicates             ▾ ] │
│ Line  Dup      GT digits         │
│ R1    first    999001122334      │
│ R6    repeat   999001122334      │
│ R7    repeat   999001122334      │
├──────────────────────────────────┤
│ Markdown report                  │
│ [Copy Report] [Save .md...]      │
└──────────────────────────────────┘
      </pre>
      <p><strong>Focus:</strong> a native Windows desktop front end with offset units, framing selection, strict handling, record filters, and report actions.</p>
    </td>
  </tr>
</table>

### Example report table

The following excerpt uses the synthetic GT `999001122334`. Duplicate status is assigned to valid records by decoded GT digits, while route findings add the OPC/DPC context.

| Synthetic record | GT digits | Duplicate status | OPC → DPC | Prefix target |
| --- | --- | --- | --- | --- |
| R1 | `999001122334` | `first` | `1025 → 2050` | `ROUTE-CHARLIE` |
| R6 | `999001122334` | `repeat` | `1025 → 2050` | `ROUTE-CHARLIE` |
| R7 | `999001122334` | `repeat` | `2050 → 1025` | `ROUTE-CHARLIE` |

## Mermaid: from decoded GT to route finding

This flowchart is a compact example of the report relationship between decoding, longest-prefix matching, duplicate grouping, and route-pair review.

```mermaid
flowchart LR
    IN["Synthetic input<br/>GT 999001122334"] --> DEC["SCCP / BCD validation"]
    DEC --> PFX["Longest prefix<br/>99900"]
    PFX --> TARGET["ROUTE-CHARLIE"]
    TARGET --> DUP["Valid digit group<br/>first + 2 repeats"]
    DUP --> ROUTE["OPC/DPC audit"]
    ROUTE --> LOOP["1025 → 2050<br/>2050 → 1025"]
    LOOP --> FIND["Ping-pong finding<br/>possible loop"]
```

## Mermaid: sequence view of a synthetic ping-pong pair

The same synthetic GT is observed across a forward and reverse OPC/DPC pair. A reverse pair is surfaced as a possible loop finding; it is an audit observation, not proof of a live network fault.

```mermaid
sequenceDiagram
    participant S as Synthetic SCCP Source
    participant I as GT Inspector
    participant R as Synthetic Prefix Route
    Note over S,R: Synthetic fixture only — no live operator data
    S->>I: GT 999001122334 / OPC 1025 / DPC 2050
    I->>R: Longest-prefix lookup: 99900
    R-->>I: ROUTE-CHARLIE
    S->>I: Same GT / OPC 2050 / DPC 1025
    I->>I: Compare reverse OPC/DPC pair
    I-->>S: Ping-pong finding — possible loop
```

## Before vs. after the v1.0.1 audit

| Audit area | Earlier behavior / gap | v1.0.1 behavior |
| --- | --- | --- |
| Header offsets and framing bounds | Odd nibble offsets were truncated to whole bytes. A zero offset with legacy MTP3 extraction could also be described as a routing-label warning. | `--offset-nibbles N` skips exactly N nibbles; `--strict` rejects odd alignment. Offset overruns and truncated explicit MTP3 labels are framing issues, while a short legacy skipped header is an informational framing note and SCCP decoding continues at the selected offset. |
| BCD parity and digit diagnostics | Trailing `0xFF` padding could be mistaken for an invalid filler nibble. | Trailing `0xFF` octets are counted as padding and reported as warnings. A misplaced `F` filler, NAI odd/even mismatch, encoding-scheme parity mismatch, or more than 15 decoded digits is an invalid-record issue. Unsupported parity encoding schemes and non-decimal TBCD symbols are warnings. |
| Duplicate and ping-pong visibility | Duplicate counters and per-row duplicate flags could disagree because they were derived from different route-based rules. | Valid records are grouped once by decoded GT digits and classified `unique`, `first`, or `repeat`. Same-route duplicates and heuristic forward/reverse OPC/DPC pair findings are reported as a separate route-detail layer; a reverse pair can represent normal response routing. |

## Release and data boundaries

- Source: [`main` branch](https://github.com/humo8dy/sccp-gt-inspector/tree/main)
- Release: [`v1.0.1`](https://github.com/humo8dy/sccp-gt-inspector/releases/tag/v1.0.1)
- Documentation: [README build and usage instructions](../README.md) and [Release notes](../CHANGELOG.md)

> **Synthetic fixtures only.** Every record and Global Title in `data/sample_gt.txt`, `data/sample_prefixes.csv`, the mockups, and the Mermaid examples is synthetic. The project does not include real subscriber identifiers, production Global Titles, operator routing plans, or live network captures. This v1.0.1 showcase predates the v1.0.2 opt-in GT output masking; that masking is not source-file anonymization and does not sanitize arbitrary identifiers or metadata. Use synthetic or properly sanitized data only.

The visual layer is documentation and static SVG artwork. It adds no runtime dependency, generated executable, archive, captured traffic, or live network information.
