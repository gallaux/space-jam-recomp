#!/bin/sh
# SDL2 for a download on Linux or Mac: sdl.sh OUT. It finds the system's sound and windows when it runs.
set -eu
out=$1 version=2.32.10 sum=5f5993c530f084535c65a6879e9b26ad441169b3e25d789d83287040a9ca5165
work=$(mktemp -d)
curl -fsSL -o "$work/sdl.tar.gz" "https://github.com/libsdl-org/SDL/releases/download/release-$version/SDL2-$version.tar.gz"
echo "$sum  $work/sdl.tar.gz" | shasum -a 256 -c -
tar xf "$work/sdl.tar.gz" -C "$work"
cmake -S "$work/SDL2-$version" -B "$work/build" -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX="$out" \
    -DCMAKE_OSX_DEPLOYMENT_TARGET=11.0 -DSDL_STATIC=OFF -DSDL_TEST=OFF
cmake --build "$work/build" -j 4
cmake --install "$work/build"
rm -rf "$work"
