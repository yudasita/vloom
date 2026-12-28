#!/bin/bash
set -euo pipefail

# macOS 用 VST3 + Standalone インストーラー (.pkg) 生成スクリプト
# 使い方:
#   ./installer/macos/build_pkg.sh [VERSION] [VST3_PATH] [STANDALONE_PATH] [OUTPUT_DIR]

SCRIPT_DIR="$(cd "$(dirname "$0")" && pwd)"
REPO_ROOT="$(cd "${SCRIPT_DIR}/../.." && pwd)"

VST3_PATH="${2:-${REPO_ROOT}/Builds/MacOSX/build/Release/VLOOM.vst3}"
STANDALONE_PATH="${3:-${REPO_ROOT}/Builds/MacOSX/build/Release/VLOOM.app}"
OUTPUT_DIR="${4:-${REPO_ROOT}/dist}"

if [ ! -d "${VST3_PATH}" ] || [ ! -f "${VST3_PATH}/Contents/Info.plist" ]; then
    echo "Error: VST3 bundle not found or invalid: ${VST3_PATH}" >&2
    exit 1
fi

if [ ! -d "${STANDALONE_PATH}" ] || [ ! -f "${STANDALONE_PATH}/Contents/Info.plist" ]; then
    echo "Error: Standalone app bundle not found or invalid: ${STANDALONE_PATH}" >&2
    exit 1
fi

if [ -n "${1:-}" ]; then
    VERSION="${1#v}"
else
    VERSION="$(/usr/libexec/PlistBuddy -c 'Print :CFBundleShortVersionString' "${VST3_PATH}/Contents/Info.plist" 2>/dev/null || echo "1.0.0")"
fi

VST3_BUNDLE_ID="world.yuda.VLOOM.vst3"
APP_BUNDLE_ID="world.yuda.VLOOM.standalone"
PKG_NAME="VLOOM-${VERSION}-macOS.pkg"
OUTPUT_PKG="${OUTPUT_DIR}/${PKG_NAME}"

WORK_DIR="$(mktemp -d "${TMPDIR:-/tmp}/vloom-pkg.XXXXXX")"
trap 'rm -rf "${WORK_DIR}"' EXIT

VST3_ROOT="${WORK_DIR}/vst3-root"
VST3_SCRIPTS="${WORK_DIR}/vst3-scripts"
VST3_PLIST="${WORK_DIR}/vst3-component.plist"
VST3_PKG="${WORK_DIR}/${VST3_BUNDLE_ID}.pkg"

APP_ROOT="${WORK_DIR}/app-root"
APP_SCRIPTS="${WORK_DIR}/app-scripts"
APP_PLIST="${WORK_DIR}/app-component.plist"
APP_PKG="${WORK_DIR}/${APP_BUNDLE_ID}.pkg"

DIST_XML="${WORK_DIR}/distribution.xml"

mkdir -p "${VST3_ROOT}/Library/Audio/Plug-Ins/VST3" "${VST3_SCRIPTS}"
mkdir -p "${APP_ROOT}/Applications" "${APP_SCRIPTS}"
mkdir -p "${OUTPUT_DIR}"

# --- Stage & ad-hoc sign VST3 bundle ---
echo "[build_pkg] Staging VST3 bundle: ${VST3_PATH}"
ditto "${VST3_PATH}" "${VST3_ROOT}/Library/Audio/Plug-Ins/VST3/VLOOM.vst3"
xattr -cr "${VST3_ROOT}/Library/Audio/Plug-Ins/VST3/VLOOM.vst3" 2>/dev/null || true
codesign --force --deep --sign - "${VST3_ROOT}/Library/Audio/Plug-Ins/VST3/VLOOM.vst3"

cp "${SCRIPT_DIR}/scripts/preinstall" "${VST3_SCRIPTS}/preinstall"
cp "${SCRIPT_DIR}/scripts/postinstall" "${VST3_SCRIPTS}/postinstall"
chmod 755 "${VST3_SCRIPTS}/preinstall" "${VST3_SCRIPTS}/postinstall"

# BundleIsRelocatable=false を指定し、別場所にある旧バンドルへの誤配置を防ぐ
pkgbuild --analyze --root "${VST3_ROOT}" "${VST3_PLIST}"
/usr/libexec/PlistBuddy -c 'Set :0:BundleIsRelocatable false' "${VST3_PLIST}" 2>/dev/null || true
/usr/libexec/PlistBuddy -c 'Set :0:BundleIsVersionChecked false' "${VST3_PLIST}" 2>/dev/null || true
/usr/libexec/PlistBuddy -c 'Set :0:BundleHasStrictIdentifier true' "${VST3_PLIST}" 2>/dev/null || true

echo "[build_pkg] Building VST3 component package..."
pkgbuild \
    --root "${VST3_ROOT}" \
    --component-plist "${VST3_PLIST}" \
    --scripts "${VST3_SCRIPTS}" \
    --identifier "${VST3_BUNDLE_ID}" \
    --version "${VERSION}" \
    --install-location "/" \
    "${VST3_PKG}"

# --- Stage & ad-hoc sign Standalone app bundle ---
echo "[build_pkg] Staging Standalone app bundle: ${STANDALONE_PATH}"
ditto "${STANDALONE_PATH}" "${APP_ROOT}/Applications/VLOOM.app"
xattr -cr "${APP_ROOT}/Applications/VLOOM.app" 2>/dev/null || true
codesign --force --deep --sign - "${APP_ROOT}/Applications/VLOOM.app"

cp "${SCRIPT_DIR}/standalone-scripts/preinstall" "${APP_SCRIPTS}/preinstall"
cp "${SCRIPT_DIR}/standalone-scripts/postinstall" "${APP_SCRIPTS}/postinstall"
chmod 755 "${APP_SCRIPTS}/preinstall" "${APP_SCRIPTS}/postinstall"

pkgbuild --analyze --root "${APP_ROOT}" "${APP_PLIST}"
/usr/libexec/PlistBuddy -c 'Set :0:BundleIsRelocatable false' "${APP_PLIST}" 2>/dev/null || true
/usr/libexec/PlistBuddy -c 'Set :0:BundleIsVersionChecked false' "${APP_PLIST}" 2>/dev/null || true
/usr/libexec/PlistBuddy -c 'Set :0:BundleHasStrictIdentifier true' "${APP_PLIST}" 2>/dev/null || true

echo "[build_pkg] Building Standalone component package..."
pkgbuild \
    --root "${APP_ROOT}" \
    --component-plist "${APP_PLIST}" \
    --scripts "${APP_SCRIPTS}" \
    --identifier "${APP_BUNDLE_ID}" \
    --version "${VERSION}" \
    --install-location "/" \
    "${APP_PKG}"

sed \
    -e "s/__VERSION__/${VERSION}/g" \
    -e "s/__VST3_PKG__/$(basename "${VST3_PKG}")/g" \
    -e "s/__APP_PKG__/$(basename "${APP_PKG}")/g" \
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
