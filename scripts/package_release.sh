#!/usr/bin/env bash
# Build, test and package the BeamEdge Client release artifacts.
#
# This is the shared release build used by .github/workflows/windows-release.yml,
# .github/workflows/precheckin.yml and the local root precheckin.sh. It builds
# the Release executable, runs the test suite, creates the portable zip and
# (when Inno Setup is available) the Windows installer, then writes
# dist/SHA256SUMS.txt.
#
# Release workflow runs pass --require-installer so a missing Inno Setup is a
# hard failure. Local precheckin runs omit it and skip the installer with a
# warning when ISCC.exe is not installed.
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
ROOT_DIR="$(cd "${SCRIPT_DIR}/.." && pwd)"
cd "${ROOT_DIR}"

BUILD_DIR="${BUILD_DIR:-${ROOT_DIR}/build}"
PORTABLE_DIR="${PORTABLE_DIR:-${ROOT_DIR}/build-portable}"
DIST_DIR="${DIST_DIR:-${ROOT_DIR}/dist}"
SKIP_BUILD=0
SKIP_TESTS=0
SKIP_INSTALLER=0
REQUIRE_INSTALLER=0
CLEAN=0

usage()
{
    cat <<EOF
Usage: $0 [options]

Options:
  --build-dir DIR       CMake build directory (default: build)
  --portable-dir DIR    Portable output directory (default: build-portable)
  --dist-dir DIR        Installer/checksum output directory (default: dist)
  --skip-build          Reuse the current executable
  --skip-tests          Build without running ctest
  --skip-installer      Do not create the Inno Setup installer
  --require-installer   Fail when Inno Setup is not installed
  --clean               Remove the build directory before configuring
  -h, --help            Show this help
EOF
}

while [ $# -gt 0 ]; do
    case "$1" in
        --build-dir)
            [ $# -ge 2 ] || { echo "Missing value for --build-dir" >&2; exit 2; }
            BUILD_DIR="$2"
            shift 2
            ;;
        --portable-dir)
            [ $# -ge 2 ] || { echo "Missing value for --portable-dir" >&2; exit 2; }
            PORTABLE_DIR="$2"
            shift 2
            ;;
        --dist-dir)
            [ $# -ge 2 ] || { echo "Missing value for --dist-dir" >&2; exit 2; }
            DIST_DIR="$2"
            shift 2
            ;;
        --skip-build)
            SKIP_BUILD=1
            shift
            ;;
        --skip-tests)
            SKIP_TESTS=1
            shift
            ;;
        --skip-installer)
            SKIP_INSTALLER=1
            shift
            ;;
        --require-installer)
            REQUIRE_INSTALLER=1
            shift
            ;;
        --clean)
            CLEAN=1
            shift
            ;;
        -h|--help)
            usage
            exit 0
            ;;
        *)
            echo "Unknown option: $1" >&2
            usage >&2
            exit 2
            ;;
    esac
done

fail()
{
    echo "ERROR: $*" >&2
    exit 1
}

VERSION="$(sed -n 's/^[[:space:]]*project[[:space:]]*([[:space:]]*beamedge_client[[:space:]]\+VERSION[[:space:]]\+\([0-9]\+\.[0-9]\+\.[0-9]\+\).*/\1/p' "${ROOT_DIR}/CMakeLists.txt" | head -n 1)"
if ! [[ "${VERSION}" =~ ^[0-9]+\.[0-9]+\.[0-9]+$ ]]; then
    fail "Cannot read the project version from CMakeLists.txt."
fi

mkdir -p "${PORTABLE_DIR}" "${DIST_DIR}"
PORTABLE_DIR="$(cd "${PORTABLE_DIR}" && pwd)"
DIST_DIR="$(cd "${DIST_DIR}" && pwd)"

if [ "${SKIP_BUILD}" -eq 0 ]; then
    build_args=()
    if [ "${CLEAN}" -eq 1 ]; then
        build_args+=(--clean)
    fi
    if [ "${SKIP_TESTS}" -eq 1 ]; then
        build_args+=(--no-tests)
    fi
    BUILD_DIR="${BUILD_DIR}" bash "${ROOT_DIR}/build.sh" "${build_args[@]}"
fi

bash "${SCRIPT_DIR}/package_windows.sh" \
    --build-dir "${BUILD_DIR}" \
    --out-dir "${PORTABLE_DIR}" \
    --skip-build

mkdir -p "${DIST_DIR}"
INSTALLER="${DIST_DIR}/BeamEdge-Client-${VERSION}-x64-setup.exe"
rm -f -- "${INSTALLER}"

if [ "${SKIP_INSTALLER}" -eq 0 ]; then
    installer_args=(
        --build-dir "${BUILD_DIR}"
        --portable-dir "${PORTABLE_DIR}"
        --out-dir "${DIST_DIR}"
        --version "${VERSION}"
        --skip-portable
    )
    if [ "${REQUIRE_INSTALLER}" -eq 1 ]; then
        bash "${SCRIPT_DIR}/build_installer.sh" "${installer_args[@]}"
    else
        bash "${SCRIPT_DIR}/build_installer.sh" "${installer_args[@]}" --optional-iscc
    fi
fi

ZIP="${PORTABLE_DIR}/BeamEdge-Client-portable.zip"
CHECKSUMS="${DIST_DIR}/SHA256SUMS.txt"
rm -f -- "${CHECKSUMS}"
if [ -f "${INSTALLER}" ]; then
    (cd "${DIST_DIR}" && sha256sum --text "$(basename "${INSTALLER}")" >> "${CHECKSUMS}")
fi
if [ -f "${ZIP}" ]; then
    (cd "${PORTABLE_DIR}" && sha256sum --text "$(basename "${ZIP}")" >> "${CHECKSUMS}")
fi
if [ ! -s "${CHECKSUMS}" ]; then
    fail "No release asset was produced."
fi

echo ""
echo "Release package DONE:"
[ -f "${INSTALLER}" ] && echo "  ${INSTALLER}"
echo "  ${ZIP}"
echo "  ${CHECKSUMS}"
