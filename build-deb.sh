#!/usr/bin/env bash
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
cd "${SCRIPT_DIR}"

for cmd in cmake dpkg-buildpackage dpkg-parsechangelog dpkg; do
    if ! command -v "${cmd}" >/dev/null 2>&1; then
        echo "Missing required command: ${cmd}"
        exit 1
    fi
done

BUILD_DIR="${SCRIPT_DIR}/build"
DIST_DIR="${SCRIPT_DIR}/dist"

# The version comes from debian/changelog (the single source of truth).
VERSION="$(dpkg-parsechangelog -S Version)"
ARCH="$(dpkg --print-architecture)"
echo "Building qdeb ${VERSION} (${ARCH})"

echo "[1/4] Configuring CMake..."
cmake -S . -B "${BUILD_DIR}" -DCMAKE_BUILD_TYPE=Release

echo "[2/4] Building project..."
cmake --build "${BUILD_DIR}" -j"$(nproc)"

echo "[3/4] Building Debian package with dpkg-buildpackage..."
dpkg-buildpackage -us -uc -b

DEB_FILE="../qdeb_${VERSION}_${ARCH}.deb"

mkdir -p "${DIST_DIR}"

if [[ -f "${DEB_FILE}" ]]; then
    cp -f "${DEB_FILE}" "${DIST_DIR}/"
    echo "[4/4] Package ready: ${DIST_DIR}/$(basename "${DEB_FILE}")"
else
    echo "Package not found at expected path: ${DEB_FILE}"
    echo "Available Debian artifacts in parent directory:"
    ls -1 ../qdeb_* || true
    exit 1
fi
