# Releases and Distribution

This project publishes two independent x86_64 runtime packages from a single
C++17 source tree. Parsing, analysis, routing, and report generation remain in
the shared core; the release jobs do not copy or fork those implementation
files.

## Release assets

A tag named `vX.Y.Z` triggers `.github/workflows/release.yml`. The workflow
builds and tests the Linux applications, cross-compiles the Windows
applications with MinGW-w64, creates the two archives, calculates SHA-256
checksums, extracts the matching `## X.Y.Z` entry from `CHANGELOG.md`, and
publishes a GitHub Release. The workflow is being extended with GitHub build-
provenance attestations for future tags; this does not generate an SBOM or a
separate cryptographic signature.

| Asset | Contents | Runtime requirements |
|---|---|---|
| `sccp-gt-inspector-X.Y.Z-linux-x86_64.tar.gz` | `sccp-gt-inspector`, `sccp-gt-gui`, synthetic GT/prefix/routing fixtures, `LICENSE`, `README.md`, `SECURITY.md`, `docs/`, `assets/` | x86_64 Linux with a compatible C/C++ runtime and POSIX environment. The optional GUI uses the system browser. |
| `sccp-gt-inspector-X.Y.Z-windows-x86_64.zip` | `sccp-gt-inspector.exe`, `sccp-gt-win32.exe`, synthetic GT/prefix/routing fixtures, `LICENSE`, `README.md`, `SECURITY.md`, `docs/`, `assets/` | x86_64 Windows and its normal Windows system libraries. No additional MinGW GCC/C++ runtime DLLs are intended to be required. |
| `SHA256SUMS.txt` | SHA-256 digest for each platform archive | `sha256sum` on Linux or `Get-FileHash` in PowerShell. |

