# Using flocate

Examples with `./flocate` run from the project root. Use `flocate` after installation.

## Indexing and searching

Use `-i` to add files or refresh their contents by absolute, resolved path.
Use `-ir` to rebuild from just the files supplied. A read error or an empty
rebuild leaves the previous index intact. Use `-i` on an empty directory
to register it for future updates. Directories are scanned
recursively, including hidden entries. Symlinks encountered inside a
directory are skipped. An explicitly supplied symlink is resolved. Files containing a NUL
byte are skipped with a warning. This heuristic can miss some binaries
and skip UTF-16 text. Use UTF-8 text for best results.

The index stores copies of the text in `~/.flocate.db`. Set `FLOCATE_DB`
to use a different database file. Changes on disk require reindexing.

Search takes one SQLite FTS5 expression. Separate words match in any order
within a chunk. Double quotes inside the expression match an exact phrase.
Results show the path, a line or page number, and an excerpt,
ranked by BM25. A file can appear more than once.

Chunks end after 40 lines or at whitespace from 4 KiB onward, with a hard
limit of 8 KiB. Matches cannot span chunks, and very long words can split.

## Live search, filters and automation

```sh
./flocate                           # live prefix search in a terminal
./flocate --group pointer           # best hit per file and matching chunk count
./flocate -f '*.c'                  # glob against indexed base filenames
./flocate -e c,h --path src/ --exclude tests/ pointer
./flocate --modified 7d --size +1K pointer
./flocate --json -n 5 pointer
./flocate --jsonl --offset 5 -n 5 pointer
./flocate --csv pointer > matches.csv
```

In live search, type words to match prefixes, use arrows to select, Enter
to open, Ctrl-U to clear, Tab to toggle navigation keys, and Esc to quit.
Live search uses a single database. A command-line query uses full FTS5
syntax. In the single-database grouped browser, Enter expands a file
and Backspace returns to the group list. With several databases, Enter
opens the best hit for the selected file.

Path filters match case-sensitive substrings of absolute paths. Size and
modification filters check the current filesystem and omit inaccessible
paths. Intervals take s, m, h, d or w. Sizes take bytes or binary K, M or G.
Prefix a size with + or - for strictly larger or smaller files. Filters
also apply to `--files` and `-f`.

For a read-only AI integration, use the [JSON guide](AI-USAGE.md).
It describes the versioned response, pagination, error handling and how
to retrieve complete chunks without opening the source files.

## Installation

```sh
make
make install PREFIX="$HOME/.local"
flocate --version
man flocate
make uninstall PREFIX="$HOME/.local"
```

The default prefix is /usr/local. Installation includes the executable,
manual and Bash and Zsh completion files. Ensure the chosen bin and shell
completion directories are on your search paths. Use `DESTDIR` for staging.
Uninstall keeps user configuration and databases.

## Testing every format

Run `make test-all-formats` to exercise each default extractor with real
files. It uses a temporary database and an isolated config directory.
Each case rebuilds the index from one file and checks the path and a
known search term. The PDF case also checks page 2. A missing program
or failed case makes the target exit with an error after the summary.
The regular `make test` suite still works without optional converters.

On Debian, install the full set of converters with:

```sh
sudo apt install pandoc antiword unrtf poppler-utils lynx python3 man-db gzip bzip2 xz-utils
make test-all-formats
```

To test explicit overrides, run
`FLOCATE_TEST_CONFIG=/path/to/config make test-all-formats`.
The target uses the same samples and reports the configured executable
for each format. LibreOffice generated the binary samples in
`tests/fixtures/`. Running the tests does not require LibreOffice.

## Optional file converters

Run `./flocate --formats` to check which programs are on your PATH.
Converters are only needed at indexing time. This check finds executables
without running them or checking their versions.

| Input | Default program |
|---|---|
| Plain text and source code | Built in |
| PDF | pdftotext |
| HTML, HTM | lynx |
| DOCX, ODT, EPUB | pandoc |
| DOC | antiword |
| RTF | unrtf |
| PPTX, XLSX | python3 with the bundled document helper |
| EML, MBOX | python3 with the bundled document helper |
| Single compressed text files (.gz, .xz, .bz2) | gzip, xz, bzip2 |
| Unix manuals (.man, .1 through .9, including .3p and .1.gz) | man -l |

```sh
./flocate --formats
./flocate -i -e docx,odt,pdf,epub docs/
./flocate -i /usr/share/man/man1/ls.1.gz
./flocate -e docx pointer
```

**Locations come from the converted text.** If the converter emits form
feeds (`\f`), each one ends a page. Otherwise results show extracted line
numbers. Printed page labels, headings, tables of contents, slide numbers,
worksheet names and email headers never determine locations. A Word
document can therefore have line numbers even if it displays pages in Word.
Changing the converter can change line wrapping and pagination. Run `-i`
again after changing its settings.

