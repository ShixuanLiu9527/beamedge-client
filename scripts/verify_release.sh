#!/usr/bin/env bash
# Verify a release tag against the repository before a release is built.
#
# Checks that the tag matches the project version in VERSION and that
# docs/releases/<tag>.md exists. This is the same check the GitHub release
# workflow runs; root release.sh calls it before pushing the tag.
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
ROOT_DIR="$(cd "${SCRIPT_DIR}/.." && pwd)"
TAG="${GITHUB_REF_NAME:-}"

usage()
{
    cat <<EOF
Usage: $0 [--tag] TAG

Verify release tag TAG (for example v1.0.0) against VERSION and the release
notes. When TAG is omitted, GITHUB_REF_NAME is used.
EOF
}

while [ $# -gt 0 ]; do
    case "$1" in
        --tag)
            [ $# -ge 2 ] || { echo "Missing value for --tag" >&2; exit 2; }
            TAG="$2"
            shift 2
            ;;
        -h|--help)
            usage
            exit 0
            ;;
        -*)
            echo "Unknown option: $1" >&2
            usage >&2
            exit 2
            ;;
        *)
            TAG="$1"
            shift
            ;;
    esac
done

fail()
{
    echo "ERROR: $*" >&2
    exit 1
}

if [ -z "${TAG}" ]; then
    fail "No tag was provided and GITHUB_REF_NAME is not set."
fi
if ! [[ "${TAG}" =~ ^v[0-9]+\.[0-9]+\.[0-9]+$ ]]; then
    fail "Invalid tag '${TAG}'. Expected the form v<major>.<minor>.<patch>, for example v1.0.0."
fi

VERSION_FILE="${ROOT_DIR}/VERSION"
if [ ! -s "${VERSION_FILE}" ]; then
    fail "Missing or empty VERSION file."
fi
VERSION="$(head -n 1 "${VERSION_FILE}" | tr -d '[:space:]')"
if ! [[ "${VERSION}" =~ ^[0-9]+\.[0-9]+\.[0-9]+$ ]]; then
    fail "Invalid version in VERSION: '${VERSION}'."
fi
if [ "${TAG}" != "v${VERSION}" ]; then
    fail "Tag ${TAG} does not match project version v${VERSION}."
fi

NOTES="${ROOT_DIR}/docs/releases/${TAG}.md"
if [ ! -s "${NOTES}" ]; then
    fail "Missing or empty release notes: docs/releases/${TAG}.md"
fi

echo "Verified ${TAG} against project version v${VERSION} and docs/releases/${TAG}.md."
