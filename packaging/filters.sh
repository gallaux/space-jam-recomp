#!/bin/sh
# librashader (the TV filters) for a Linux download: filters.sh OUT. Its makers have none for Linux; the game needs only its
# OpenGL part.
set -eu
out=$1 tag=librashader-v0.12.0 commit=87e8a97b50516d997defeaa168173dcd185d4022
work=$(mktemp -d)
git clone -q --depth 1 --recurse-submodules --shallow-submodules -b "$tag" https://github.com/SnowflakePowered/librashader "$work"
[ "$(git -C "$work" rev-parse HEAD)" = "$commit" ] || { echo "$tag is not what it was" >&2; exit 1; }
cargo build --manifest-path "$work/Cargo.toml" --locked --package librashader-capi --profile optimized \
    --no-default-features --features runtime-opengl
mkdir -p "$out/licenses"
cp "$work/target/optimized/liblibrashader_capi.so" "$out/librashader.so"
strip --strip-unneeded "$out/librashader.so"
cp "$work"/LICENSE*.md "$out/licenses/"
rm -rf "$work"
