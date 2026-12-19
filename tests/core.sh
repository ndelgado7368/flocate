set -eu
directory=$(mktemp -d)
trap 'rm -rf "$directory"' EXIT
export FLOCATE_DB="$directory/index.db" XDG_CONFIG_HOME="$directory/settings"
first="$directory/first file"
second="$directory/second"
binary="$directory/binary"

printf 'apple apple apple\n' > "$first"
printf 'apple pear orange\n' > "$second"
awk 'BEGIN { for (i=0; i<40; i++) print "discard" }' > "$binary"
printf '\000' >> "$binary"

./flocate -i "$first" "$binary" 2>"$directory/log"
grep -q 'ignoring binary' "$directory/log"
test -z "$(./flocate discard)"
./flocate -i "$second"
./flocate apple > "$directory/results"
test "$(wc -l < "$directory/results")" -eq 2
head -n 1 "$directory/results" | grep -Fq "$first:1: [apple]"

awk 'BEGIN { for (i=0; i<40; i++) print "fruit" }' > "$first"
printf 'kiwi' >> "$first"
./flocate -i "$first" "$first"
test "$(./flocate kiwi)" = "$first:41: [kiwi]"
test "$(./flocate apple | wc -l)" -eq 1

if ./flocate -ir "$first" "$directory/missing" 2>/dev/null; then exit 1; fi
if ./flocate -ir "$binary" 2>/dev/null; then exit 1; fi
./flocate pear | grep -Fq '[pear]'
./flocate -ir "$first"
test -z "$(./flocate pear)"
./flocate kiwi | grep -Fq '[kiwi]'

awk 'BEGIN { for (i=0; i<1000; i++) print "pointer   example" }' > "$first"
./flocate -ir "$first"
test "$(./flocate pointer | wc -l)" -eq 20
test "$(./flocate -n 0 pointer | wc -l)" -eq 25
./flocate -p -n 3 pointer > "$directory/results"
test "$(grep -Fc '[pointer] example' "$directory/results")" -eq 3
if ./flocate -n -1 pointer 2>/dev/null; then exit 1; fi

unset FLOCATE_DB XDG_CONFIG_HOME VISUAL EDITOR
export HOME="$directory/home"
program="$PWD/flocate"
mkdir -p "$HOME/project/src/deeper"
cd "$HOME/project"
printf 'globalword\n' > "$HOME/personal.txt"
"$program" -g -i "$HOME/personal.txt"
"$program" --init > /dev/null
printf 'alpha\nprojectword\nomega\n' > "src/deeper/file name.C"
printf 'projectword\n' > src/header.h
printf 'unwanted\n' > src/readme.txt
ln -s .. src/deeper/loop
"$program" -e c,h -i . src
cd src/deeper
"$program" --status | grep -q 'Files: 2'
test "$("$program" --files -e .C)" = "$PWD/file name.C"
test -z "$("$program" globalword)"
"$program" -g globalword | grep -Fq '[globalword]'
"$program" -e c -C 1 projectword > "$directory/context"
grep -q 'alpha' "$directory/context"
grep -q 'omega' "$directory/context"
grep -Fq 'file name.C:2:' "$directory/context"
"$program" -d library -i ../readme.txt
"$program" --list | grep -qx library
"$program" -d ./other.db -i ../header.h
"$program" -d library -d ./other.db 'unwanted OR projectword' > "$directory/groups"
grep -Fq '[unwanted]' "$directory/groups"
grep -Fq '[projectword]' "$directory/groups"
test "$(grep -c '^Database:' "$directory/groups")" -eq 2
if "$program" -d library -d ./other.db -ir . 2>/dev/null; then exit 1; fi
cat > "$directory/editor" <<'EDITOR'
#!/bin/sh
printf '%s\n' "$1" "$2"
EDITOR
chmod +x "$directory/editor"
VISUAL="$directory/editor" "$program" -e c --open 1 projectword > "$directory/jump"
grep -qx '+2' "$directory/jump"
grep -Fxq "$PWD/file name.C" "$directory/jump"
mkdir -p "$HOME/.config/flocate" "$directory/bin"
export PATH="$directory/bin:$PATH"
for name in code vim vi custom; do
    ln -s "$directory/editor" "$directory/bin/$name"
done
config="$HOME/.config/flocate/config"
printf '# config sample\n editor = code\n' > "$config"
VISUAL=vim "$program" -e c --open 1 projectword > "$directory/jump"
grep -Fxq -- '--goto' "$directory/jump"
grep -Fxq "$PWD/file name.C:2" "$directory/jump"
for name in vim vi; do
    "$program" --editor "$name" -e c --open 1 projectword > "$directory/jump"
    grep -qx '+2' "$directory/jump"
    grep -Fxq "$PWD/file name.C" "$directory/jump"
