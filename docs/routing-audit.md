# Operator routing-table audit

**Available in v1.0.2 (CLI and interactive CLI).** The audit compares a decoded GT against an operator-supplied expected route table. It is separate from `--prefixes`, which continues to map GT prefixes to display targets.

## CSV format

The required columns are:

```csv
prefix,expected_dpc,ssn,action,notes
99900,2050,6,allow,Synthetic base route
999001,1025,8,review,Synthetic more-specific override
447700,2050,7,deny,Synthetic isolated test prefix
```

`prefix` is 1–15 decimal GT digits (a leading `+` is accepted); `expected_dpc` is an unsigned decimal point code; `ssn` is 0–255; `action` is a non-empty label; `notes` is optional. A header row is optional but, when present, begins with `prefix`. Duplicate prefixes are rejected. All checked-in data uses synthetic values only.

## CLI

```sh
./build/sccp-gt-inspector \
  --file data/sample_gt.txt \
  --offset-bytes 4 --extract-mtp3 \
  --routing-table data/sample_routing_expectations.csv \
  --format json --output routing-audit.json
```

The interactive menu accepts `T` to load or replace a routing-audit CSV. The new `--routing-table PATH` option is additive; the existing `--prefixes PATH` option and its CSV format are unchanged.

## Matching and findings

For each valid record with decoded GT digits, the analyzer chooses the longest matching prefix. Equal-length duplicate prefixes are rejected at import, so selection is deterministic. It compares the selected expected DPC with the observed MTP3 DPC and the expected SSN with the SCCP SSN. Results are `match`, `mismatch`, `no-entry`, or `insufficient-data`. A mismatch includes which observed field differs. Missing DPC or SSN never gets silently treated as a match. Invalid records are omitted from the audit because they do not have a trustworthy decoded GT.

Audit findings are appended to CSV columns; JSON gains a `routing_audit` object; Markdown and terminal table output include an audit summary and row details. When `--mask-identifiers` is active, decoded GTs and prefixes longer than five digits are masked in the audit output too.

The audit does not prove that a route is operationally correct, does not infer a DPC when MTP3 metadata is unavailable, and does not parse production routing databases automatically. It reports a deterministic comparison against the CSV supplied by the analyst. Raw SCCP-only inputs without an observed MTP3 DPC are reported as `insufficient-data` when an expected prefix is found.

**Synthetic-data rule:** do not add production GTs, point codes, subscriber identifiers, captures, or operator routing tables to fixtures, screenshots, issues, or pull requests.
