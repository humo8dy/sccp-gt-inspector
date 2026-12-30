# Privacy and identifier masking

## Scope

Version 1.0.2 adds opt-in masking for decoded SCCP Global Title digit strings. The option is **off by default** to preserve the previous CLI, GUI, and export behavior.

Enable it with:

```sh
sccp-gt-inspector --file input.txt --format json --mask-identifiers
```

The web GUI and native Win32 GUI expose a **Mask GT digits** toggle. The interactive CLI menu exposes `R` to toggle masking for the current session.

## Masking rule

For a GT of more than five digits, masking retains the first three and last two digits and replaces the middle digits with `*`. Short GTs of five digits or fewer are fully masked. Original digit length is preserved. For example:

- `999001122334` becomes `999*******34`.
- `12345` becomes `*****`.

Short matched routing prefixes (five digits or fewer) remain visible as route-selection metadata. Longer matched prefixes use the same masking rule. Point codes, SSN, SLS, GTI, translation type, numbering plan, encoding scheme, nature of address, record counts, and digit-length statistics remain visible.

Masking applies consistently to the terminal table, GUI record tables, interactive record details/findings, JSON, CSV, Markdown, and embedded Mermaid diagrams. JSON does not export the original raw hex payload; when masking is enabled, decoded GT digits and longer matched/audit prefixes are masked there as well. JSON includes `identifiers_masked` so consumers can detect the setting. A regression test checks that the synthetic full GT does not occur in any masked output format.

## Important limitations

Masking is a presentation/export transformation, **not source-file anonymization or a security boundary**. The original input remains in memory and the input file is unchanged. The parser only identifies GT digit strings it successfully decodes; it does not discover every possible MSISDN, IMSI, phone number, or arbitrary digit sequence in free text or malformed payloads. The web GUI does not persist or log input values intentionally, but local process memory contains the submitted data while analysis is running.

Always sanitize source inputs before sharing, publishing, attaching, or storing them in a repository. Do not use real subscriber information in fixtures, screenshots, logs, or issue reports. Keep masking enabled when exporting sanitized analysis that still needs structural GT length and prefix visibility.