`X.Y.Z` is the tag version without the leading `v`. The latest published release
as of 2026-12-29 is [v1.0.2](https://github.com/humo8dy/sccp-gt-inspector/releases/tag/v1.0.2),
with archives named using `1.0.2`.

The Linux tarball has one top-level directory named
`sccp-gt-inspector-X.Y.Z-linux-x86_64`. The Windows ZIP stores its contents at
the ZIP root, so expanding it into a directory creates the application layout
directly at that destination.

The Windows workflow checks the PE imports for the MinGW runtime DLLs
`libstdc++-6.dll`, `libgcc_s_seh-1.dll`, and `libwinpthread-1.dll` before
packaging. Windows system DLLs are expected and are not bundled. The release
build does not execute Windows binaries on the Linux runner; the Windows
cross-build and import-table check are build-time verification, while the
portable core, model, and Linux GUI tests execute natively in the Linux job.

The Linux localhost GUI is optional at runtime even though the release archive
includes it. Mermaid is not bundled. Users who want browser-rendered diagrams
must obtain `mermaid.min.js` from the Mermaid project, verify it independently,
and pass its local path with `--mermaid-js`. The application can still show
Mermaid source text without a renderer.

## Verify a downloaded release

Download the selected platform archive and `SHA256SUMS.txt` from the same
GitHub Release. Keep both files in the same directory while verifying.

### Linux

```sh
asset='sccp-gt-inspector-1.0.0-linux-x86_64.tar.gz'
grep -F "  ${asset}" SHA256SUMS.txt | sha256sum --check -
tar -xzf "$asset"
cd sccp-gt-inspector-1.0.0-linux-x86_64

./sccp-gt-inspector \
  --file data/sample_gt.txt \
  --offset-bytes 4 \
  --extract-mtp3 \
  --prefixes data/sample_prefixes.csv \
  --no-color
```

Start the optional GUI without Mermaid rendering:

```sh
./sccp-gt-gui
```

Open only the loopback URL printed by the process on the same computer. For
browser-rendered diagrams, start it with a verified local Mermaid bundle:

```sh
./sccp-gt-gui --mermaid-js /absolute/path/to/mermaid.min.js
```

### Windows PowerShell

```powershell
$asset = 'sccp-gt-inspector-1.0.0-windows-x86_64.zip'
$line = Select-String -Path .\SHA256SUMS.txt -Pattern ([regex]::Escape($asset))
if (-not $line) { throw "No checksum entry found for $asset" }
$expected = ($line.Line -split '\s+')[0].ToLowerInvariant()
$actual = (Get-FileHash -Algorithm SHA256 -Path ".\$asset").Hash.ToLowerInvariant()
if ($actual -ne $expected) { throw 'SHA-256 mismatch' }

$destination = '.\sccp-gt-inspector-1.0.0-windows-x86_64'
Expand-Archive -Path ".\$asset" -DestinationPath $destination
Set-Location $destination

.\sccp-gt-inspector.exe `
  --file data\sample_gt.txt `
  --offset-bytes 4 `
  --extract-mtp3 `
  --prefixes data\sample_prefixes.csv `
  --no-color

.\sccp-gt-win32.exe
```

Use the exact version in the tag and asset names when checking a later release.

## Build and test matrix

The CI workflow runs for pushes and pull requests targeting `main`.

| Job | Validation |
|---|---|
| Linux | `make all`, `make test model-test`, `make gui gui-test` |
| Linux sanitizers | Core and model tests with AddressSanitizer and UndefinedBehaviorSanitizer |
| Windows cross-build | CMake Release build of the CLI, portable test executables, and native Win32 GUI with x86_64 MinGW-w64 |
| Windows import check | Confirms the two packaged applications do not import MinGW runtime DLLs |

Run the same Linux checks locally before tagging:

```sh
make clean
make --jobs="$(nproc)" all gui
make test model-test gui-test
make BUILD_DIR=build-sanitize \
  CXXFLAGS='-std=c++17 -Wall -Wextra -Wpedantic -O1 -g -fno-omit-frame-pointer -fsanitize=address,undefined' \
  test model-test
```

To reproduce the Windows cross-build on Arch Linux:

```sh
sudo pacman -S --needed cmake ninja mingw-w64-gcc
cmake -S . -B build-mingw -G Ninja \
  -DCMAKE_TOOLCHAIN_FILE=cmake/toolchains/mingw-w64-x86_64.cmake \
  -DCMAKE_BUILD_TYPE=Release \
  -DSCCP_BUILD_CLI=ON \
  -DSCCP_BUILD_TESTS=ON \
  -DSCCP_BUILD_WIN32_GUI=ON
cmake --build build-mingw --parallel
```

The MinGW target creates `sccp-gt-inspector.exe` and `sccp-gt-win32.exe` in
`build-mingw/`. The Linux Makefile remains the primary Linux build path. For a
native MSVC build, use an x64 Visual Studio Developer PowerShell:

```powershell
cmake -S . -B build-msvc -A x64 -DCMAKE_BUILD_TYPE=Release
cmake --build build-msvc --config Release --parallel
ctest --test-dir build-msvc -C Release --output-on-failure
```

## Maintainer release flow

The currently published release is [v1.0.2](https://github.com/humo8dy/sccp-gt-inspector/releases/tag/v1.0.2), dated 2026-12-29. Do not rerun the v1.0.0 example commands from older notes or recreate an existing tag.

For a future version, prepare a focused change on `main`, update the version metadata and matching `CHANGELOG.md` section, and wait for main-branch CI (Linux, sanitizers, fuzz smoke, and Windows cross-build) to pass. Then push a new annotated version tag. The tag-triggered release workflow builds both platform archives, creates `SHA256SUMS.txt`, extracts release notes from the corresponding changelog section, and publishes the assets automatically.

After a future release, inspect the Actions run and release assets, download the archives plus manifest, and run `sha256sum -c SHA256SUMS.txt` (or the equivalent PowerShell `Get-FileHash` verification). Future tags will also receive GitHub build-provenance attestations once the updated workflow is merged; v1.0.2 was published before that addition. See [the roadmap](roadmap.md) for the separate SBOM/signature work.

## Repository hygiene rules

- Commit only source files, headers, tests, synthetic fixtures, build scripts,
  GitHub Actions workflows, and documentation.
- Keep archives and patches in a temporary staging directory outside the
  repository. `.gitignore` also blocks common archive and patch extensions as
  a second line of defence.
- Do not commit `build/`, `build-*`, `cmake-build-*`, `out/`, or `dist/`.
- Do not commit executable binaries, object files, static libraries, shared
  libraries, or debug build products.
- Do not add production traces, subscriber identifiers, real Global Titles,
  or live operator routing tables. Use only synthetic or sanitized examples.

The MIT license applies to the source distribution; see [`../LICENSE`](../LICENSE).
For the localhost GUI's security boundary and data-handling requirements, see
[`../SECURITY.md`](../SECURITY.md).
