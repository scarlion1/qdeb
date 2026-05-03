#!/usr/bin/env bash
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
PREFIX="${PREFIX:-/usr}"
BINDIR="${BINDIR:-${PREFIX}/bin}"
APPDIR="${APPDIR:-${PREFIX}/share/applications}"
ICON_BASE="${ICON_BASE:-${PREFIX}/share/icons/hicolor}"
MIME_PKG_DIR="${MIME_PKG_DIR:-${PREFIX}/share/mime/packages}"

BINARY_PATH="${1:-${SCRIPT_DIR}/build/qdeb}"

if [[ "${EUID}" -ne 0 ]]; then
    echo "Please run as root (e.g., sudo ./install.sh)."
    exit 1
fi

if [[ ! -f "${BINARY_PATH}" ]]; then
    echo "Binary not found at: ${BINARY_PATH}"
    echo "Build first (cmake -S . -B build && cmake --build build), or pass path as arg 1."
    exit 1
fi

install -d "${BINDIR}" "${APPDIR}" "${MIME_PKG_DIR}"
install -m 0755 "${BINARY_PATH}" "${BINDIR}/qdeb"
install -m 0644 "${SCRIPT_DIR}/qdeb.desktop" "${APPDIR}/qdeb.desktop"
install -m 0644 "${SCRIPT_DIR}/mime/qdeb.xml" "${MIME_PKG_DIR}/qdeb.xml"

for size in 16 32 48 64 128 256; do
    install -d "${ICON_BASE}/${size}x${size}/apps"
    install -m 0644 "${SCRIPT_DIR}/icons/hicolor/${size}x${size}/apps/qdeb.png" \
        "${ICON_BASE}/${size}x${size}/apps/qdeb.png"
done

install -d "${ICON_BASE}/scalable/apps"
install -m 0644 "${SCRIPT_DIR}/icons/hicolor/scalable/apps/qdeb.svg" \
    "${ICON_BASE}/scalable/apps/qdeb.svg"

if command -v update-desktop-database >/dev/null 2>&1; then
    update-desktop-database -q "${APPDIR}" || true
fi

if command -v update-mime-database >/dev/null 2>&1; then
    update-mime-database "${PREFIX}/share/mime" || true
fi

if command -v gtk-update-icon-cache >/dev/null 2>&1; then
    gtk-update-icon-cache -q -t -f "${ICON_BASE}" || true
fi

echo "QDeb installed successfully to ${PREFIX}."
