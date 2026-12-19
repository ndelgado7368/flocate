set -eu

mkdir -p manuals
stage=$(mktemp -d manuals/.download.XXXXXX)
trap 'rm -rf "$stage"' EXIT

download() {
    curl -fsSL --retry 2 --connect-timeout 15 --max-time 180 -o "$2" "$1"
}

fetch() {
    case "$1" in
        *.pdf)
            download "$1" "$stage/source.pdf" || return 1
            pdftotext -nopgbrk -enc UTF-8 "$stage/source.pdf" "$stage/text" || return 1
            ;;
        *) download "$1" "$stage/text" || return 1 ;;
    esac
    LC_ALL=C grep -q '[[:alnum:]]' "$stage/text"
}

manual() {
    name=$1
    shift
    for url do
        echo "Downloading $name"
        if fetch "$url"; then
            mv "$stage/text" "$stage/$name.txt"
            return
        fi
        echo "Warning: no usable text from $url" >&2
    done
    echo "Skipping $name" >&2
}

manual c11 https://www.open-std.org/jtc1/sc22/wg14/www/docs/n1570.pdf
manual cpp17 https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2017/n4659.pdf
manual verilog https://pages.hmc.edu/harris/class/e155/04/verilog_ref.pdf
manual systemverilog https://courses.cs.washington.edu/courses/cse369/26au/verilog/Verilog_Ref_Sheet.pdf
manual vhdl https://ece.uah.edu/~gaede/cpe526/Reference/vhdl_quick_reference.pdf \
    https://www1.hs-bremerhaven.de/kmueller/VHDL/vhdlref.pdf

for chapter in lexical_analysis datamodel expressions simple_stmts compound_stmts
do
    manual "python-$chapter" "https://raw.githubusercontent.com/python/cpython/3.13/Doc/reference/$chapter.rst"
done

set --
for file in "$stage"/*.txt
do
    [ -f "$file" ] || continue
    destination="manuals/${file##*/}"
    mv "$file" "$destination"
    set -- "$@" "$destination"
done

if [ "$#" -eq 0 ]; then
    echo "No usable manuals. Index unchanged." >&2
    exit 1
fi

echo "./flocate -ir $*"
./flocate -ir "$@"
echo "Indexed $# files."
