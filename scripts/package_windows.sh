#!/usr/bin/env bash
# Build and package BeamEdge Client as a portable Windows folder and zip.
#
# This is the shell counterpart of the old PowerShell packaging script. It is
# intended for Git Bash on Windows and is also used by GitHub Actions.
#
# Output:
#   <out-dir>/BeamEdge-Client/               portable folder
#   <out-dir>/BeamEdge-Client-portable.zip   zip of that folder
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
ROOT_DIR="$(cd "${SCRIPT_DIR}/.." && pwd)"
cd "${ROOT_DIR}"

BUILD_DIR="${BUILD_DIR:-${ROOT_DIR}/build}"
OUT_DIR="${OUT_DIR:-${ROOT_DIR}/build-portable}"
WIN_DEPLOY_QT="${WIN_DEPLOY_QT:-}"
JOBS="${JOBS:-$(nproc 2>/dev/null || echo 4)}"
SKIP_BUILD=0
NO_ZIP=0

usage()
{
    cat <<EOF
Usage: $0 [options]

Options:
  --build-dir DIR       Existing CMake build directory (default: build)
  --out-dir DIR         Portable output directory (default: build-portable)
  --windeployqt FILE    Path to windeployqt.exe (auto-detected by default)
  --skip-build          Package the current executable without rebuilding
  --no-zip              Create the portable folder only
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
        --out-dir)
            [ $# -ge 2 ] || { echo "Missing value for --out-dir" >&2; exit 2; }
            OUT_DIR="$2"
            shift 2
            ;;
        --windeployqt)
            [ $# -ge 2 ] || { echo "Missing value for --windeployqt" >&2; exit 2; }
            WIN_DEPLOY_QT="$2"
            shift 2
            ;;
        --skip-build)
            SKIP_BUILD=1
            shift
            ;;
        --no-zip)
            NO_ZIP=1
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

cache_value()
{
    local name="$1"
    local file="${BUILD_DIR}/CMakeCache.txt"
    if [ ! -f "${file}" ]; then
        return 0
    fi
    sed -n "s/^${name}:[^=]*=//p" "${file}" | head -n 1
}

find_client_exe()
{
    local candidate
    for candidate in "${BUILD_DIR}/beamedge_client.exe" "${BUILD_DIR}/Release/beamedge_client.exe"; do
        if [ -f "${candidate}" ]; then
            printf '%s' "${candidate}"
            return 0
        fi
    done
    find "${BUILD_DIR}" -name beamedge_client.exe -type f -print -quit 2>/dev/null || true
}

if [ ! -f "${BUILD_DIR}/CMakeCache.txt" ]; then
    fail "Build directory '${BUILD_DIR}' is not configured. Run ./build.sh first, or pass --build-dir."
fi

EXE="$(find_client_exe)"
if [ "${SKIP_BUILD}" -eq 0 ]; then
    echo "Building beamedge_client (Release)..."
    cmake --build "$(to_native "${BUILD_DIR}")" --target beamedge_client --config Release --parallel "${JOBS}"
    EXE="$(find_client_exe)"
fi
if [ -z "${EXE}" ] || [ ! -f "${EXE}" ]; then
    fail "beamedge_client.exe was not found in '${BUILD_DIR}'. Build it first or use --skip-build only when it exists."
fi

if [ -z "${WIN_DEPLOY_QT}" ]; then
    if command -v windeployqt.exe >/dev/null 2>&1; then
        WIN_DEPLOY_QT="$(command -v windeployqt.exe)"
    elif command -v windeployqt >/dev/null 2>&1; then
        WIN_DEPLOY_QT="$(command -v windeployqt)"
    fi
fi
if [ -z "${WIN_DEPLOY_QT}" ]; then
    prefix="$(cache_value CMAKE_PREFIX_PATH)"
    prefix="${prefix%%;*}"
    if [ -n "${prefix}" ]; then
        candidate="$(to_posix "${prefix}")/bin/windeployqt.exe"
        if [ -f "${candidate}" ]; then
            WIN_DEPLOY_QT="${candidate}"
        fi
    fi
fi
if [ -z "${WIN_DEPLOY_QT}" ] || [ ! -x "${WIN_DEPLOY_QT}" ]; then
    fail "windeployqt.exe was not found. Add Qt's bin directory to PATH or pass --windeployqt."
fi

echo "Executable: ${EXE}"
echo "windeployqt: ${WIN_DEPLOY_QT}"

STAGE="${OUT_DIR}/BeamEdge-Client"
case "${STAGE}" in
    ""|"/"|"${ROOT_DIR}")
        fail "Refusing unsafe output directory: '${OUT_DIR}'"
        ;;
esac
if [ -d "${STAGE}" ]; then
    echo "Cleaning ${STAGE}..."
    rm -rf -- "${STAGE}"
fi
mkdir -p "${STAGE}"
cp -f "${EXE}" "${STAGE}/beamedge_client.exe"
for icon in file_ebf.ico file_escn.ico; do
    cp -f "${ROOT_DIR}/ui/icons/${icon}" "${STAGE}/${icon}"
done

echo "Deploying Qt runtime..."
"${WIN_DEPLOY_QT}" --release --compiler-runtime --no-translations \
    --no-opengl-sw --no-system-d3d-compiler \
    --dir "$(to_native "${STAGE}")" "$(to_native "${STAGE}/beamedge_client.exe")"

compiler="$(cache_value CMAKE_CXX_COMPILER)"
if [ -n "${compiler}" ]; then
    compiler_dir="$(dirname "$(to_posix "${compiler}")")"
    for dll in libstdc++-6.dll libgcc_s_seh-1.dll libwinpthread-1.dll; do
        if [ ! -f "${STAGE}/${dll}" ] && [ -f "${compiler_dir}/${dll}" ]; then
            cp -f "${compiler_dir}/${dll}" "${STAGE}/${dll}"
        fi
    done
fi

for item in beamedge_client.exe Qt6Core.dll platforms/qwindows.dll; do
    if [ ! -f "${STAGE}/${item}" ]; then
        fail "Deployment is incomplete: missing ${item}"
    fi
done

cat > "${STAGE}/README.txt" <<EOF
BeamEdge Client - portable Windows build

Requirements:
- Windows 10/11, 64-bit (x64)
- A desktop session and network access to the BeamEdge board

Run beamedge_client.exe. Keep this whole folder together: the Qt DLLs,
platforms/qwindows.dll and the MinGW runtime DLLs are required.

Configuration is written to %LOCALAPPDATA%\\BeamEdge\\BeamEdge Client.
Recordings are written to the folder configured in Settings.

Packed: $(date '+%Y-%m-%d %H:%M:%S')
EOF

if [ "${NO_ZIP}" -eq 0 ]; then
    ZIP="${OUT_DIR}/BeamEdge-Client-portable.zip"
    rm -f -- "${ZIP}"
    echo "Creating ${ZIP}..."
    (
        cd "${OUT_DIR}"
        cmake -E tar cf "BeamEdge-Client-portable.zip" --format=zip "BeamEdge-Client"
    )
    echo "Portable zip: ${ZIP} ($(du -h "${ZIP}" | cut -f1))"
fi

echo "Portable folder: ${STAGE} ($(du -sh "${STAGE}" | cut -f1))"
