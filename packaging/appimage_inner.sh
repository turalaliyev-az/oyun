#!/usr/bin/env bash
# AppImage-in içini hazırlayır (Docker konteynerində işlədilir: /src = repo kökü).
set -euo pipefail

SRC=/src
APPDIR=/tmp/AppDir
OUT="$SRC/packaging/output"
rm -rf "$APPDIR"
mkdir -p "$APPDIR/usr/bin" "$APPDIR/usr/lib" "$OUT"

# 1) Oyunu konteynerdəki OpenCV ilə yığ (freetype modulu yoxdur → stb_truetype fallback işə düşür)
cmake -S "$SRC/cpp" -B /tmp/ra-b -GNinja -DCMAKE_BUILD_TYPE=Release -DOpenCV_DIR=/opt/opencv/lib/cmake/opencv4
cmake --build /tmp/ra-b
strip /tmp/ra-b/reflex_arena
cp /tmp/ra-b/reflex_arena "$APPDIR/usr/bin/"

# 2) Model + şriftlər (oyun onları exe qovluğunun yanında axtarır)
mkdir -p "$APPDIR/usr/bin/models" "$APPDIR/usr/bin/fonts"
cp "$SRC/cpp/models/rtmpose-s.onnx" "$APPDIR/usr/bin/models/"
cp "$SRC/cpp/fonts/DejaVuSans.ttf" "$SRC/cpp/fonts/DejaVuSans-Bold.ttf" "$APPDIR/usr/bin/fonts/"
cp "$SRC/cpp/fonts/LICENSE.txt" "$APPDIR/usr/bin/fonts/"
cp "$SRC/cpp/models/LICENSE.txt" "$APPDIR/usr/bin/models/"

# 3) Paylaşılan kitabxanaları rekursiv topla (glibc nüvəsi istisna olmaqla)
copydeps() {
    local bin=$1
    local seen=/tmp/seen.txt pending=/tmp/pending.txt lib
    : > "$seen"; : > "$pending"
    ldd "$bin" | awk '/=> \//{print $3}' > "$pending"
    while [ -s "$pending" ]; do
        lib=$(head -1 "$pending"); sed -i 1d "$pending"
        [ -z "$lib" ] && continue
        if grep -qxF "$lib" "$seen"; then continue; fi
        echo "$lib" >> "$seen"
        case "$(basename "$lib")" in
            libc.so*|libm.so*|libpthread.so*|librt.so*|libdl.so*|ld-linux*|libnss_*|libresolv.so*|libutil.so*|libnsl.so*)
                continue ;;
        esac
        cp -L "$lib" "$APPDIR/usr/lib/"
        ldd "$lib" 2>/dev/null | awk '/=> \//{print $3}' >> "$pending"
    done
}
copydeps "$APPDIR/usr/bin/reflex_arena"

# 4) AppRun, .desktop, ikon
cat > "$APPDIR/AppRun" <<'EOF'
#!/bin/sh
SELF=$(readlink -f "$0")
HERE=$(dirname "$SELF")
export LD_LIBRARY_PATH="$HERE/usr/lib${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}"
[ -z "$GDK_BACKEND" ] && export GDK_BACKEND=x11
# Host-un gio/gdk modulları paketlənmiş glib-lə uyğun gəlməyə bilər: modul axtarışını boş saxla
[ -z "$GIO_MODULE_DIR" ] && export GIO_MODULE_DIR="$HERE/usr/lib/gio/modules"
exec "$HERE/usr/bin/reflex_arena" "$@"
EOF
chmod +x "$APPDIR/AppRun"

cat > "$APPDIR/reflex_arena.desktop" <<'EOF'
[Desktop Entry]
Name=Reflex Arena
Comment=Kamera ilə bədən hərəkətləri ilə oynanan oyunlar toplusu
Exec=AppRun
Icon=reflex_arena
Terminal=false
Type=Application
Categories=Game;SportsGame;
EOF
cp "$SRC/packaging/reflex_arena.png" "$APPDIR/reflex_arena.png"

# 5) appimagetool ilə paketlə
wget -q https://github.com/AppImage/appimagetool/releases/download/continuous/appimagetool-x86_64.AppImage \
     -O /tmp/appimagetool
chmod +x /tmp/appimagetool
cd /tmp
APPIMAGE_EXTRACT_AND_RUN=1 ARCH=x86_64 /tmp/appimagetool "$APPDIR" "$OUT/ReflexArena-x86_64.AppImage"
chmod +x "$OUT/ReflexArena-x86_64.AppImage"
echo "OK: $OUT/ReflexArena-x86_64.AppImage"
