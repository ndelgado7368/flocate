"""Drive the terminal browser with a real PTY and a recording editor."""
import os
import pty
import select
import subprocess
import tempfile
import time
from pathlib import Path

program = str(Path("flocate").resolve())


def wait_for(marker):
    deadline = time.monotonic() + 5
    output = b""
    while marker not in output:
        remaining = deadline - time.monotonic()
        if remaining <= 0 or not select.select([terminal], [], [], remaining)[0]:
            raise AssertionError((marker, output[-300:]))
        output += os.read(terminal, 8192)


with tempfile.TemporaryDirectory() as directory:
    os.chdir(directory)
    os.environ.update(TERM="xterm", FLOCATE_DB="test.db", XDG_CONFIG_HOME=directory)
    Path("first.txt").write_text("target target target\n")
    Path("second file.txt").write_text("intro\ntarget other text\n")
    Path("record").write_text('#!/bin/sh\nprintf "%s %s\\n" "$1" "$2" >> opened\n')
    Path("record").chmod(0o700)
    subprocess.run([program, "-i", "first.txt", "second file.txt"], check=True)
    child, terminal = pty.fork()
    if not child:
        os.execl(program, program, "--editor", "./record", "-C", "1", "target")
    try:
        wait_for(b"Enter open")
        os.write(terminal, b"\x1b[B\r")
        wait_for(b"Enter open")
        os.write(terminal, b"\r")
        wait_for(b"Enter open")
        os.write(terminal, b"k\r")
        wait_for(b"Enter open")
        second = f"+2 {Path('second file.txt').resolve()}"
        first = f"+1 {Path('first.txt').resolve()}"
        assert Path("opened").read_text().splitlines() == [second, second, first]
        os.write(terminal, b"q")
        wait_for(b"\x1b[?1049l")
        _, status = os.waitpid(child, 0)
        child = None
    finally:
        os.close(terminal)
        if child:
            _, status = os.waitpid(child, 0)
    assert status == 0
print("Browser test passed")

with tempfile.TemporaryDirectory() as directory:
    os.chdir(directory)
    os.environ.update(TERM="xterm", FLOCATE_DB="test.db", XDG_CONFIG_HOME=directory)
    Path("example.txt").write_text("pointer\n" * 90)
    subprocess.run([program, "-i", "example.txt"], check=True)
    child, terminal = pty.fork()
    if not child:
        os.execl(program, program, "--group")
    try:
        wait_for(b"Type to search")
        os.write(terminal, b"poi")
        wait_for(b"3 chunks")
        os.write(terminal, b"\r")
        wait_for(b"Backspace groups")
        os.write(terminal, b"\x7f")
        wait_for(b"expand  Up")
        os.write(terminal, b"\x1b")
        wait_for(b"\x1b[?1049l")
        _, status = os.waitpid(child, 0)
        child = None
    finally:
        os.close(terminal)
        if child:
            _, status = os.waitpid(child, 0)
    assert status == 0
print("Live search and grouped browser tests passed")
