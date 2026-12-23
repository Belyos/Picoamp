#!/bin/sh
# Builds every release file into dist/: one APK per processor type, one for all, and checksums.
set -e
cd "$(dirname "$0")"; V=$(sed -n 's/.*versionName="\([^"]*\)".*/\1/p' app/AndroidManifest.xml); rm -rf dist; mkdir dist
b() { n=$1; shift; ./build.sh "$@"; cp build/picoamp.apk "dist/Picoamp-$V-$n.apk"; }
b arm64-v8a arm64-v8a
b armeabi-v7a armeabi-v7a
b x86_64 x86_64
b universal arm64-v8a armeabi-v7a x86_64
(cd dist; sha256sum *.apk > SHA256SUMS.txt; cat SHA256SUMS.txt)
