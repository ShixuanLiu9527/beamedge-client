# Build and Packaging Flow

This document describes the full Windows flow from source to installer for BeamEdge Client.

## Pipeline

```text
CMake configure
      |
      v
Compile and link  ->  build/beamedge_client.exe
      |
      v
Run tests         ->  beamedge_client_tests
      |
      v
windeployqt       ->  build-portable/BeamEdge-Client/
      |
      v
Inno Setup        ->  dist/BeamEdge-Client-<version>-x64-setup.exe
```

## Prerequisites

| Dependency | Notes |
| :--- | :--- |
| OS | Windows 10/11, 64-bit |
| Qt | 6.11 MinGW 64-bit (Core, Widgets, Network, Test, Svg) |
| MinGW | 13.1, bundled with Qt |
| CMake | 3.16 or newer |
| Shell | Git Bash or MSYS2 Bash for building |
| PowerShell | Windows PowerShell 5.1 or newer for packaging |
| Inno Setup | 6.5 or newer, only needed for the installer |

The default tools are expected at:

```text
QT_ROOT   = D:/QT6.11/6.11.0/mingw_64
MINGW_BIN = D:/QT6.11/Tools/mingw1310_64/bin
```

Set `QT_ROOT` and `MINGW_BIN` if Qt or MinGW is installed elsewhere.

## 1. Configure and Build

From the repository root in Git Bash:

```bash
./build.sh
```

`build.sh` performs the following:

1. Configures CMake in `build/`.
2. Reads the project version from `VERSION` in CMake.
3. Generates `app_version.h`.
4. Configures the Windows resource with the executable icon and version information.
5. Builds `beamedge_client_core`, the bundled static FFTW3 library and `beamedge_client`.
6. Builds and runs `beamedge_client_tests`.

Build outputs:

```text
build/beamedge_client.exe
build/beamedge_client_tests.exe
```

Useful options:

```bash
./build.sh --clean      # remove build/ and configure from scratch
./build.sh --debug      # Debug build
./build.sh --no-tests   # skip tests
BUILD_TYPE=Release ./build.sh
```

`app_version.h` and the Windows `.rc` file are generated in the build directory; do not edit them there.

## 2. Run Tests

Tests run automatically at the end of `build.sh`. To run them again:

```bash
ctest --test-dir build --output-on-failure
```

## 3. Create the Portable Bundle

From Git Bash at the repository root:

```bash
bash scripts/package_windows.sh
```

The packaging script:

1. Builds `beamedge_client` (unless `--skip-build` is used).
2. Copies the executable to `build-portable/BeamEdge-Client/`.
3. Runs `windeployqt` to deploy Qt DLLs and required plugins.
4. Copies any missing MinGW runtime DLLs.
5. Verifies that `beamedge_client.exe`, `Qt6Core.dll` and `platforms\qwindows.dll` exist.
6. Writes a portable README.
7. Creates `build-portable/BeamEdge-Client-portable.zip`.

Outputs:

```text
build-portable/BeamEdge-Client/              portable folder
build-portable/BeamEdge-Client-portable.zip  portable archive
```

Useful options:

```bash
--skip-build              # package the current executable
--build-dir build         # alternate CMake build directory
--out-dir build-portable  # alternate output directory
--no-zip                  # skip the zip archive
```

## 4. Create the Windows Installer

Install Inno Setup 6.5 or newer:

```bash
winget install JRSoftware.InnoSetup
```

Then run:

```bash
bash scripts/build_installer.sh
```

`build_installer.sh` performs the following:

1. Reads the version from `VERSION` unless `--version` is supplied.
2. Finds `ISCC.exe` in `PATH`, `Program Files`, or `%LOCALAPPDATA%\Programs`.
3. Calls `package_windows.sh` unless `--skip-portable` is used.
4. Passes the version, portable staging directory and output directory to `installer/windows/beamedge_client.iss`.
5. Compiles the installer with Inno Setup.

Output:

```text
dist/BeamEdge-Client-<version>-x64-setup.exe
```

