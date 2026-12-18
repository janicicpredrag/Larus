#!/bin/sh
# Builds a Debian package of Larus from a compiled binary.
# Usage: packaging/debian/build-deb.sh <larus binary> <output folder>
# Run from the root of the repository, on Debian or Ubuntu (needs dpkg-dev).
# The version is the last tag plus the number of commits since, e.g. 1.0+git812.g9f7d2fc.
set -eu

binary=$1
out=$2
root=$(cd "$(dirname "$0")/../.." && pwd)

describe=$(git -C "$root" describe --tags --long 2>/dev/null || echo "v0-0-g$(git -C "$root" rev-parse --short HEAD)")
tag=$(echo "$describe" | sed -E 's/-[0-9]+-g[0-9a-f]+$//; s/^v//')
count=$(echo "$describe" | sed -E 's/.*-([0-9]+)-g[0-9a-f]+$/\1/')
sha=$(echo "$describe" | sed -E 's/.*-g([0-9a-f]+)$/\1/')
version="$tag+git$count.g$sha"
arch=$(dpkg --print-architecture)

work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
pkg=$work/larus

install -D -m 755 "$binary" "$pkg/usr/bin/larus"
strip "$pkg/usr/bin/larus"
install -d "$pkg/usr/share/doc/larus" "$pkg/usr/share/larus/examples"
install -m 644 "$root/README.md" "$pkg/usr/share/doc/larus/"
gzip -9n < "$root/CHANGELOG.md" > "$pkg/usr/share/doc/larus/changelog.gz"
chmod 644 "$pkg/usr/share/doc/larus/changelog.gz"
install -m 644 "$root"/continuous-integration/tests/*.p "$pkg/usr/share/larus/examples/"
cat > "$pkg/usr/share/doc/larus/copyright" <<COPYRIGHT
Format: https://www.debian.org/doc/packaging-manuals/copyright-format/1.0/
Upstream-Name: Larus
Source: https://github.com/janicicpredrag/Larus

Files: *
Copyright: Predrag Janičić, Julien Narboux and the Larus contributors
License: GPL-3
 On Debian systems, the full text of the GNU General Public License
 version 3 can be found in /usr/share/common-licenses/GPL-3.
COPYRIGHT

# the shared libraries the binary needs (libc6 ...), as dpkg-shlibdeps finds them
mkdir -p "$work/debian"
printf 'Source: larus\n\nPackage: larus\nArchitecture: any\n' > "$work/debian/control"
shlibs=$(cd "$work" && dpkg-shlibdeps -O "larus/usr/bin/larus" 2>/dev/null | sed -n 's/^shlibs:Depends=//p')

size=$(du -sk "$pkg/usr" | cut -f1)
install -d "$pkg/DEBIAN"
cat > "$pkg/DEBIAN/control" <<CONTROL
Package: larus
Version: $version
Architecture: $arch
Maintainer: Julien Narboux <narboux@irif.fr>
Installed-Size: $size
Depends: ${shlibs:+$shlibs, }z3
Suggests: rocq-prover | coq
Section: math
Priority: optional
Homepage: https://github.com/janicicpredrag/Larus
Description: prover for coherent logic
 Larus is an automated theorem prover for coherent logic, a fragment of
 first-order logic. Its engines are based on forward chaining or on
 encoding the search for a proof as a SAT or SMT problem (solved by z3).
 Proofs can be exported to Rocq, Isabelle, Mizar, LaTeX and HTML.
CONTROL

mkdir -p "$out"
dpkg-deb --build --root-owner-group "$pkg" "$out/larus_${version}_${arch}.deb"
