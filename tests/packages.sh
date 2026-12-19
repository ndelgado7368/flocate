#!/bin/sh
set -eu

arch=$(dpkg --print-architecture)
name="flocate-linux-$arch"
version=$(cat VERSION)
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
export HOME="$work" XDG_CONFIG_HOME="$work/config" FLOCATE_DB="$work/index.db"

(cd dist && sha256sum -c "$name.sha256")
test "$(dpkg-deb -f "dist/$name.deb" Version)" = "$version"
test "$(dpkg-deb -f "dist/$name.deb" Architecture)" = "$arch"
dpkg-deb -x "dist/$name.deb" "$work/deb"
tar -xzf "dist/$name.tar.gz" -C "$work"
cmp LICENSE "$work/deb/usr/share/doc/flocate/copyright"
cmp LICENSE "$work/$name/LICENSE"
test -s "$work/deb/usr/share/man/man1/flocate.1.gz"
test -s "$work/deb/usr/share/bash-completion/completions/flocate"
test -s "$work/deb/usr/share/zsh/site-functions/_flocate"

cd "$work"
printf 'Flocate packaging test\n' > sample.txt
for binary in "$work/deb/usr/bin/flocate" "$work/$name/flocate"; do
    test "$("$binary" --version)" = "flocate $version"
    "$binary" -ir sample.txt
    "$binary" -p packaging | grep -Fq 'sample.txt:1: Flocate [packaging] test'
    "$binary" --json --group packaging | grep -Fq '"matching_chunks":1'
done
echo "Package tests passed for $arch"