Installer behavior:

- Per-user installation; no administrator prompt.
- Default location: `%LOCALAPPDATA%\Programs\BeamEdge Client`.
- Chinese and English installer UI.
- Start menu shortcut and optional desktop shortcut.
- Optional `.ebf` and `.escn` file associations:
  - `.ebf` opens with `--playback`.
  - `.escn` opens with `--scan-playback`.
- Uninstall entry under Windows Apps & features.
- Uninstall removes program files and file associations but keeps user configuration and recordings.

Useful options:

```bash
--skip-build                     # reuse the current executable
--skip-portable                  # reuse build-portable/BeamEdge-Client
-Version 1.0.0                 # override the version
-InnoSetupCompiler <path>      # explicit ISCC.exe path
```

## Artifacts

| Path | Description |
| :--- | :--- |
| `build/beamedge_client.exe` | Release executable |
| `build/app_version.h` | Generated application version header |
| `build-portable/BeamEdge-Client/` | Portable application folder |
| `build-portable/BeamEdge-Client-portable.zip` | Portable archive |
| `dist/BeamEdge-Client-<version>-x64-setup.exe` | Installer |

`build*` and `dist/` are ignored by Git.

## Versioning

The version is defined once in the repository-root `VERSION` file as a single
`major.minor.patch` line:

```text
<version>
```

CMake reads this file for the project version, and the release, verification,
packaging and installer scripts read the same file. It is used by:

- `app_version.h` and `beamedge_client.exe --version`;
- the Windows executable version resource;
- the portable package README;
- the installer file name and Add/Remove Programs entry;
- the release tag verification.

For a new release, update `VERSION` and `docs/releases/`, then rebuild.

## Clean Rebuild

To rebuild everything from scratch:

```bash
./build.sh --clean
```

```bash
bash scripts/build_installer.sh --skip-build
```

If `build-portable` or `dist` contains stale output, delete those directories first or use `--skip-build`/`--skip-portable` carefully.

## Pre-checkin

The pre-checkin workflow is defined in `.github/workflows/precheckin.yml`. By default it only builds and tests the client, producing no package artifacts. It runs on demand, not automatically on every pull request.

From Git Bash, trigger the workflow and wait for the result:

```bash
./precheckin.sh
./precheckin.sh --skip-test
./precheckin.sh --package
./precheckin.sh --docs-only --push
```

The script requires an authenticated `gh` and the branch must already exist on origin. The workflow publishes a `Pre-checkin` commit status on the tested commit, so progress and the final result are visible in the pull request Checks view. It also creates a `Pre-checkin (details)` Check Run that links to the same workflow run.

The active repository ruleset `Require Pre-checkin` requires that `Pre-checkin` status to pass before a pull request can merge into `main`. Runs are on demand: after pushing a new commit, trigger a run for that exact commit. Until the status succeeds, GitHub shows the check as pending or expected and the pull request cannot merge.

A pull request can also be checked by commenting:

```text
precheckin
precheckin --skip-test
precheckin --package
precheckin --docs-only
```

`--docs-only` validates that only `docs/` files or the root `VERSION` file changed against `main` and skips the build. `--skip-test` still builds but skips `ctest`. `--package` additionally runs `scripts/package_release.sh` and uploads the portable/installer artifacts.

| Option | Build | ctest | Package/artifact |
| :--- | :---: | :---: | :---: |
| none | yes | yes | no |
| `--skip-test` | yes | no | no |
| `--package` | yes | yes | yes |
| `--package --skip-test` | yes | no | yes |
| `--docs-only` | no | no | no |

For a local release-equivalent build without GitHub, run:

```bash
bash scripts/package_release.sh
bash scripts/package_release.sh --require-installer
```

`package_release.sh` calls `build.sh` (Release build + `ctest`), creates the portable zip and builds the installer when Inno Setup is installed. Use `--require-installer` to make a missing ISCC.exe a hard failure.

## Automated GitHub Release