The optional Python 3 helper is embedded by Make and uses the standard
library. It reads slide text, worksheet cell values and email bodies. It
does not evaluate formulas, extract email attachments or perform OCR.
General archive browsing is unsupported. Converter output is limited to
256 MiB per file and individual Office XML parts to 64 MiB.

Missing programs cause a warning and a skipped file. The summary goes to
standard error. An additive `-i` keeps prior entries for skipped files.
**A successful `-ir` keeps only the accepted files**, even when a program
is missing. A converter that runs and fails, a read error or an entirely
skipped batch rolls back the transaction.

### Custom converters

Add an `[extractors]` section at the end of `~/.config/flocate/config`
(or `$XDG_CONFIG_HOME/flocate/config`). Use one extension per line.
An entry can replace a built-in command or add a new extension.

```ini
[extractors]
docx = pandoc -f docx -t plain --wrap=none {file}
pdf = pdftotext -layout -enc UTF-8 {file} -
mytext = cat
```

Commands must write UTF-8 text to standard output. Arguments are split on
spaces and tabs before replacing `{file}` with the absolute path. Omitting
`{file}` sends the file to standard input instead. Commands run directly
without shell expansion. Use a wrapper executable for more complex commands.

## HTML files

Install Lynx (`lynx`) to index local `.html` and `.htm` files. Searching
the saved text works without Lynx. Refresh previously indexed HTML files
with `-i` to replace raw markup with rendered text.

```sh
./flocate -i -e html,htm docs/
./flocate -e html,htm -C 2 pointer
```

Lynx reads the local file through standard input. The index includes
visible link labels, headings, code and table text. Markup, scripts,
styles and the appended link list are excluded. Navigation text may
remain, and content generated by JavaScript is unavailable. A missing Lynx
executable skips HTML files.

Results and context refer to lines in the rendered text. `--open` opens
the original HTML file in your configured editor without an automatic
line jump. An explicit `{line}` placeholder receives 1 for HTML.

## PDF files

Install `pdftotext` (part of Poppler, packaged as `poppler-utils` on Debian
and Ubuntu) to index PDFs. Searching an existing index needs only SQLite.

```sh
./flocate -i "reference manual.pdf"
./flocate -i -e pdf,txt docs/
./flocate -e pdf -C 2 pointer
```

For a `.pdf` file, flocate extracts UTF-8 text into a temporary file.
Each form feed (`\f`) ends a page. Chunks never span pages. Long pages may
produce multiple results. Blank pages count toward the page number.
The index retains the original PDF path. With the default page breaks,
results show the physical page starting at 1, which may differ from printed
page labels.
Context stays on that page and uses line numbers from its extracted text.

There is no OCR. PDFs with no extractable text are skipped with a warning.
An extraction command failure rolls back the indexing batch. Ordinary
text files continue to use line numbers, including text exported earlier
by `make manuals`. Index the original PDFs for page-aware results.

To open a PDF result at the matching page with `--open N`, set
`pdf_viewer` in the same config file as the editor. For example:

```ini
pdf_viewer = evince --page-index={page} {file}
```

Use the page argument syntax of your viewer. A bare viewer command opens
the file without specifying a page. The text editor setting is independent.

## Choosing an index

Run these examples from a directory where flocate is on your PATH, or
substitute the path to the built executable.

```sh
flocate -g -i ~/Documents
flocate -d manuals -i manuals/
flocate -d ./notes.db -i notes/
flocate --list
flocate --status
```

- `-g` always selects the personal index at `~/.flocate.db`.
- `-d manuals` selects `~/.local/share/flocate/manuals.db`. Use
  `--list` for named databases. A selector containing a slash or ending
  in `.db` is treated as a file path.
- Without an explicit selector, `FLOCATE_DB` takes precedence over the
  nearest `.flocate.db` in the current directory or its parents. The
  configured `default_database` is next, then the personal index.
- `--init` creates a project database in the current directory, preserving
  any existing index there. It does not scan files. Run it in the project
  root, then run `-i`. Unset `FLOCATE_DB` to use project discovery.

```sh
cd ~/projects/mycpu
flocate --init
flocate -i -e c,h,sv,v,vhd .
flocate --status
flocate --files -e sv
flocate -e sv,v register
flocate --remove src/old.sv
```

`--status` shows the database path, indexed file count and chunk count.
`--remove` deletes indexed entries only. For a missing file, use its
absolute path from `--files`. Extension lists are case insensitive.
A filtered `-ir` still replaces the **whole** selected index.

## Incremental updates

```sh
./flocate -d project -i -e c,h src/
./flocate -d project -u
./flocate -d project --json -u
```

