#!/bin/sh
set -eu

version=$(cat VERSION)
arch=$(dpkg --print-architecture)
name="flocate-linux-$arch"
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
export XDG_CONFIG_HOME="$work/config"
if [ "$(./flocate --version)" != "flocate $version" ]; then
    echo "Rebuild flocate before packaging version $version" >&2
    exit 1
fi

mkdir -p dist "$work/debian/flocate" "$work/$name"
package="$work/debian/flocate"
make install PREFIX=/usr DESTDIR="$package"
strip --strip-unneeded "$package/usr/bin/flocate"
install -Dm644 LICENSE "$package/usr/share/doc/flocate/copyright"
install -Dm644 config.example "$package/usr/share/doc/flocate/examples/config"
install -m644 README.md docs/*.md "$package/usr/share/doc/flocate/"
gzip -n -9 "$package/usr/share/man/man1/flocate.1"

mkdir "$package/DEBIAN"
# Derive the libc, SQLite and optional ncurses requirements from the binary.
printf 'Source: flocate\n\nPackage: flocate\nArchitecture: any\n' > "$work/debian/control"
deps=$(cd "$work" && dpkg-shlibdeps -O -edebian/flocate/usr/bin/flocate)
deps=${deps#shlibs:Depends=}
deps=$(printf '%s' "$deps" | sed 's/libsqlite3-0 (>= 3.24.0)/libsqlite3-0 (>= 3.35.0)/')
cat > "$package/DEBIAN/control" <<CONTROL
Package: flocate
Version: $version
Section: utils
Priority: optional
Architecture: $arch
Maintainer: ndelgado7368 <ndelgado7368@users.noreply.github.com>
Homepage: https://github.com/ndelgado7368/flocate
Depends: $deps
Suggests: python3, poppler-utils, lynx, pandoc, antiword, unrtf, man-db
Description: Search local documents and source code using SQLite FTS5
 Index local files, rank passages with BM25 and browse results in a terminal.
CONTROL
dpkg-deb --root-owner-group --build "$package" "dist/$name.deb"

cp "$package/usr/bin/flocate" LICENSE README.md config.example "$work/$name/"
mkdir "$work/$name/docs" "$work/$name/completions"
cp docs/*.md docs/flocate.1 "$work/$name/docs/"
cp completions/flocate.bash completions/_flocate "$work/$name/completions/"
tar -czf "dist/$name.tar.gz" -C "$work" "$name"
(cd dist && sha256sum "$name.deb" "$name.tar.gz" > "$name.sha256")
