#!/usr/bin/env bash
# Build the BeamEdge Client portable bundle and Windows installer.
#
# This is the shell counterpart of the old PowerShell installer script. It is
# intended for Git Bash on Windows and is also used by GitHub Actions.
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
ROOT_DIR="$(cd "${SCRIPT_DIR}/.." && pwd)"
cd "${ROOT_DIR}"

BUILD_DIR="${BUILD_DIR:-${ROOT_DIR}/build}"
PORTABLE_DIR="${PORTABLE_DIR:-${ROOT_DIR}/build-portable}"
OUT_DIR="${OUT_DIR:-${ROOT_DIR}/dist}"
VERSION=""
ISCC=""
SKIP_BUILD=0
SKIP_PORTABLE=0
OPTIONAL_ISCC=0

usage()
{
    cat <<EOF
Usage: $0 [options]

Options:
  --build-dir DIR       CMake build directory (default: build)
  --portable-dir DIR    Portable staging directory (default: build-portable)
  --out-dir DIR         Installer output directory (default: dist)
  --version VERSION     Installer version (default: from VERSION)
  --iscc FILE           Path to ISCC.exe (auto-detected by default)
  --skip-build          Reuse the current executable
  --skip-portable       Reuse build-portable/BeamEdge-Client
  --optional-iscc       Skip installer creation when ISCC.exe is missing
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
        --out-dir)
            [ $# -ge 2 ] || { echo "Missing value for --out-dir" >&2; exit 2; }
            OUT_DIR="$2"
            shift 2
            ;;
        --version)
            [ $# -ge 2 ] || { echo "Missing value for --version" >&2; exit 2; }
            VERSION="$2"
            shift 2
            ;;
        --iscc)
            [ $# -ge 2 ] || { echo "Missing value for --iscc" >&2; exit 2; }
            ISCC="$2"
            shift 2
            ;;
        --skip-build)
            SKIP_BUILD=1
            shift
            ;;
        --skip-portable)
            SKIP_PORTABLE=1
            shift
            ;;
        --optional-iscc)
            OPTIONAL_ISCC=1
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

to_posix()
{
    if command -v cygpath >/dev/null 2>&1; then
        cygpath -u "$1"
    else
        printf '%s' "$1"
    fi
}

to_native()
{
    if command -v cygpath >/dev/null 2>&1; then
        cygpath -m "$1"
    else
        printf '%s' "$1"
    fi
}

find_iscc()
{
    local candidate
    if [ -n "${ISCC}" ]; then
        candidate="${ISCC}"
        [ -f "$(to_posix "${candidate}")" ] && { printf '%s' "${candidate}"; return 0; }
        return 1
    fi
    for candidate in ISCC.exe iscc; do
        if command -v "${candidate}" >/dev/null 2>&1; then
            command -v "${candidate}"
            return 0
        fi
    done
    local program_files_x86
    program_files_x86="$(printenv 'ProgramFiles(x86)' 2>/dev/null || true)"
    for candidate in \
        "${PROGRAMFILES:-}/Inno Setup 6/ISCC.exe" \
        "${program_files_x86}/Inno Setup 6/ISCC.exe" \
        "${LOCALAPPDATA:-}/Programs/Inno Setup 6/ISCC.exe"; do
        if [ -n "${candidate}" ] && [ -f "$(to_posix "${candidate}")" ]; then
            printf '%s' "${candidate}"
            return 0
        fi
    done
    return 1
}

mkdir -p "${PORTABLE_DIR}" "${OUT_DIR}"
PORTABLE_DIR="$(cd "${PORTABLE_DIR}" && pwd)"
OUT_DIR="$(cd "${OUT_DIR}" && pwd)"

if [ -z "${VERSION}" ]; then
    VERSION_FILE="${ROOT_DIR}/VERSION"
    if [ ! -s "${VERSION_FILE}" ]; then
        fail "Missing or empty VERSION file: ${VERSION_FILE}"
    fi
    VERSION="$(head -n 1 "${VERSION_FILE}" | tr -d '[:space:]')"
fi
if ! [[ "${VERSION}" =~ ^[0-9]+\.[0-9]+\.[0-9]+$ ]]; then
    fail "Cannot determine a valid version. Use --version."
fi

if [ "${SKIP_PORTABLE}" -eq 0 ]; then
    args=(--build-dir "${BUILD_DIR}" --out-dir "${PORTABLE_DIR}")
    if [ "${SKIP_BUILD}" -eq 1 ]; then
        args+=(--skip-build)
    fi
    bash "${SCRIPT_DIR}/package_windows.sh" "${args[@]}"
fi

STAGE="${PORTABLE_DIR}/BeamEdge-Client"
EXE="${STAGE}/beamedge_client.exe"
if [ ! -f "${EXE}" ]; then
    fail "Portable staging directory is missing beamedge_client.exe: ${STAGE}"
fi

if ! ISCC_RESOLVED="$(find_iscc)"; then
    if [ "${OPTIONAL_ISCC}" -eq 1 ]; then
        echo "WARNING: ISCC.exe not found; skipping installer creation." >&2
        exit 0
    fi
    fail "ISCC.exe was not found. Install Inno Setup 6, add it to PATH, or use --iscc."
fi

mkdir -p "${OUT_DIR}"
ISS="${ROOT_DIR}/installer/windows/beamedge_client.iss"
if [ ! -f "${ISS}" ]; then
    fail "Installer script was not found: ${ISS}"
fi

echo "Building installer with Inno Setup..."
MSYS2_ARG_CONV_EXCL='*' "$(to_posix "${ISCC_RESOLVED}")" \
    "/DAppVersion=${VERSION}" \
    "/DStageDir=$(to_native "${STAGE}")" \
    "/DOutputDir=$(to_native "${OUT_DIR}")" \
    "$(to_native "${ISS}")"

INSTALLER="${OUT_DIR}/BeamEdge-Client-${VERSION}-x64-setup.exe"
if [ ! -f "${INSTALLER}" ]; then
    fail "Installer was not produced: ${INSTALLER}"
fi
echo "Installer: ${INSTALLER} ($(du -h "${INSTALLER}" | cut -f1))"
