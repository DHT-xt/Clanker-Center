#!/bin/sh
# Desktop app previews need Xvfb, an invisible X server. With root: pacman -S xorg-server-xvfb.
# Without root this takes the same official, signed Arch package and keeps only its program
# in the user's data folder. Nothing is installed system-wide. Run again after a big update.
set -eu
target="${XDG_DATA_HOME:-$HOME/.local/share}/clanker-center/xvfb"
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
url=$(pacman -Sp xorg-server-xvfb --print-format '%l' | grep '/xorg-server-xvfb-')
case $url in https://*) ;; *) echo "No HTTPS mirror is configured" >&2; exit 1 ;; esac
curl -fsSL -m 120 -o "$work/pkg.tar.zst" "$url"
curl -fsSL -m 60 -o "$work/pkg.tar.zst.sig" "$url.sig"
pacman-key --verify "$work/pkg.tar.zst.sig" "$work/pkg.tar.zst"
mkdir "$work/out"
bsdtar -xf "$work/pkg.tar.zst" -C "$work/out" usr/bin/Xvfb
missing=$(ldd "$work/out/usr/bin/Xvfb" | grep 'not found' || true)
[ -z "$missing" ] || { echo "$missing" >&2; exit 1; }
mkdir -p "$target"
install -m 755 "$work/out/usr/bin/Xvfb" "$target/Xvfb"
echo "Ready: $target/Xvfb"
