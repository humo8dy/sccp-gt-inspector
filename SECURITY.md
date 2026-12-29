# Security Policy

## Supported versions

Security fixes are intended for the current default branch and the latest
published release. Older releases may not receive fixes; users should upgrade
to the latest release when practical.

## Reporting a vulnerability

Please do not publish sensitive vulnerability details in a public issue.
Use GitHub's **Report a vulnerability** flow in the repository's Security tab
when private vulnerability reporting is enabled. If that option is not
available, contact the repository maintainer privately through the contact
route shown on the maintainer's GitHub profile before disclosing exploit
instructions publicly.

Include the affected version or commit, platform, the smallest safe
reproduction, expected and actual behaviour, and any relevant logs with
subscriber or operator data removed. Do not attach production signalling
captures or personal data.

There is no guaranteed response or remediation SLA. A public advisory or
release note should be coordinated with the maintainer where possible.

## Data-handling requirement

Use **synthetic or sanitized input only** in examples, tests, issues, pull
requests, screenshots, CI logs, and shared reports. SCCP Global Titles and
routing information can identify subscribers, services, or network topology.
The application does not automatically anonymize source input or arbitrary identifier-bearing text. v1.0.2 adds opt-in presentation masking for successfully decoded GT digits in supported results and exports; it is off by default and is not source-data anonymization.
A report may contain decoded GT digits, point codes, SSNs, route labels, prefix
targets, duplicate groups, and findings. Review generated files before sharing
them.

## Optional localhost GUI threat model

The optional Linux web GUI is a single-user local convenience tool, not a
network service or a hardened multi-user application. Its implemented
boundaries are:

- **Loopback binding:** it binds to `127.0.0.1` only. There is no configurable
  host option. It does not intentionally listen on a LAN interface.
- **Host validation:** each HTTP request must name `127.0.0.1` or `localhost`
  with the server's selected port in its `Host` header. This helps resist
  DNS-rebinding pages.
- **Origin validation:** when an `Origin` header is present, it must match the
  GUI origin (`http://127.0.0.1:<port>` or `http://localhost:<port>`).
- **Per-run session token:** the process creates a 128-bit token represented as
  32 hexadecimal characters. It prints the token in the URL fragment
  (`/#token=...`). The page reads the fragment and removes it from the address
  bar; browser requests to the analysis endpoint send the token in the
  `X-GUI-Token` header. URL fragments are not included in the HTTP request
  target or `Referer` header. The server compares the token without an
  early-exit byte comparison. Anyone who can read the launching terminal or
  execute code as the same user should be treated as having access.
- **Content Security Policy:** responses set
  `default-src 'none'; script-src 'self'; style-src 'self' 'unsafe-inline';
  img-src 'self' data: blob:; connect-src 'self'; font-src 'none';
  object-src 'none'; base-uri 'none'; form-action 'none'; frame-ancestors
  'none'`. Inline styles are allowed because Mermaid may emit SVG style
  attributes. The page uses same-origin scripts and renders report text as
  text, rather than interpreting it as HTML. Responses also use
  `Cross-Origin-Resource-Policy: same-origin` and no-store caching.
- **Request bounds:** request headers are capped at 16 KiB, request bodies at
  4 MiB, record count at 10,000, a hex line at 8,192 characters, the prefix CSV
  at 256 KiB, and socket idle time at five seconds. The optional Mermaid
  JavaScript file is capped at 8 MiB.
- **No server-side file browsing:** the browser reads a user-selected file and
  submits its text. The server does not open arbitrary client-supplied paths.
  An optional local `mermaid.min.js` is read only from the explicit path passed
  at process startup.

### Explicit limitations

- **No TLS:** traffic uses plain HTTP. Loopback is the intended boundary; this
  does not provide transport encryption.
- **Do not expose or forward the listener:** do not use SSH port forwarding,
  reverse proxies, public tunnels, or container port publishing to make the
  GUI reachable from another machine. Those deployments are outside its threat
  model.
- **No multi-user isolation:** the listener handles one request at a time.
  Other processes running as the same user, malware, browser extensions, or a
  user with access to the terminal are outside the protection offered by the
  session token.
- **Limited output masking only:** `--mask-identifiers` and GUI toggles mask
  successfully decoded GT digits in supported presentation/export surfaces.
  They do not modify source files, discover arbitrary MSISDN/IMSI values, or
  hide all point codes, SSNs, short prefixes, notes, and protocol metadata.
  Do not submit or share live or identifiable subscriber data, even with
  masking enabled.
- **Mermaid provenance:** the project does not download or bundle Mermaid.
  When enabling diagrams in the browser GUI, obtain `mermaid.min.js` from the
  Mermaid project, verify its published checksum, and pass the local file with
  `--mermaid-js`. The page configures Mermaid with `securityLevel: "strict"`.

The localhost GUI is optional and is not part of the Windows Win32 GUI. The
native Win32 GUI does not start an HTTP server or embed a browser runtime.
