set -eu
program="$PWD/flocate"
directory=$(mktemp -d)
trap 'rm -rf "$directory"' EXIT
export FLOCATE_DB="$directory/test.db" XDG_CONFIG_HOME="$directory/config"
mkdir -p "$XDG_CONFIG_HOME/flocate"
if [ -n "${FLOCATE_TEST_CONFIG:-}" ]; then
    echo "Using explicit test config: $FLOCATE_TEST_CONFIG"
    cp "$FLOCATE_TEST_CONFIG" "$XDG_CONFIG_HOME/flocate/config"
fi
cp tests/fixtures/sample.* "$directory/"
cd "$directory"
"$program" --formats > formats

printf 'plainword\n' > sample.txt
printf '<p>visibleword</p><script>hiddenword</script>\n' > sample.html
cp sample.html sample.htm
printf '.TH SAMPLE 1\n.SH NAME\nmanualword\n' > sample.man
cp sample.man sample.1
printf 'Subject: ignoredheader\nContent-Type: text/plain\n\nmessageword\n' > sample.eml
printf 'From sender Sat Jan 01 00:00:00 2022\n' > sample.mbox
cat sample.eml >> sample.mbox

passed=0
failed=0
missing=0

check_format() {
    format=$1
    query=$2
    label=$format
    case "$format" in
        txt) label=text ;;
        man|1|1.gz) label=man, ;;
    esac
    tool=$(awk -v name="$label" '$1 == name {print $(NF-1)}' formats)
    if awk -v name="$label" '$1 == name && $NF == "Missing" {found=1} END {exit !found}' formats; then
        printf 'MISSING  %-7s %s\n' "$format" "$tool"
        missing=$((missing + 1))
        return
    fi

    file="sample.$format"
    if "$program" -ir "$file" > log 2>&1 &&
       "$program" -p "$query" > matches 2>>log &&
       grep -Fq "$PWD/$file:${3:-}" matches &&
       grep -Fiq "[$query]" matches; then
        printf 'PASS     %-7s %s\n' "$format" "$tool"
        passed=$((passed + 1))
    else
        printf 'FAIL     %-7s %s\n' "$format" "$tool"
        cat log >&2
        failed=$((failed + 1))
    fi
}

check_format txt plainword '1:'
check_format pdf secondword 'page 2:'
check_format html visibleword 'rendered line '
check_format htm visibleword 'rendered line '
for extension in docx odt epub doc rtf; do
    check_format "$extension" firstword
done
check_format pptx presentationword
check_format xlsx spreadsheetword
check_format eml messageword
check_format mbox messageword
check_format man manualword
check_format 1 manualword
for pair in gzip:gz xz:xz bzip2:bz2; do
    compressor=${pair%:*}
    extension=${pair#*:}
    if command -v "$compressor" >/dev/null; then
        "$compressor" -c sample.txt > "sample.$extension"
    fi
    check_format "$extension" plainword
done
if command -v gzip >/dev/null; then
    gzip -c sample.1 > sample.1.gz
    check_format 1.gz manualword
fi

printf '\n%d passed, %d failed, %d missing\n' "$passed" "$failed" "$missing"
test "$failed" -eq 0 && test "$missing" -eq 0
