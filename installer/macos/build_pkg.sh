#!/bin/bash
set -euo pipefail

# macOS 用 VST3 インストーラー (.pkg) 生成スクリプト
# 使い方:
#   ./installer/macos/build_pkg.sh [VERSION] [VST3_PATH] [OUTPUT_DIR]

SCRIPT_DIR="$(cd "$(dirname "$0")" && pwd)"
REPO_ROOT="$(cd "${SCRIPT_DIR}/../.." && pwd)"

VST3_PATH="${2:-${REPO_ROOT}/Builds/MacOSX/build/Release/VLOOM.vst3}"
OUTPUT_DIR="${3:-${REPO_ROOT}/dist}"

if [ ! -d "${VST3_PATH}" ] || [ ! -f "${VST3_PATH}/Contents/Info.plist" ]; then
    echo "Error: VST3 bundle not found or invalid: ${VST3_PATH}" >&2
    exit 1
fi

if [ -n "${1:-}" ]; then
    VERSION="${1#v}"
else
    VERSION="$(/usr/libexec/PlistBuddy -c 'Print :CFBundleShortVersionString' "${VST3_PATH}/Contents/Info.plist" 2>/dev/null || echo "1.0.0")"
fi

BUNDLE_ID="world.yuda.VLOOM.vst3"
PKG_NAME="VLOOM-${VERSION}-macOS-VST3.pkg"
OUTPUT_PKG="${OUTPUT_DIR}/${PKG_NAME}"

WORK_DIR="$(mktemp -d "${TMPDIR:-/tmp}/vloom-pkg.XXXXXX")"
trap 'rm -rf "${WORK_DIR}"' EXIT

PAYLOAD_ROOT="${WORK_DIR}/root"
SCRIPTS_DIR="${WORK_DIR}/scripts"
COMPONENT_PLIST="${WORK_DIR}/component.plist"
COMPONENT_PKG="${WORK_DIR}/${BUNDLE_ID}.pkg"
DIST_XML="${WORK_DIR}/distribution.xml"

mkdir -p "${PAYLOAD_ROOT}/Library/Audio/Plug-Ins/VST3"
mkdir -p "${SCRIPTS_DIR}"
mkdir -p "${OUTPUT_DIR}"

echo "[build_pkg] Staging VST3 bundle: ${VST3_PATH}"
ditto "${VST3_PATH}" "${PAYLOAD_ROOT}/Library/Audio/Plug-Ins/VST3/VLOOM.vst3"

# 拡張属性を除去し、アドホック署名をクリーンに付け直す（Developer ID なし配布向け）
xattr -cr "${PAYLOAD_ROOT}/Library/Audio/Plug-Ins/VST3/VLOOM.vst3" 2>/dev/null || true
codesign --force --deep --sign - "${PAYLOAD_ROOT}/Library/Audio/Plug-Ins/VST3/VLOOM.vst3"

# スクリプトの配置と実行権限付与
cp "${SCRIPT_DIR}/scripts/preinstall" "${SCRIPTS_DIR}/preinstall"
cp "${SCRIPT_DIR}/scripts/postinstall" "${SCRIPTS_DIR}/postinstall"
chmod 755 "${SCRIPTS_DIR}/preinstall" "${SCRIPTS_DIR}/postinstall"

# BundleIsRelocatable=false を指定し、別場所にある旧バンドルへの誤配置を防ぐ
pkgbuild --analyze --root "${PAYLOAD_ROOT}" "${COMPONENT_PLIST}"
/usr/libexec/PlistBuddy -c 'Set :0:BundleIsRelocatable false' "${COMPONENT_PLIST}" 2>/dev/null || true
/usr/libexec/PlistBuddy -c 'Set :0:BundleIsVersionChecked false' "${COMPONENT_PLIST}" 2>/dev/null || true
/usr/libexec/PlistBuddy -c 'Set :0:BundleHasStrictIdentifier true' "${COMPONENT_PLIST}" 2>/dev/null || true

echo "[build_pkg] Building component package..."
pkgbuild \
    --root "${PAYLOAD_ROOT}" \
    --component-plist "${COMPONENT_PLIST}" \
    --scripts "${SCRIPTS_DIR}" \
    --identifier "${BUNDLE_ID}" \
    --version "${VERSION}" \
    --install-location "/" \
    "${COMPONENT_PKG}"

sed \
    -e "s/__VERSION__/${VERSION}/g" \
    -e "s/__COMPONENT_PKG__/$(basename "${COMPONENT_PKG}")/g" \
    "${SCRIPT_DIR}/distribution.xml.in" > "${DIST_XML}"

echo "[build_pkg] Building product installer: ${OUTPUT_PKG}"
rm -f "${OUTPUT_PKG}"
productbuild \
    --distribution "${DIST_XML}" \
    --resources "${SCRIPT_DIR}/resources" \
    --package-path "${WORK_DIR}" \
    "${OUTPUT_PKG}"

echo "[build_pkg] Done: ${OUTPUT_PKG}"
ls -lh "${OUTPUT_PKG}"