The workflow is defined in `.github/workflows/windows-release.yml`. It runs on a GitHub-hosted `windows-latest` runner, not on the developer's computer.

### Trigger

The only trigger is a pushed Git tag whose name starts with `v`:

```yaml
on:
  push:
    tags:
      - "v*"
```

A normal branch push, a pull request, or a commit to `main` does **not** start a release.

Release preconditions:

- The tag must be `v<version>` and match the version in `VERSION`.
- The release notes file must exist at `docs/releases/<tag>.md`.

For example, version `1.0.0` requires tag `v1.0.0` and file `docs/releases/v1.0.0.md`.

CI pins Qt **6.8.3**, the latest 6.8 LTS patch available in Qt's online repository. Qt 6.8.5 is not currently published there, so the release runner cannot install it. The project only uses Qt modules and APIs available in 6.8.3; the CI build is the final compatibility check.

### Developer flow

```bash
# 1. Merge the release PR and update main
git checkout main
git pull --rebase

# 2. Trigger the pre-checkin build and tests (add --package for packaging)
./precheckin.sh

# 3. Tag and push the release
./release.sh v1.0.0
```

`release.sh` verifies the tag and release notes, creates the annotated tag and pushes only that tag. Use `./release.sh v1.0.0 --force` only when rebuilding an existing version. A plain `git push` does not push tags.

### GitHub Actions flow

```text
git push origin v1.0.0
        |
        v
GitHub receives the tag event
        |
        v
GitHub starts a windows-latest runner
        |
        v
Checkout the tagged commit
        |
        v
Check tag == v<VERSION>
        |
        v
Check docs/releases/v1.0.0.md exists
        |
        v
Install Qt 6.8.3 MinGW 64-bit and MinGW tools
        |
        v
Install Inno Setup
        |
        v
Run bash scripts/package_release.sh --require-installer
(build + tests + portable package + installer + checksums)
        |
        v
Upload installer, portable zip and checksums
        |
        v
Create/update the GitHub Release for v1.0.0
```

The workflow has `contents: write` permission and uses the temporary `GITHUB_TOKEN` to create the Release and upload assets. It does not need a personal access token.

Release assets:

- `BeamEdge-Client-<version>-x64-setup.exe`
- `BeamEdge-Client-portable.zip`
- `SHA256SUMS.txt`
- Release notes from `docs/releases/<tag>.md`

The same files are also uploaded as a GitHub Actions workflow artifact.

### Monitor and retry

- Open the repository's **Actions** tab to watch the run and inspect logs.
- Open the **Releases** page to see the published release and assets.
- If a transient failure occurs, use **Re-run jobs** in the Actions run. The tag does not need to be recreated.
- Do not move a tag after it has been published. If the source changes, create a new version and a new tag.
- The current workflow has no `workflow_dispatch` trigger; releases are started only by pushing a `v*` tag.

### Code signing

The workflow currently does not sign the executable or installer. Add a certificate-backed `signtool` step if code signing is required.

## Troubleshooting

- **Qt not found**: set `QT_ROOT` to the Qt `mingw_64` directory.
- **MinGW not found**: set `MINGW_BIN` to the Qt `Tools/mingw1310_64/bin` directory.
- **Link error: cannot open output file beamedge_client.exe**: close any running `beamedge_client.exe` instance.
- **ISCC.exe not found**: install Inno Setup 6.5+ or pass `--iscc`.
- **Installer SmartScreen warning**: the current installer is unsigned; code signing requires a certificate and `signtool`.
- **Installation/upgrade file lock**: close the application before installing a newer version.

## Release Checklist

1. Update `VERSION` and release notes.
2. Run `./precheckin.sh`; it triggers the pre-checkin build and tests. Add `--package` to include packaging.
3. Run `./release.sh v<version>` after merging to main.
4. Install on a clean Windows 10/11 x64 VM as a normal user.
5. Verify shortcuts, Chinese/English installer UI, `.ebf`/`.escn` associations, playback and uninstall.
6. Optionally sign the installer and executable.
