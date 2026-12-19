"""Check the public machine-readable interface in a disposable workspace."""
import csv
import io
import json
import os
from pathlib import Path
import sqlite3
import subprocess
import tempfile

program = str(Path("flocate").resolve())
version = Path("VERSION").read_text().strip()


def run(*args, code=0):
    result = subprocess.run([program, *map(str, args)], capture_output=True)
    assert result.returncode == code, (args, result.stderr, result.stdout)
    return result.stdout.decode("utf-8")


def request(*args, code=0):
    response = json.loads(run("--json", *args, code=code))
    assert response["schema_version"] == 1
    assert bool(response["error"]) == bool(code), response
    assert response["returned"] == len(response["results"])
    return response


def rows(*args):
    return request(*args)["results"]


with tempfile.TemporaryDirectory() as temp:
    os.chdir(temp)
    home = Path(temp)
    db = home / "index.db"
    os.environ.update(FLOCATE_DB=str(db), HOME=temp, XDG_CONFIG_HOME=temp)
    assert rows("--version")[0]["version"] == version
    assert "--json" in rows("--help")[0]["text"]
    empty = Path("empty")
    empty.mkdir()
    rows("-i", empty)
    (empty / "new.txt").write_text("lateaddition")
    assert rows("-u")[0]["added"] == 1
    assert rows("lateaddition")
    rows("--remove", empty / "new.txt")
    (empty / "new.txt").unlink()
    root = Path("docs")
    root.mkdir()
    path = root / 'odd "file", ü.txt'
    text = 'a\nneedle "quoted", tab\t\\path\nΩ\n'
    path.write_text(text)
    (root / "ignore.log").write_text("needle")
    assert rows("-i", "-e", "txt", root)[0]["added"] == 1
    response = request("-C", 1, "needle")
    assert response["database"] == str(db) and not response["has_more"]
    hit = response["results"][0]
    assert hit["line"] == 2 and hit["context"] == text and hit["page"] is None, hit
    assert hit["path"] == str(path.resolve()) and isinstance(hit["score"], float)
    assert rows("--chunk", hit["chunk_id"])[0]["text"] == text
    assert rows("-u")[0]["unchanged"] == 1
    assert rows("needle")[0]["chunk_id"] == hit["chunk_id"]
    assert rows("-f", "*.txt")[0]["path"] == hit["path"]
    assert not rows("--exclude", "docs/", "needle")
    assert rows("--size", "+1", "--modified", "1d", "--path", "docs/", "needle")
    assert not rows("--size", "+1M", "needle")
    assert not rows("absent")
    request('"', code=1)
    request("--chunk", 99999, code=1)
    request("-n", "-1", "needle", code=2)
    request("-d", "./absent.db", "needle", code=1)
    assert not Path("absent.db").exists()
    assert json.loads(run("--jsonl", "needle"))["path"] == hit["path"]
    assert json.loads(run("--jsonl", '"', code=1))["type"] == "error"
    exported = list(csv.DictReader(io.StringIO(run("--csv", "needle"))))
    assert exported[0]["path"] == hit["path"] and exported[0]["snippet"] == hit["snippet"]

    path.write_text("needle again\n" * 90)
    second = root / "second.txt"
    second.write_text("needle")
    summary = rows("-u")[0]
    assert (summary["added"], summary["modified"]) == (1, 1), summary
    request("--chunk", hit["chunk_id"], code=1)
    assert rows("--status")[0]["files"] == 2
    groups = rows("--group", "needle")
    assert sorted(x["matching_chunks"] for x in groups) == [1, 3]
    page = request("-n", 2, "needle")
    last = request("--offset", 2, "-n", 2, "needle")
    assert page["has_more"] and not last["has_more"]
    assert page["results"] + last["results"] == rows("-n", 0, "needle")
    assert rows("--check")[0]["status"] == "ok"
    rows("--optimize")
    assert len(rows("--files")) == 2
    second.unlink()
    assert rows("-u")[0]["removed"] == 1
    root.rename("absent")
    assert rows("-u")[0]["removed"] == 0
    assert rows("needle")
    assert rows("--prune")[0]["removed"] == 1
    Path("absent").rename(root)
    assert rows("-u")[0]["added"] == 1
    rows("-d", "named", "-i", path)
    multi = rows("-d", db, "-d", "named", "-n", 1, "needle")
    assert len({x["database"] for x in multi}) == 2
    assert rows("--list")[0]["name"] == "named"
    assert rows("--formats")[0]["format"] == "text"
    bad = Path("invalid.txt")
    bad.write_bytes(b"broken \xff and newline\x1b\n")
    rows("-i", bad)
    assert "\ufffd" in rows("broken")[0]["snippet"]
    assert rows("--remove", bad)[0]["removed"] == 1
    config = home / "flocate" / "config"
    config.parent.mkdir()
    config.write_text("[search]\nmax_results=1\ncontext=0\ndefault_database=named\n"
                      "[index]\nchunk_lines=2\nchunk_size=1K\nmax_file_size=8K\n")
    rows("-ir", path)
    assert rows("--status")[0]["chunks"] == 45
    assert len(rows("needle")) == 1 and rows("needle")[0]["context"]
    del os.environ["FLOCATE_DB"]
    assert rows("--status")[0]["database"].endswith("/named.db")

    legacy = home / "legacy.db"
    with sqlite3.connect(legacy) as connection:
        connection.execute("CREATE VIRTUAL TABLE chunks USING fts5(path UNINDEXED,first_line UNINDEXED,body)")
        connection.execute("INSERT INTO chunks VALUES(?,1,'oldword')", (str(path.resolve()),))
    assert rows("-d", legacy, "oldword")
    rows("-d", legacy, "-u")
    assert rows("-d", legacy, "needle")

print("Automation and incremental update tests passed")