done
export XDG_CONFIG_HOME="$directory/settings"
mkdir -p "$XDG_CONFIG_HOME/flocate"
echo 'editor=custom --line={line} {file}' > "$XDG_CONFIG_HOME/flocate/config"
"$program" -e c --open 1 projectword > "$directory/jump"
grep -Fxq -- '--line=2' "$directory/jump"
grep -Fxq "$PWD/file name.C" "$directory/jump"
rm "$XDG_CONFIG_HOME/flocate/config"
if "$program" -e c --open 1 projectword 2>"$directory/error"; then exit 1; fi
grep -q 'choose an editor' "$directory/error"
"$program" --remove ../header.h
test -f ../header.h
"$program" --status | grep -q 'Files: 1'
awk 'BEGIN {for (i=1;i<=39;i++) print "other"; print "before"; print "target"; print "after"}' > boundary.c
"$program" -i boundary.c
"$program" -C 1 target > "$directory/boundary"
grep -q before "$directory/boundary"
grep -q after "$directory/boundary"
rm boundary.c
"$program" --remove boundary.c
test -z "$("$program" target)"

pdf="$PWD/manual with spaces.PDF"
cat > "$directory/bin/pdftotext" <<'EXTRACT'
#!/bin/sh
test "$1" = -enc && test "$2" = UTF-8 && test "$4" = - || exit 2
cat "$3"
test -z "${FAIL_EXTRACT:-}"
EXTRACT
chmod +x "$directory/bin/pdftotext"
printf 'firstpage\n\f\f' > "$pdf"
awk 'BEGIN {for (i=1;i<=40;i++) print "sample"; print "lastword"}' >> "$pdf"
printf '\ffourthpage\f' >> "$pdf"
"$program" -i -e pdf .
"$program" -e pdf firstpage | grep -Fq "$pdf:page 1:"
"$program" -C 4 lastword > "$directory/page"
grep -Fq "$pdf:page 3:" "$directory/page"
grep -q sample "$directory/page"
if grep -Eq 'firstpage|fourthpage' "$directory/page"; then exit 1; fi
"$program" fourthpage | grep -Fq "$pdf:page 4:"
test -z "$("$program" 'lastword AND fourthpage')"
echo 'pdf_viewer = custom --page={page} {file}' > "$XDG_CONFIG_HOME/flocate/config"
"$program" --open 1 lastword > "$directory/jump"
grep -Fxq -- '--page=3' "$directory/jump"
grep -Fxq "$pdf" "$directory/jump"
printf 'replacement\f' > "$pdf"
if FAIL_EXTRACT=1 "$program" -ir "$pdf" 2>/dev/null; then exit 1; fi
"$program" lastword | grep -Fq 'page 3'
printf '\f\n\f' > "$pdf"
if "$program" -i "$pdf" 2>/dev/null; then exit 1; fi
"$program" lastword | grep -Fq 'page 3'
printf 'replacement' > "$pdf"
"$program" -i "$pdf"
"$program" replacement | grep -Fq 'extracted line 1'
test -z "$("$program" lastword)"
"$program" --remove "$pdf"
printf 'replacement\n' > plain.txt
"$program" -i plain.txt
"$program" replacement | grep -Fq 'plain.txt:1:'

html="$PWD/guide #1.HTML"
cat > "$html" <<'HTML'
<html><head><style>.stylenoise { color: red }</style></head>
<body><h1>Résumé</h1>
<p class="classnoise">Visibleword &amp; examples</p>
<pre>int *codeword;</pre>
<table><tr><td>tableword</td></tr></table>
<a href="https://example.org/urlnoise">linkword</a>
<script>scriptnoise()</script><!-- commentnoise -->
</body></html>
HTML
if command -v lynx >/dev/null; then
    printf '<p>shortsuffix</p>\n' > short.htm
    "$program" -i -e html,htm .
    "$program" -e html visibleword | grep -Fq "$html:rendered line "
    "$program" -e htm shortsuffix | grep -Fq 'short.htm:rendered line '
    for word in résumé codeword tableword linkword; do
        "$program" -e html "$word" | grep -Fq "$html"
    done
    test -z "$("$program" -e html 'stylenoise OR classnoise OR urlnoise OR scriptnoise OR commentnoise')"
    "$program" -C 2 visibleword | grep -Fq '[Visibleword] & examples'
    "$program" --open 1 --editor custom visibleword | grep -Fxq "$html"
fi
cat > "$directory/bin/lynx" <<'LYNX'
#!/bin/sh
cat >/dev/null
printf 'partialrender\n'
exit 1
LYNX
chmod +x "$directory/bin/lynx"
if "$program" -ir "$html" 2>/dev/null; then exit 1; fi
test -z "$("$program" partialrender)"
"$program" replacement | grep -Fq 'plain.txt:1:'
echo 'Tests passed'
