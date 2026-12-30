# Roadmap

**Reviewed:** 2026-12-29  
**Status:** planning notes, not release commitments. Work should be split into small, reviewable pull requests. All fixtures and examples must remain synthetic.

Items are ordered by priority. Acceptance criteria describe the minimum evidence required before a feature is called supported.

## P1 — PCAP / PCAPNG and SIGTRAN ingestion

**Problem:** The current tool accepts sanitized textual hexadecimal records. Analysts cannot import packet captures or retain packet-level metadata.

**Scope:** Add offline PCAP and PCAPNG readers; extract SCCP from supported MTP3 framing and M3UA over SCTP/SIGTRAN; preserve packet number, timestamp, and observed OPC/DPC when available. Keep parsing in the shared core and avoid mandatory runtime network access.

**Acceptance criteria:**
- Synthetic PCAP and PCAPNG fixtures cover raw SCCP, MTP3-ITU/ANSI, and supported M3UA/SCTP paths; no real subscriber data is permitted.
- Truncated, malformed, unsupported-linktype, and unsupported-protocol packets produce bounded partial-parse diagnostics rather than crashes.
- Packet metadata is carried into deterministic reports, and CLI/GUI input paths remain explicit and offline.
- Linux and Windows builds plus parser tests pass under ASan/UBSan; fuzz seeds include the new capture decapsulation boundaries.

## P1 — Multi-hop and dialogue-aware loop detection

**Problem:** Current findings identify duplicate GTs and heuristic reverse OPC/DPC pairs. They cannot identify a time-bounded multi-hop cycle and may flag legitimate request/response routing.

**Scope:** Add configurable time windows when timestamps exist; correlate route sequences such as A→B→C→A; use SSN, TT, NP, NAI and available dialogue/retransmission context; assign severity and explanation text to findings. Preserve the existing heuristic output for compatibility.

**Acceptance criteria:**
- Synthetic tests cover multi-hop cycles, legitimate retransmissions, dialogue reuse, missing timestamps, and benign reverse routing.
- Each finding includes a documented severity and an explanation of the evidence and uncertainty.
- A missing timestamp or partial protocol field never silently upgrades a heuristic into a confirmed loop.
- Existing duplicate and route-pair behavior remains compatible unless a documented versioned change is approved.

## P2 — Golden report snapshots

**Problem:** The current suites report assertion/check counts, but do not snapshot the complete deterministic report output across the parser matrix.

**Scope:** Add golden-file snapshots for GTI 1–4 across raw SCCP, MTP3-ITU, and MTP3-ANSI framing. A separate GCC/gcovr coverage workflow has completed its first main-push run and uploaded XML/HTML artifacts. A weekly scheduled libFuzzer campaign is configured with a 10-minute run budget; its first scheduled execution is pending.

**Acceptance criteria:**
- Twelve or more synthetic golden cases cover every GTI/framing combination, with expected JSON/CSV/Markdown output reviewed into the repository.
- Snapshot updates are explicit and fail on unreviewed deterministic output changes.
- Golden snapshots cover all twelve GTI/framing combinations and remain stable across repeated runs.
- Keep the coverage artifact available on main-push/weekly runs; validate the next scheduled coverage run.
- Confirm the first weekly fuzz campaign uploads its synthetic corpus/log artifact and fails visibly on sanitizer findings; PR CI remains bounded.

## P2 — Explicit warning for unmasked exports

**Problem:** Masking is off by default for compatibility, so users can create unmasked reports without a visible reminder.

**Scope:** Consider a separate opt-in warning control that writes a warning to stderr when an export contains decoded full GTs while masking is disabled. Do not change existing default output, JSON/CSV schemas, exit codes, or existing CLI flag meanings. If an interactive confirmation would break automation, keep the behavior warning-only and non-blocking.

**Acceptance criteria:**
- A new explicit option enables the warning; existing invocations remain byte-for-byte compatible by default.
- The warning goes to stderr, not into report files or standard-output machine-readable formats.
- Synthetic tests verify the warning trigger, its absence when masking is enabled, and unchanged exit codes/export bytes when the option is off.
- Documentation repeats that even masked reports based on real subscriber data must not be published.

## P2 — Docker CLI image

**Problem:** Users may want a repeatable CLI runtime without installing a compiler or system packages.

**Scope:** Provide a small CLI-only image with a non-root runtime, no exposed ports, no GUI, no telemetry, and no network access required for analysis. Preserve local file input/output through mounted paths.

**Acceptance criteria:**
- Image build is reproducible from the tagged source and documents its base image and update policy.
- The container runs as non-root, does not expose a network listener, and can inspect only explicitly mounted local files.
- A synthetic sample smoke test and checksum verification are documented.
- Existing Makefile/CMake builds and release archives remain unchanged.

## P2 — SBOM and signed release files

**Problem:** SHA-256 checksums detect accidental corruption, but do not by themselves establish build provenance or provide a complete component inventory/signature.

**Scope:** Generate an SPDX or CycloneDX SBOM for each release and add a verifiable signing path for the binary archives and checksum manifest. The release workflow is configured to create GitHub artifact build-provenance attestations for future tags; that attestation is not an SBOM and is not a cryptographic release-file signature.

**Current blocker:** the project has not selected an SBOM generator or defined whether the inventory should include only source/runtime components or also compiler, CMake and platform packaging tools. No release-file signing identity or verification policy has been selected. Keep provenance attestations distinct from SBOMs and detached signatures until those decisions are made.

**Acceptance criteria:**
- The SBOM generator is pinned and its coverage of source, build-time tools, and runtime dependencies is documented.
- SBOMs are attached to releases and identify the exact tag/commit and corresponding artifacts.
- Signatures or attestations can be verified using documented commands from a clean machine.
- The original binary archives and `SHA256SUMS.txt` remain available and verifiable.

## P2 — Longer fuzzing campaign

**Problem:** The current 2,000-run PR smoke test is intentionally short and does not provide sustained parser exploration.

**Scope:** Run a longer scheduled libFuzzer campaign using the synthetic seed corpus, preserve corpus growth and logs as CI artifacts, and keep pull-request fuzzing bounded.

**Acceptance criteria:**
- Scheduled jobs run independently of PR CI and have a documented runtime budget.
- Corpus/log artifacts are retained for triage; crashes and sanitizer findings fail the run.
- Only synthetic inputs and minimized synthetic crash reproducers may be committed.

---

This roadmap is reviewed periodically. Completion status is recorded in release notes and tests, not inferred from roadmap presence.
