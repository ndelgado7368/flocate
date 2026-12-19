set -eu
program="$PWD/flocate"
directory=$(mktemp -d)
trap 'rm -rf "$directory"' EXIT
cd "$directory"
export FLOCATE_DB="$PWD/index.db" XDG_CONFIG_HOME="$PWD/settings"
mkdir -p settings/flocate
cat > settings/flocate/config <<'CONFIG'
[extractors]
docx = cat {file}
example = cat
unknown = flocate-no-such-converter {file}
CONFIG

"$program" --formats > formats
grep -Eq '^docx +cat +Available' formats
grep -Eq '^unknown .*Missing' formats
test ! -e "$FLOCATE_DB"

printf 'Table of Contents\nChapter 99    805\nanchorword\n' > 'file name.DOCX'
printf 'front\f\flastpage' > manual.example
printf 'notsearchable' > missing.unknown
"$program" -i 'file name.DOCX' manual.example missing.unknown 2>summary
grep -q 'Indexed: 2  Skipped: 1  Failed: 0' summary
grep -q 'flocate-no-such-converter' summary
"$program" anchorword | grep -Fq 'file name.DOCX:extracted line 3:'
"$program" lastpage | grep -Fq 'manual.example:page 3:'
test -z "$("$program" notsearchable)"
if "$program" -ir missing.unknown 2>/dev/null; then exit 1; fi
"$program" anchorword | grep -q 'extracted line 3'
printf 'firstline\nsecondline\fending' > 'file name.DOCX'
"$program" -i 'file name.DOCX'
"$program" firstline | grep -Fq 'page 1:'
"$program" ending | grep -Fq 'page 2:'
test -z "$("$program" 'secondline AND ending')"
"$program" --editor 'echo {page} {file}' --open 1 ending | grep -Fxq "2 $PWD/file name.DOCX"

for pair in gzip:gz xz:xz bzip2:bz2; do
    tool=${pair%:*}
    file="notes.txt.${pair#*:}"
    if command -v "$tool" >/dev/null; then
        printf 'alpha\ncompressedword\n' | "$tool" -c > "$file"
        "$program" -i "$file"
        "$program" compressedword | grep -Fq "$file:extracted line 2:"
    fi
done

if command -v man >/dev/null; then
    printf '.TH DEMO 1\n.SH NAME\nmanualword\n' > demo.1
    "$program" -i demo.1
    "$program" manualword | grep -Fq 'demo.1:extracted line'
    if command -v gzip >/dev/null; then
        gzip -c demo.1 > demo.1.gz
        "$program" -i demo.1.gz
        "$program" manualword | grep -Fq 'demo.1.gz:extracted line'
    fi
fi

if command -v python3 >/dev/null; then
    python3 - <<'PY'
from zipfile import ZipFile
with ZipFile('slides.pptx', 'w') as z:
    z.writestr('docProps/core.xml', '<title>metadataonly</title>')
    z.writestr('ppt/slides/slide1.xml', '<slide><p><t>slideone</t></p></slide>')
    z.writestr('ppt/slides/slide2.xml', '<slide><p><t>slidetwo</t></p></slide>')
with ZipFile('workbook.xlsx', 'w') as z:
    z.writestr('xl/sharedStrings.xml', '<sst><si><t>cellword</t></si></sst>')
    z.writestr('xl/worksheets/sheet1.xml', '<sheet><row><c t="s"><v>0</v></c></row></sheet>')
    z.writestr('xl/worksheets/sheet2.xml', '<sheet><row><c t="inlineStr"><is><t>inlineword</t></is></c></row></sheet>')
PY
    printf 'Subject: metadataonly\nContent-Type: text/plain\n\nmailword\n' > one.eml
    printf 'From author Sat Jan 01 00:00:00 2022\nSubject: metadataonly\nContent-Type: text/html\n\n<b>mailboxword</b>\n' > many.mbox
    "$program" -i one.eml many.mbox slides.pptx workbook.xlsx
    "$program" slidetwo | grep -Fq 'slides.pptx:extracted line 2:'
    "$program" cellword | grep -Fq 'workbook.xlsx:extracted line 1:'
    "$program" inlineword | grep -Fq 'workbook.xlsx:extracted line 2:'
    "$program" mailword | grep -Fq 'one.eml:extracted line 1:'
    "$program" mailboxword | grep -Fq 'many.mbox:extracted line'
    test -z "$("$program" metadataonly)"
fi
echo 'Format tests passed'
