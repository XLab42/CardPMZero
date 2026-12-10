#!/usr/bin/env bash
# SPDX-FileCopyrightText: 2026 XLab42
# SPDX-License-Identifier: MIT
#
# Builds the Proxmark3 (Iceman) firmware OS image from the same tag/commit as the
# bundled client, so the app can flash a matching firmware. Bare-metal ARM
# firmware, so it cross-compiles natively on amd64 (no QEMU needed):
#   docker run --rm -v "$PWD:/work" -w /work debian:trixie \
#     bash scripts/build-pm3-firmware.sh 85287c5ae... /work/out PM3GENERIC
#
# Only fullimage (the OS): the app never writes the bootloader, so no bootrom image.
# Output: <out>/firmware/<PLATFORM>/fullimage.elf, <out>/firmware/VERSION.txt
#         (git describe of the source), SOURCE.txt and LICENSE.txt (GPL-3.0).
set -euo pipefail

version="${1:?usage: build-pm3-firmware.sh <iceman tag or commit> <out dir> [platforms]}"
out="${2:?usage: build-pm3-firmware.sh <iceman tag or commit> <out dir> [platforms]}"
platforms="${3:-PM3GENERIC}"
repo="https://github.com/RfidResearchGroup/proxmark3"

export DEBIAN_FRONTEND=noninteractive
apt-get update
apt-get install -y --no-install-recommends \
  ca-certificates git build-essential pkg-config file \
  gcc-arm-none-eabi libnewlib-arm-none-eabi libnewlib-dev liblz4-dev

src="$(mktemp -d)/proxmark3"
git clone --filter=blob:none --no-checkout "$repo" "$src"
git -C "$src" checkout --quiet "$version"

dest="$out/firmware"
rm -rf "$dest"
mkdir -p "$dest"
for platform in $platforms; do
  make -C "$src" clean >/dev/null
  make -C "$src" -j"$(nproc)" fullimage PLATFORM="$platform"
  mkdir -p "$dest/$platform"
  cp "$src/armsrc/obj/fullimage.elf" "$dest/$platform/fullimage.elf"
done
git -C "$src" describe --tags --always > "$dest/VERSION.txt"
cp "$src/LICENSE.txt" "$dest/LICENSE.txt" 2>/dev/null || cp "$src/LICENSE" "$dest/LICENSE.txt"
cat > "$dest/SOURCE.txt" <<EOF
Proxmark3 firmware (RRG / Iceman), GPL-3.0, built unmodified from:
  $repo/tree/$version
Platforms: $platforms
EOF

echo "== proxmark3 firmware $(cat "$dest/VERSION.txt")"
ls -lR "$dest"
file "$dest"/*/fullimage.elf
