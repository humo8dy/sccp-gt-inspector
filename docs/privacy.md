# Privacy and identifier masking

## Sharing warning

**Before sharing a report or export outside your team, enable `--mask-identifiers` or the matching GUI toggle.** Masking is **off by default** to preserve existing CLI, GUI, and export behavior.

Masking is not anonymization and does not make real subscriber data safe to publish. Never publish a report derived from real subscriber information. Sanitize or replace source data with synthetic input before sharing, attaching, or committing it.

## Enabling masking

CLI:

```sh
sccp-gt-inspector --file input.txt --format json --mask-identifiers
```

The web GUI and native Win32 GUI expose a **Mask GT digits** toggle. The interactive CLI menu uses `R` to toggle masking for the current session.

## Masking rule and what remains visible

For a successfully decoded GT longer than five digits, masking retains the first three and last two digits and replaces the middle digits with `*`. GTs of five digits or fewer are fully masked. The output preserves the original digit length.

Matched route prefixes of five digits or fewer remain visible as route-selection metadata; longer matched/audit prefixes use the same first-three/last-two masking rule.

The following remain visible and must be reviewed before sharing:
- OPC and DPC point codes.
- SSN, SLS, GTI, translation type, numbering plan, encoding scheme, and nature of address.
- Short route prefixes (five digits or fewer), route/action labels, notes, record counts, and digit-length statistics.
- Other protocol fields, free text, filenames, timestamps, metadata, or values not covered by GT masking.

Masking applies to successfully decoded GT strings and supported long-prefix fields in terminal tables, GUI record results, interactive details/findings, JSON, CSV, Markdown, and Mermaid. JSON exports do not include the original raw-hex payload; this does not sanitize the input file or unrelated metadata.

## Scope and limitations

Masking is a presentation/export transformation, **not source-file anonymization, subscriber-data discovery, or a security boundary**. The original input remains unchanged and is present in process memory while analysis runs. The parser masks GT digit strings it successfully decodes; it does not discover every IMSI, MSISDN, telephone number, identifier in free text, or value inside malformed/unparsed payloads.

A masked GT may still be linkable using visible route metadata, short prefixes, point codes, SSNs, and surrounding context. Do not treat masking as approval to publish operational data.

## Safe handling checklist

1. Prefer invented synthetic fixtures for examples, screenshots, tests, and demonstrations.
2. Sanitize or replace the source input before sharing it; masking does not modify source files.
3. Enable masking before exporting any report intended to leave the team.
4. Review OPC/DPC, SSN, short prefixes, notes, timestamps, metadata, filenames, and all other fields manually.
5. Do not commit or share real subscriber identifiers, production GTs, live signalling captures, or operator routing tables.

See [SECURITY.md](../SECURITY.md) for the localhost GUI boundary and [CONTRIBUTING.md](../CONTRIBUTING.md) for the synthetic-data policy.
