# flocate

Search local files from the terminal. `flocate` indexes text in SQLite FTS5,
ranks matching passages with BM25, and opens results in your editor or PDF
viewer. It runs on demand, with no background service.

## Download for Linux

Choose a file from [GitHub Releases](https://github.com/ndelgado7368/flocate/releases).
Check your CPU with `uname -m`. Release packages target Linux with glibc.
There are currently no native macOS or Windows builds.

| CPU | Debian or Ubuntu package | Binary archive |
|---|---|---|
| Intel or AMD (`x86_64`) | `flocate-linux-amd64.deb` | `flocate-linux-amd64.tar.gz` |
| ARM (`aarch64`) | `flocate-linux-arm64.deb` | `flocate-linux-arm64.tar.gz` |

### Debian and Ubuntu

From the directory containing the downloaded package and matching
`.sha256` file, run the following commands. The package manager installs
the required runtime libraries, the manual and shell completions.

```sh
arch=$(dpkg --print-architecture)
sha256sum --check --ignore-missing "flocate-linux-$arch.sha256" &&
    sudo apt install "./flocate-linux-$arch.deb"
flocate --version
```

### Other glibc-based Linux distributions

Download the archive and matching checksum file. Replace `amd64` with
`arm64` on ARM. The executable needs glibc, SQLite 3.35+ with FTS5,
ncursesw 6 and tinfo 6. If your distribution has older libraries, build
from source.

```sh
arch=amd64
sha256sum --check --ignore-missing "flocate-linux-$arch.sha256" &&
    tar -xzf "flocate-linux-$arch.tar.gz" &&
    install -Dm755 "flocate-linux-$arch/flocate" "$HOME/.local/bin/flocate"
"$HOME/.local/bin/flocate" --version
```

Add `$HOME/.local/bin` to PATH if needed. Run `flocate --formats` to see
which optional document converters are installed.

## Build from source

On Debian or Ubuntu, install the build dependencies and clone the repository.

```sh
sudo apt update
sudo apt install git build-essential libsqlite3-dev pkg-config libncurses-dev
git clone https://github.com/ndelgado7368/flocate.git
cd flocate
make
./flocate --version
```

The core uses C11, POSIX file APIs, GNU Make and SQLite with FTS5.
Grouped results require SQLite 3.35 or newer. Without ncurses, searches
use a pager or plain text. To force a minimal build, use
`make clean && make CURSES_LIBS=`. Converters are only needed at indexing time.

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
Set `EDITOR` or configure `~/.config/flocate/config` using [config.example](config.example).

## Install from source and test

```sh
make test
make install PREFIX="$HOME/.local"
```

The tests use temporary databases. Python 3 enables the automation and
terminal tests. See the [converter list and setup](docs/usage.md#testing-every-format)
for `make test-all-formats`. Installation includes a man page and Bash and
Zsh completions. Use the same prefix for `make uninstall`.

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

## Documentation

- [Usage guide](docs/usage.md) covers indexing, filters, document formats and keyboard shortcuts.
- [AI and automation guide](docs/AI-USAGE.md) covers JSON, JSON Lines, pagination and chunk retrieval.
- [Manual page](docs/flocate.1) lists the command-line options.
- [Configuration example](config.example) includes editor, viewer and converter settings.
- [Release guide](docs/releases.md) covers local packaging and GitHub Releases.

## License

[MIT](LICENSE)
