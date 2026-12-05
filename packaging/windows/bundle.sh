#!/usr/bin/env bash
# Junta cronk.exe con todo lo que GTK necesita en Windows (se ejecuta en MSYS2, entorno UCRT64).
# Uso: packaging/windows/bundle.sh <carpeta de compilación> <carpeta destino>
set -euo pipefail

BUILD="$1"
DEST="$2"
PREFIX="${MINGW_PREFIX:-/ucrt64}"

rm -rf "$DEST"
mkdir -p "$DEST/bin" "$DEST/lib" "$DEST/share/glib-2.0/schemas" "$DEST/share/icons"

cp "$BUILD/cronk.exe" "$BUILD/cronk-cli.exe" "$DEST/bin/"

# Cargadores de imágenes: los iconos simbólicos de Adwaita son SVG (librsvg).
cp -r "$PREFIX/lib/gdk-pixbuf-2.0" "$DEST/lib/"
find "$DEST/lib/gdk-pixbuf-2.0" -name '*.a' -delete

# Copia recursiva de las DLL de MSYS2 que usan los ejecutables y los cargadores.
copy_deps() {
  # "|| true": una DLL sin dependencias de MSYS2 deja a grep sin coincidencias (código 1),
  # y con pipefail eso abortaba el script en silencio.
  { ldd "$1" | awk '{print $3}' | grep -i "^${PREFIX}/bin/" || true; } | while read -r dll; do
    local name
    name="$(basename "$dll")"
    if [ ! -f "$DEST/bin/$name" ]; then
      cp "$dll" "$DEST/bin/"
      copy_deps "$dll"
    fi
  done
}
for f in "$DEST"/bin/*.exe "$DEST"/lib/gdk-pixbuf-2.0/2.10.0/loaders/*.dll; do
  copy_deps "$f"
done
# GLib lanza este ayudante para algunas operaciones (abrir carpetas, etc.).
cp "$PREFIX/bin/gspawn-win64-helper.exe" "$PREFIX/bin/gspawn-win64-helper-console.exe" "$DEST/bin/" 2>/dev/null || true

# Caché de cargadores con rutas relativas a la carpeta de instalación.
GDK_PIXBUF_MODULEDIR="$DEST/lib/gdk-pixbuf-2.0/2.10.0/loaders" \
  gdk-pixbuf-query-loaders > "$DEST/lib/gdk-pixbuf-2.0/2.10.0/loaders.cache"
sed -i -E 's#"[^"]*(lib[\\/]+gdk-pixbuf-2\.0[^"]*)"#"\1"#' "$DEST/lib/gdk-pixbuf-2.0/2.10.0/loaders.cache"

# Esquemas de GSettings que usa GTK (selector de archivos, etc.).
cp "$PREFIX"/share/glib-2.0/schemas/org.gtk.* "$DEST/share/glib-2.0/schemas/"
glib-compile-schemas "$DEST/share/glib-2.0/schemas"

# Iconos.
cp -r "$PREFIX/share/icons/Adwaita" "$PREFIX/share/icons/hicolor" "$DEST/share/icons/"
mkdir -p "$DEST/share/icons/hicolor/scalable/apps"
cp packaging/linux/cronk.svg "$DEST/share/icons/hicolor/scalable/apps/cronk.svg"
gtk4-update-icon-cache -q -t -f "$DEST/share/icons/Adwaita" || true
gtk4-update-icon-cache -q -t -f "$DEST/share/icons/hicolor" || true

cp README.md "$DEST/LEEME.md" 2>/dev/null || true
echo "Listo: $DEST ($(du -sh "$DEST" | cut -f1))"
