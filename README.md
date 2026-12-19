# flocate

Search local files from the terminal. `flocate` indexes text in SQLite FTS5,
ranks matching passages with BM25, and opens results in your editor or PDF
viewer. It runs on demand, with no background service.

## Build

On Debian or Ubuntu, install the build tools, SQLite and optional terminal UI.

```sh
sudo apt install build-essential libsqlite3-dev pkg-config libncurses-dev
make
```

The core requires a C11 compiler, POSIX file APIs, GNU Make and SQLite
with FTS5. Use SQLite 3.35 or newer for grouped results. Without ncurses,
search uses a pager or plain text. External converters are optional.
Run `./flocate --formats` to check availability.

## Try it on the source code

These commands create a separate index in the current directory.

```sh
./flocate -d ./demo.db -i -e c,h src/
./flocate -d ./demo.db 'sqlite3'
./flocate -d ./demo.db --group 'database'
./flocate -d ./demo.db --json -n 3 'chunk'
```

Use the arrow keys to select a match, Enter to open it and **q** to exit.
To search as you type, run `./flocate -d ./demo.db` and press Esc to exit.
Set `EDITOR` or choose an editor in [config.example](config.example).

## Everyday use

```sh
flocate --init                 # Create a project index here
flocate -i src/ docs/          # Index directories recursively
flocate -u                     # Refresh changed files and discover new ones
flocate -C 3 'pointer'         # Show surrounding lines
flocate -f '*.h'               # Find indexed filenames
flocate --status               # Show the active database and counts
```

Without an explicit selection, flocate looks for a project index in the
current directory and its parents. The personal index is `~/.flocate.db`.
Use `-g` for that index or `-d NAME` for a named one.

**`-ir` replaces the entire selected index.** Use `-i` to add files.
Indexes store copies of document text. Keep them out of version control.

## Test and install

```sh
make test
make test-all-formats          # Requires all optional converters
make install PREFIX="$HOME/.local"
```

The tests use temporary databases. Python 3 enables the automation and
terminal tests. See the [converter list and setup](docs/usage.md#testing-every-format)
for the full format suite. Installation includes a man page and Bash and
Zsh completions. Use the same prefix for `make uninstall`.

## Documentation

- [Usage guide](docs/usage.md) covers indexing, filters, document formats and keyboard shortcuts.
- [AI and automation guide](docs/AI-USAGE.md) covers JSON, JSON Lines, pagination and chunk retrieval.
- [Manual page](docs/flocate.1) lists the command-line options.
- [Configuration example](config.example) includes editor, viewer and converter settings.
