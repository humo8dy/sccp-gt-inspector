# Releases and Distribution

This project publishes two independent x86_64 runtime packages from a single
C++17 source tree. Parsing, analysis, routing, and report generation remain in
the shared core; the release jobs do not copy or fork those implementation
files.

## Release assets

A tag named `vX.Y.Z` triggers `.github/workflows/release.yml`. The workflow
builds and tests the Linux applications, cross-compiles the Windows
applications with MinGW-w64, creates the two archives, calculates SHA-256
checksums, generates GitHub's tag-aware release notes, and publishes a GitHub
Release.

| Asset | Contents | Runtime requirements |
|---|---|---|
| `sccp-gt-inspector-X.Y.Z-linux-x86_64.tar.gz` | `sccp-gt-inspector`, `sccp-gt-gui`, `data/sample_gt.txt`, `data/sample_prefixes.csv`, `LICENSE`, `README.md` | x86_64 Linux with a compatible C/C++ runtime and POSIX environment. The optional GUI uses the system browser. |
| `sccp-gt-inspector-X.Y.Z-windows-x86_64.zip` | `sccp-gt-inspector.exe`, `sccp-gt-win32.exe`, both sample fixtures, `LICENSE`, `README.md` | x86_64 Windows and its normal Windows system libraries. No additional MinGW GCC/C++ runtime DLLs are intended to be required. |
| `SHA256SUMS.txt` | SHA-256 digest for each platform archive | `sha256sum` on Linux or `Get-FileHash` in PowerShell. |

`X.Y.Z` is the tag version without the leading `v`. For tag `v1.0.0`, the
archive names contain `1.0.0`.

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

## Maintainer publish procedure

The source repository must contain unpacked text/source assets only. Keep
incoming `.zip`, `.tar.gz`, `.tgz`, `.7z`, `.rar`, `.patch`, and `.diff` files
in a staging directory outside the repository. Extract the selected source
snapshot and apply any patch that is not already represented in that snapshot
before running the checks. Do not add generated build trees or Release
archives to Git; the workflows produce downloadable archives after a tag is
pushed.

The commands below assume that the working directory is the intended
repository root, the GitHub repository is `humo8dy/sccp-gt-inspector`,
GitHub CLI (`gh`) is installed and authenticated, and the source has been
reviewed. `git init` is safe in an already initialized repository, but do not
replace existing history or force-push a branch as part of this procedure.

```sh
# 1. Put the unpacked source tree at this example location and enter it.
mkdir -p "$HOME/src"
cd "$HOME/src/sccp-gt-inspector"

# 2. Initialize a local main branch if this tree is not already a Git repository.
git init -b main
git branch -M main

# 3. Move any accidentally staged bundles and patches outside this tree.
mkdir -p ../sccp-gt-inspector-inputs
find . -maxdepth 1 -type f \
  \( -iname '*.zip' -o -iname '*.tar' -o -iname '*.tar.gz' \
     -o -iname '*.tgz' -o -iname '*.7z' -o -iname '*.rar' \
     -o -iname '*.patch' -o -iname '*.diff' \) \
  -exec mv --target-directory=../sccp-gt-inspector-inputs -- {} +

# 4. Remove local build/package output. Source fixtures under data/ are kept.
rm -rf build build-* cmake-build-* out dist

# 5. Review the working tree and check whitespace errors.
git status --short --branch
git diff --check
git diff --cached --check

# 6. Stage only the unpacked repository tree and inspect the staged result.
git add -A
git status --short
git diff --cached --check

# 7. Guard against tracked archives, patches, generated builds, and binaries.
if git ls-files | grep -Eiq '(^|/)(build|build-[^/]*|cmake-build-[^/]*|out|dist)(/|$)|\.(zip|tar|tar\.gz|tgz|7z|rar|patch|diff|exe|o|obj|a|lib|dll|so|dylib|pdb|ilk|idb)$'; then
  echo 'ERROR: generated output, archive, patch, or binary is staged.' >&2
  git ls-files | grep -Ei '(^|/)(build|build-[^/]*|cmake-build-[^/]*|out|dist)(/|$)|\.(zip|tar|tar\.gz|tgz|7z|rar|patch|diff|exe|o|obj|a|lib|dll|so|dylib|pdb|ilk|idb)$' >&2 || true
  exit 1
fi
if git ls-files -z | xargs -0 -r file | grep -E 'ELF|PE32|Mach-O|current ar archive'; then
  echo 'ERROR: a compiled binary or archive is tracked.' >&2
  exit 1
fi

# 8. Commit the cleaned source tree.
git commit -m 'Prepare sccp-gt-inspector for v1.0.0'

# 9. Connect to the intended GitHub repository and publish main.
git remote get-url origin >/dev/null 2>&1 || \
  git remote add origin https://github.com/humo8dy/sccp-gt-inspector.git
git remote -v
git push --set-upstream origin main

# 10. Create and push the version tag. The release workflow publishes the assets.
git tag -a v1.0.0 -m 'sccp-gt-inspector v1.0.0'
git push origin v1.0.0

# 11. Find and watch the tag-triggered release workflow run.
gh run list --repo humo8dy/sccp-gt-inspector --workflow release.yml --limit 5
run_id="$(gh run list --repo humo8dy/sccp-gt-inspector --workflow release.yml \
  --limit 1 --json databaseId --jq '.[0].databaseId')"
gh run watch "$run_id" --repo humo8dy/sccp-gt-inspector

# 12. Inspect the published release and its three downloadable assets.
gh release view v1.0.0 --repo humo8dy/sccp-gt-inspector \
  --json tagName,name,url,assets
mkdir -p /tmp/sccp-gt-inspector-v1.0.0-release-check
gh release download v1.0.0 --repo humo8dy/sccp-gt-inspector \
  --dir /tmp/sccp-gt-inspector-v1.0.0-release-check
cd /tmp/sccp-gt-inspector-v1.0.0-release-check
sha256sum --check SHA256SUMS.txt
```

Review `git status --short --branch` again after the push. If the remote
already contains commits that are not in the local tree, fetch and reconcile
those commits before pushing; do not use `--force` to bypass a non-fast-forward
rejection. If the GitHub Actions run is blocked by repository policy, enable
Actions for the repository and allow the workflow's `GITHUB_TOKEN` to create
releases (repository Settings → Actions → General → Workflow permissions).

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
