#!/usr/bin/env bash
# SPDX-FileCopyrightText: 2026 XLab42
# SPDX-License-Identifier: MIT
#
# Builds the Proxmark3 (Iceman) client for the CardputerZero.
# Run inside an arm64 Debian trixie container (CI uses QEMU), e.g.:
#   docker run --rm --platform linux/arm64 -v "$PWD:/work" -w /work \
#     debian:trixie bash scripts/build-pm3-client.sh v4.23346 /work/out
#
# Output: <out>/pm3/bin/proxmark3, <out>/pm3/share/proxmark3/..., license and
# source notes, and <out>/pm3/DEPENDS (Debian packages the binary links to).
# The client finds its resources through ../share/proxmark3 next to the binary.
set -euo pipefail

version="${1:?usage: build-pm3-client.sh <iceman tag or commit> <out dir>}"
out="${2:?usage: build-pm3-client.sh <iceman tag or commit> <out dir>}"
repo="https://github.com/RfidResearchGroup/proxmark3"
# Leave out optional parts that would pull in big runtime libraries.
# Bluetooth stays on (libbluetooth3, already on the CardputerZero): the PM5's BLE link
# (-p ble:<address>) and the RDV4 Blue Shark (-p bt:<address>).
flags=(SKIPQT=1 SKIPPYTHON=1 SKIPGD=1)

export DEBIAN_FRONTEND=noninteractive
apt-get update
apt-get install -y --no-install-recommends \
  ca-certificates git build-essential pkg-config file binutils \
  libreadline-dev libbz2-dev liblz4-dev libssl-dev libbluetooth-dev

src="$(mktemp -d)/proxmark3"
# Release tag or commit id. Full history without file contents (small), so the
# client reports a proper version (e.g. v4.23346-1153-g85287c5ae) and any commit works.
git clone --filter=blob:none --no-checkout "$repo" "$src"
git -C "$src" checkout --quiet "$version"
make -C "$src" -j"$(nproc)" client "${flags[@]}"

dest="$out/pm3"
rm -rf "$dest"
mkdir -p "$dest/bin" "$dest/share/proxmark3"
install -m 0755 "$src/client/proxmark3" "$dest/bin/proxmark3"
strip "$dest/bin/proxmark3"  # debug symbols are not needed on the device
for dir in cmdscripts dictionaries luascripts lualibs resources; do
  if [ -d "$src/client/$dir" ]; then
    cp -r "$src/client/$dir" "$dest/share/proxmark3/"
  fi
done
cp "$src/LICENSE.txt" "$dest/LICENSE.txt" 2>/dev/null || cp "$src/LICENSE" "$dest/LICENSE.txt"
cat > "$dest/SOURCE.txt" <<EOF
Proxmark3 client (RRG / Iceman), GPL-3.0, built unmodified from:
  $repo/tree/$version
Build options: ${flags[*]}
EOF

# Debian packages behind each shared library the client needs (for the .deb Depends).
deps=()
needed="$(objdump -p "$dest/bin/proxmark3" | awk '/NEEDED/ {print $2}')"
echo "Linked libraries: $(echo $needed)"
for lib in $needed; do
  # dpkg -S needs a glob to match a file name in any directory.
  # Skip "diversion by ..." notes; keep the first owning package, without :arch.
  pkg="$(dpkg -S "*/$lib" 2>/dev/null | grep -v '^diversion by' | head -n1 | cut -d: -f1 | cut -d, -f1 || true)"
  case "$pkg" in
    ""|libc6|libgcc-s1|libstdc++6) ;;
    *) deps+=("$pkg") ;;
  esac
done
printf '%s\n' "${deps[@]}" | sort -u | paste -sd, - | sed 's/,/, /g' > "$dest/DEPENDS"

echo "== proxmark3 client $version"
file "$dest/bin/proxmark3"
echo "Depends: $(cat "$dest/DEPENDS")"
du -sh "$dest"
"$dest/bin/proxmark3" --version || true
# BLE (PM5) and Bluetooth (Blue Shark) need HAVE_BLUEZ; fail here rather than on the device.
# (--version without a Proxmark prints only the client line, so check the linked library.)
if ! grep -qw libbluetooth3 "$dest/DEPENDS"; then
  echo "::error::proxmark3 client was built without Bluetooth (libbluetooth-dev?)"
  exit 1
fi
