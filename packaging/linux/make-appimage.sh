#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-or-later
#
# Build AdvenTally-<version>-linux-x86_64.AppImage from a configured and
# built release tree. The install step already bundles the Qt runtime
# (qt_generate_deploy_qml_app_script), so the AppDir is just that install
# tree plus the desktop file and icon at its root.
#
#   packaging/linux/make-appimage.sh build/release [out-dir]
set -euo pipefail

build=$(cd "$1" && pwd)
out=$(mkdir -p "${2:-$build}" && cd "${2:-$build}" && pwd)
here=$(cd "$(dirname "$0")" && pwd)

version=$(sed -n 's/^CMAKE_PROJECT_VERSION:STATIC=//p' "$build/CMakeCache.txt")
[ -n "$version" ] || { echo "no project version in $build/CMakeCache.txt" >&2; exit 1; }

# appimagetool, pinned by version and checksum.
tool_version=1.9.0
tool_sha256=46fdd785094c7f6e545b61afcfb0f3d98d8eab243f644b4b17698c01d06083d1
tool="$build/appimagetool-$tool_version-x86_64.AppImage"
if [ ! -x "$tool" ]; then
    curl -fsSL --retry 3 -o "$tool.part" \
        "https://github.com/AppImage/appimagetool/releases/download/$tool_version/appimagetool-x86_64.AppImage"
    echo "$tool_sha256  $tool.part" | sha256sum -c -
    chmod +x "$tool.part"
    mv "$tool.part" "$tool"
fi

work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
appdir="$work/AppDir"
cmake --install "$build" --prefix "$appdir/usr"

cp "$here/org.adventally.AdvenTally.desktop" "$appdir/"
cp "$here/adventally.png" "$appdir/org.adventally.AdvenTally.png"
ln -s usr/bin/AdvenTally "$appdir/AppRun"

target="$out/AdvenTally-$version-linux-x86_64.AppImage"
# No FUSE on CI runners: let the tool extract itself.
ARCH=x86_64 APPIMAGE_EXTRACT_AND_RUN=1 "$tool" --no-appstream "$appdir" "$target"
echo "$target"
