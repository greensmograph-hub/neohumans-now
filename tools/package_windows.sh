#!/bin/bash
# Makes neohumans-<version>-windows.zip on Linux: unzip and double-click, nothing to install.
# Needs g++-mingw-w64-x86-64 and zip. Usage: tools/package_windows.sh [folder]
set -e
root=$(cd "$(dirname "$0")/.." && pwd)
version=$(sed -nE 's/^## ([0-9]+\.[0-9]+\.[0-9]+).*/\1/p' "$root/CHANGELOG.md" | head -1)
out=$(realpath "${1:-.}")/neohumans-$version-windows.zip
work=$(mktemp -d)
cmake -S "$root" -B "$work/build" -DCMAKE_SYSTEM_NAME=Windows -DCMAKE_BUILD_TYPE=Release -DNEO_PACKAGE=ON \
  -DCMAKE_C_COMPILER=x86_64-w64-mingw32-gcc-posix -DCMAKE_CXX_COMPILER=x86_64-w64-mingw32-g++-posix -DCMAKE_EXE_LINKER_FLAGS=-static > /dev/null
cmake --build "$work/build" -j4 --target neohumans neo_assets > /dev/null
mkdir "$work/Neohumans"
cp "$work/build/src/app/neohumans.exe" "$work/Neohumans/Neohumans.exe"
x86_64-w64-mingw32-strip "$work/Neohumans/Neohumans.exe"
cp -r "$work/build/src/app/assets" "$work/Neohumans/assets"
cp "$root/tools/READ_ME_FIRST.txt" "$work/Neohumans/"
cp "$root/CHANGELOG.md" "$work/Neohumans/WHATS_NEW.txt"
rm -f "$out"
(cd "$work" && zip -qr "$out" Neohumans)
rm -rf "$work"
echo "$out"
