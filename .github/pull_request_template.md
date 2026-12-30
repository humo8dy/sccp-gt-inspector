## Summary

<!-- Describe the change and why it is needed. -->

## Synthetic-data confirmation

- [ ] All fixtures, examples, screenshots, logs, and test inputs are synthetic.
- [ ] No real IMSI, MSISDN, Global Title, signalling capture, operator routing table, or customer data is included.
- [ ] I understand `--mask-identifiers` is output masking, not source-data anonymization.

## Validation

- [ ] `make test model-test gui-test`
- [ ] CMake build and CTest
- [ ] Sanitizer / fuzz checks as relevant
- [ ] Existing CLI flags and output compatibility reviewed

## Documentation and limitations

- [ ] User-facing behavior and limitations are documented.
- [ ] Inferred protocol fields and possible false positives are clearly described.
