#!/usr/bin/env bash
# Package a build made with -DKEEPASSXC_DIST_TYPE=AppImage -DCMAKE_INSTALL_PREFIX=/usr
#
#   utils/xl-appimage.sh <build directory> <output file>
set -euo pipefail

source=$(cd "$(dirname "$0")/.." && pwd)
build=$(cd "$1" && pwd)
output=$(realpath -m "$2")
appdir=$build/AppDir
tools=$build/appimage-tools

mkdir -p "$tools"
# These run while a release is built, so each one is a fixed version whose contents are checked
download() {
    [ -f "$tools/$1" ] || curl -fsSL -o "$tools/$1" "https://github.com/$2/releases/download/$3/$1"
    echo "$4  $tools/$1" | sha256sum --check --quiet
    chmod +x "$tools/$1"
}
download linuxdeploy-x86_64.AppImage linuxdeploy/linuxdeploy 1-alpha-20251107-1 \
    c20cd71e3a4e3b80c3483cef793cda3f4e990aca14014d23c544ca3ce1270b4d
download linuxdeploy-plugin-qt-x86_64.AppImage linuxdeploy/linuxdeploy-plugin-qt 1-alpha-20250213-1 \
    15106be885c1c48a021198e7e1e9a48ce9d02a86dd0a1848f00bdbf3c1c92724
download appimagetool-x86_64.AppImage AppImage/appimagetool 1.9.1 \
    ed4ce84f0d9caff66f50bcca6ff6f35aae54ce8135408b3fa33abfc3cb384eb0
download runtime-x86_64 AppImage/type2-runtime 20251108 \
    2fca8b443c92510f1483a883f60061ad09b46b978b2631c807cd873a47ec260d

rm -rf "$appdir"
DESTDIR=$appdir cmake --install "$build" --strip >/dev/null

# KeePassXL's names on the desktop, so that both programs can be installed
share=$appdir/usr/share
desktop=$share/applications/org.keepassxl.KeePassXL.desktop
sed 's/^Name=.*/Name=KeePassXL/; s/^Exec=.*/Exec=keepassxl %f/; s/^TryExec=.*/TryExec=keepassxl/
    s/^Icon=.*/Icon=keepassxl/; s/^StartupWMClass=.*/StartupWMClass=keepassxl/; /^Comment/d' \
    "$share/applications/org.keepassxc.KeePassXC.desktop" >"$desktop"
rm -rf "$share/applications/org.keepassxc.KeePassXC.desktop" "$share/metainfo" "$share/polkit-1" "$share/mime" "$share/icons"
mkdir -p "$share/icons/hicolor/256x256/apps"
cp "$source/share/icons/application/256x256/apps/keepassxc.png" "$share/icons/hicolor/256x256/apps/keepassxl.png"

export APPIMAGE_EXTRACT_AND_RUN=1 QMAKE=${QMAKE:-qmake6} PATH=$tools:$PATH
export EXTRA_PLATFORM_PLUGINS="libqwayland-generic.so;libqwayland-egl.so;libqoffscreen.so"
"$tools/linuxdeploy-x86_64.AppImage" --appdir "$appdir" --plugin qt --custom-apprun "$source/share/xl/AppRun" \
    --desktop-file "$desktop" --icon-file "$share/icons/hicolor/256x256/apps/keepassxl.png" \
    --executable "$appdir/usr/bin/keepassxl" --executable "$appdir/usr/bin/keepassxl-cli" \
    --executable "$appdir/usr/bin/keepassxl-proxy" >"$build/linuxdeploy.log" 2>&1 || { tail -30 "$build/linuxdeploy.log"; exit 1; }
mkdir -p "$(dirname "$output")"
ARCH=x86_64 "$tools/appimagetool-x86_64.AppImage" --no-appstream --runtime-file "$tools/runtime-x86_64" "$appdir" "$output" >"$build/appimagetool.log" 2>&1 \
    || { tail -30 "$build/appimagetool.log"; exit 1; }
echo "$output"