Each successful indexing batch remembers the input files, directories
and their extension filters. Use `-u` to walk these inputs, compare byte
sizes and nanosecond modification times, discover new files and reindex
changed files. No process runs in the background. Use `-i` to force a
refresh after changing converters, chunk settings or files whose size
and timestamp were preserved. A successfully rebuilt index (`-ir`)
replaces the remembered inputs.

An update removes confirmed deletions below scanned directories.
Unavailable top-level inputs retain their indexed entries. A failed
traversal or conversion rolls back the update. A file removed with
`--remove` can be discovered again in a remembered directory. For an
older index the first update refreshes known files individually. Run
`-i directory/` once to register a directory for discovery.

- `--check` runs SQLite and FTS5 integrity checks with write access.
- `--optimize` runs FTS5 and SQLite optimization.
- `--prune` removes missing entries, including paths below unavailable
  roots. Mount any offline volumes first.

See [`config.example`](../config.example) for search and indexing settings. Defaults are 20
results, snippet previews, 40 lines, an 8192-byte chunk ceiling and no
input file size limit. The maximum chunk size is configurable from 4
to 65536 bytes. Command-line settings take precedence.

## Searching and opening matches

```sh
flocate -d manuals -d ./notes.db -n 5 pointer
flocate -C 3 pointer
flocate --open 2 pointer
flocate --editor vim --open 2 pointer
```

Repeat `-d` to search multiple indexes in order. Each database has its own
BM25 statistics and result limit. Writes and `--open N` take one database.
`-C` shows lines from the indexed snapshot around the first match per chunk.
The current line is marked with `>`. The default snippet can focus on a
different occurrence in the same chunk.

Select a match with the arrow keys and press Enter. Closing a terminal
editor returns to the same selection. Use `--open N` for a direct jump.
Plain text jumps to the first matching line. PDFs use the PDF viewer.
Other converted formats open the original file without an automatic line
jump. A configured `{page}` placeholder can pass through a detected page. Keep the same database and extension
filters. Reindex after editing so line numbers stay current.

## Editor settings

Create `~/.config/flocate/config` or, if XDG_CONFIG_HOME is set to an
absolute directory, `$XDG_CONFIG_HOME/flocate/config`. See [`config.example`](../config.example).
Use one active editor setting, for example:

```ini
editor = code
```

Use `editor = vim`, `editor = vi` or another executable for a different
editor. The first active editor setting wins. A command-line `--editor`
overrides the config. With no setting, flocate checks `VISUAL` then
`EDITOR`. If neither is set, choose an editor before opening a result.

By default, flocate passes `+LINE FILE`, or `--goto FILE:LINE` for
`code` and `code-insiders`. Customize the arguments with placeholders:

```ini
editor = code --reuse-window --goto {file}:{line}
# For an editor without line navigation, use just the file
# editor = my-editor {file}
```

Arguments are split on spaces and tabs before substitution, so spaces
in result filenames are preserved. These commands do not use a shell.
Use a wrapper script for shell quoting or complex arguments.

## Sample manuals

Run `make manuals` with internet access, curl, and pdftotext (poppler-utils).
It downloads a fixed selection of C11 and C++17 drafts, Verilog,
SystemVerilog and VHDL quick references, and five Python 3.13 reference
chapters. See [`scripts/manuals.sh`](../scripts/manuals.sh) for the source URLs. Python text retains
reStructuredText markup.

This refreshes the generated text files in `manuals/` and **replaces the
active index** with just those files using `./flocate -ir`. Failed or empty downloads are skipped. Even a partial set replaces the
index. If all sources fail, the index stays unchanged.

To keep the sample index separate, use the same database for both commands.

```sh
FLOCATE_DB=manuals/sample.db make manuals
FLOCATE_DB=manuals/sample.db ./flocate "expression"
```

## Browsing results

```sh
./flocate --editor nvim pointer
./flocate -C 3 pointer
./flocate -n 50 pointer
./flocate -n 0 pointer
./flocate -p pointer
```

The browser shows up to 20 matches per database by default. A plus sign
after the count means more matches are available. Use `-n 0` for all matches.
The preview shows the selected path and excerpt, or surrounding lines
when using `-C`.

| Key | Action |
|---|---|
| Up / Down or k / j | Select the previous or next match |
| Enter | Open the selected match |
| Page Up / Page Down or b / Space | Move one screen |
| g / G | First or last result |
| / then n | Find text in paths and snippets, then find the next hit |
| h / l | Scroll the context preview with `-C` |
| q or Esc | Quit |

Make enables the browser when `pkg-config` finds `ncursesw`. On Debian
install `pkg-config` and `libncurses-dev` and rebuild with `make clean && make`.
Without ncurses the program falls back to `less` for scrolling. To build
that version explicitly, use `make clean && make CURSES_LIBS=`.

Use `-p` for plain output with full paths and bracketed matches.
Pipes and redirects select plain output automatically.
