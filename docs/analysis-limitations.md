# Analysis behavior and limitations

## Current route and duplicate findings

The current analyzer assigns duplicate status to valid records grouped by decoded GT digits. Route findings add OPC/DPC context and can identify a reverse-pair pattern (A→B and B→A) for the same GT. These are indicators for manual review, not proof of a signalling loop.

## False-positive cases

- Repeated records can be retransmissions, repeated test vectors, or legitimate dialogue reuse.
- A reverse OPC/DPC pair can occur during normal response routing and does not, by itself, establish a ping-pong loop.
- The current detector does not correlate timestamps, SCCP connectionless/connection-oriented dialogue state, SSN, translation type, numbering plan, or nature of address when deciding whether a route pair is anomalous.
- It does not detect general multi-hop cycles such as A→B→C→A.

Do not treat findings as an operational alarm without reviewing surrounding signalling context. A future detector should correlate packet times and SCCP addressing context and should explicitly distinguish retransmissions from repeated forwarding cycles.

## Framing limitations

MTP3 routing labels are currently extracted as inferred/partial values. Full MSU framing and the Service Information Octet are not decoded. The parser's supported input is sanitized textual hexadecimal records, not PCAP/PCAPNG capture files.

## Not implemented in v1.0.2

- PCAP/PCAPNG ingestion and packet metadata retention.
- M3UA/SCTP and MTP3 capture decapsulation.
- Timestamp-aware multi-hop loop detection and SSN/TT/NP/NAI-aware severity rules.
