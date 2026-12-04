#!/usr/bin/env bash
# Crea Cronk-x.y.z-x86_64.AppImage con linuxdeploy y su complemento de GTK.
# Uso: packaging/linux/build-appimage.sh <carpeta de compilación> <versión> <carpeta destino>
set -euo pipefail

BUILD="$(realpath "$1")"
VERSION="$2"
OUT="$(realpath -m "$3")"
TOOLS="$BUILD/appimage-tools"
APPDIR="$BUILD/AppDir"

mkdir -p "$TOOLS" "$OUT"
rm -rf "$APPDIR"
if [ ! -x "$TOOLS/linuxdeploy-x86_64.AppImage" ]; then
  curl -fsSL -o "$TOOLS/linuxdeploy-x86_64.AppImage" \
    https://github.com/linuxdeploy/linuxdeploy/releases/download/continuous/linuxdeploy-x86_64.AppImage
  curl -fsSL -o "$TOOLS/linuxdeploy-plugin-gtk.sh" \
    https://raw.githubusercontent.com/linuxdeploy/linuxdeploy-plugin-gtk/master/linuxdeploy-plugin-gtk.sh
  chmod +x "$TOOLS"/*
fi

DESTDIR="$APPDIR" cmake --install "$BUILD" --prefix /usr

export PATH="$TOOLS:$PATH"
export APPIMAGE_EXTRACT_AND_RUN=1   # los runners no tienen FUSE
export DEPLOY_GTK_VERSION=4
export LINUXDEPLOY_OUTPUT_VERSION="$VERSION"
export OUTPUT="$OUT/cronk-$VERSION-x86_64.AppImage"

linuxdeploy-x86_64.AppImage --appdir "$APPDIR" \
  --executable "$APPDIR/usr/bin/cronk" \
  --executable "$APPDIR/usr/bin/cronk-cli" \
  --desktop-file "$APPDIR/usr/share/applications/cronk.desktop" \
  --icon-file "$APPDIR/usr/share/icons/hicolor/scalable/apps/cronk.svg" \
  --plugin gtk \
  --output appimage

echo "Listo: $OUTPUT"
