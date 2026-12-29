# Contributing

Thanks for helping improve SCCP-GT-Inspector. The project is C++17, offline-first, and uses one shared core for parsing, analysis, and report rendering.

## Non-negotiable data policy

**Use synthetic data only. Never submit real subscriber identifiers, IMSIs, MSISDNs, production Global Titles, live signalling captures, operator routing tables, customer data, or screenshots containing such information.** Do not assume `--mask-identifiers` makes source input safe to share; it masks successfully decoded GT digits in output only. Replace every value with an invented fixture before opening an issue or pull request.

## Development checks

```sh
make --jobs="$(nproc)" all gui
make test model-test gui-test
cmake -S . -B build-cmake -DCMAKE_BUILD_TYPE=Release
cmake --build build-cmake --parallel
ctest --test-dir build-cmake --output-on-failure
```

For sanitizer checks, use the CI flags in `.github/workflows/ci.yml`. The optional libFuzzer harness requires Clang:

```sh
cmake -S . -B build-fuzz -DCMAKE_CXX_COMPILER=clang++ \\
  -DSCCP_BUILD_CLI=OFF -DSCCP_BUILD_TESTS=OFF -DSCCP_BUILD_FUZZER=ON
cmake --build build-fuzz --target parser_fuzz --parallel
mkdir -p build-fuzz/corpus
cp fuzz/corpus/sample_gt.txt build-fuzz/corpus/
./build-fuzz/parser_fuzz -runs=2000 build-fuzz/corpus
```

## Design expectations

- Keep protocol parsing and validation in the shared core; front ends should not duplicate it.
- Preserve deterministic, sorted output and the SHA-256 input fingerprinting behavior.
- Extend CLI flags and export fields compatibly; do not silently change existing meanings.
- Keep the web GUI bound to loopback only. Do not add telemetry, remote services, or network dependencies.
- Add synthetic regression tests for malformed input and relevant protocol boundaries.
- Document inferred/partial protocol interpretation and known false positives candidly.

## Pull requests

Keep each pull request to **one concern** so it can be reviewed and reverted independently. Include or update focused tests for that concern, and report the exact commands and results. Avoid bundling unrelated refactors, documentation-only cleanup, or packaging changes into a feature PR. Include only synthetic fixtures. Do not publish a release tag from a feature branch.
