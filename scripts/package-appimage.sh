#!/usr/bin/env bash
set -euo pipefail
[[ $# == 2 ]] || { echo "Usage: $0 build-dir ctranslate2-prefix" >&2; exit 2; }
build=$(realpath "$1")
prefix=$(realpath "$2")
appdir="$build/AppDir"
[[ ! -e "$appdir" ]] || { echo "AppDir already exists; use a clean build." >&2; exit 1; }
mkdir -p "$appdir/usr/bin" "$appdir/usr/lib" "$appdir/usr/share/licenses"
install -m755 "$build/UndefinedFantasticTranslation" "$appdir/usr/bin/"
install -m755 packaging/AppRun "$appdir/AppRun"
install -m644 packaging/UndefinedFantasticTranslation.desktop packaging/UndefinedFantasticTranslation.svg "$appdir/"
# Target Debian GNOME's GTK, glibc, libstdc++, Wayland and system graphics stack.
# Bundle the inference-specific libraries; do not bundle host graphics drivers.
deps=$(LD_LIBRARY_PATH="$prefix/lib" ldd "$build/UndefinedFantasticTranslation")
stems=(libctranslate2 libdnnl libsentencepiece)
packages=(libdnnl3 libsentencepiece0)
if awk '$1 ~ /^libcld2\.so/ && $2 == "=>" { found=1 } END { exit !found }' <<<"$deps"; then
  stems+=(libcld2)
  packages+=(libcld2-0)
fi
# SentencePiece may link a distro-specific protobuf-lite ABI. Bundle it only if actually linked.
if awk '$1 ~ /^libprotobuf-lite\.so/ && $2 == "=>" { found=1 } END { exit !found }' <<<"$deps"; then
  stems+=(libprotobuf-lite)
  packages+=(libprotobuf-lite32t64)
fi
for stem in "${stems[@]}"; do
  source=$(awk -v p="$stem" '$1 ~ ("^" p "\\.so") && $2 == "=>" && $3 ~ "^/" {print $3; exit}' <<<"$deps")
  [[ -n "$source" ]] || { echo "Missing dependency: $stem" >&2; exit 1; }
  soname=$(readelf -d "$source" | sed -n 's/.*SONAME.*\[\([^]]*\)\].*/\1/p')
  [[ -n "$soname" ]] || exit 1
  install -m755 "$source" "$appdir/usr/lib/$soname"
done
# Include distro copyright notices and upstream license; don't bundle model weights.
install -m644 "$prefix/share/uft-licenses/"*-LICENSE "$appdir/usr/share/licenses/"
for package in "${packages[@]}"; do
  if [[ -f "/usr/share/doc/$package/copyright" ]]; then
    install -m644 "/usr/share/doc/$package/copyright" "$appdir/usr/share/licenses/$package"
  else
    echo "Missing license notice for $package" >&2; exit 1
  fi
done
install -m644 LICENSE "$appdir/usr/share/licenses/application"
if [[ -n "${UFT_LLAMA_LICENSE:-}" ]]; then
  install -m644 "$UFT_LLAMA_LICENSE" "$appdir/usr/share/licenses/llama.cpp-LICENSE"
fi
strip --strip-unneeded "$appdir/usr/bin/UndefinedFantasticTranslation"
LD_LIBRARY_PATH="$appdir/usr/lib" ldd "$appdir/usr/bin/UndefinedFantasticTranslation" | tee "$build/appimage-dependencies.txt"
if grep -q 'not found' "$build/appimage-dependencies.txt"; then exit 1; fi
tool="$build/appimagetool-x86_64.AppImage"
runtime="$build/runtime-x86_64"
curl --fail --location --retry 3 -o "$tool" https://github.com/AppImage/appimagetool/releases/download/1.9.1/appimagetool-x86_64.AppImage
curl --fail --location --retry 3 -o "$runtime" https://github.com/AppImage/type2-runtime/releases/download/20251108/runtime-x86_64
printf '%s  %s\n' ed4ce84f0d9caff66f50bcca6ff6f35aae54ce8135408b3fa33abfc3cb384eb0 "$tool" 2fca8b443c92510f1483a883f60061ad09b46b978b2631c807cd873a47ec260d "$runtime" | sha256sum -c -
chmod +x "$tool"
out="$build/UndefinedFantasticTranslation-preview-x86_64.AppImage"
ARCH=x86_64 APPIMAGE_EXTRACT_AND_RUN=1 "$tool" --runtime-file "$runtime" "$appdir" "$out"
chmod +x "$out"
(cd "$build" && "$out" --appimage-extract >/dev/null && test -x squashfs-root/AppRun && test -x squashfs-root/usr/bin/UndefinedFantasticTranslation && rm -rf squashfs-root)
(cd "$build" && sha256sum "$(basename "$out")" > "$(basename "$out").sha256")
