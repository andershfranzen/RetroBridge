"""Private per-pair history and bounded documents on the redirected Transfer drive."""

import contextlib
import hashlib
import json
import os
import re
import secrets
import sqlite3
import stat
import time

MAX_BYTES = 65536
DIR = os.O_DIRECTORY | os.O_NOFOLLOW
NAME = re.compile(r"[A-Za-z0-9][A-Za-z0-9 _-]{0,62}")
RESERVED = re.compile(r"(?i)(?:aux|con|prn|nul|com[0-9]|lpt[0-9])")


def component(s):
    if not NAME.fullmatch(s) or s.endswith(" ") or RESERVED.fullmatch(s):
        raise ValueError("Invalid Windows name")
    return s


def document(s):
    parts = s.split("/")
    if not 1 <= len(parts) <= 3:
        raise ValueError("At most two subfolders")
    for item in parts[:-1]:
        component(item)
    stem, _, ext = parts[-1].rpartition(".")
    component(stem)
    if ext.lower() not in ("txt", "md", "csv", "json", "log"):
        raise ValueError("Use txt, md, csv, json or log")
    return parts


@contextlib.contextmanager
def history(root):
    path = root / "developer.sqlite"
    fd = os.open(path, os.O_CREAT | os.O_RDWR | os.O_NOFOLLOW | os.O_NONBLOCK, 0o600)
    try:
        if not stat.S_ISREG(os.fstat(fd).st_mode):
            raise ValueError("Invalid journal")
    finally:
        os.close(fd)
    with contextlib.closing(sqlite3.connect(path)) as db:
        db.execute(
            "CREATE TABLE IF NOT EXISTS events (id INTEGER PRIMARY KEY AUTOINCREMENT, stamp INTEGER, action TEXT, info TEXT, previous BLOB)"
        )
        db.execute("BEGIN IMMEDIATE")
        yield db
        db.commit()


def record(db, action, info, previous=None):
    idx = db.execute(
        "INSERT INTO events(stamp,action,info,previous) VALUES(?,?,?,?)",
        (int(time.time()), action, json.dumps(info), previous),
    ).lastrowid
    db.execute("DELETE FROM events WHERE id<=?", (idx - 500,))
    return idx


def recent(db, limit):
    return [
        dict(id=i, time=t, action=a, details=json.loads(d))
        for i, t, a, d in db.execute(
            "SELECT id,stamp,action,info FROM events ORDER BY id DESC LIMIT ?", (limit,)
        )
    ]


def event(db, idx):
    row = db.execute(
        "SELECT action,info,previous FROM events WHERE id=?", (idx,)
    ).fetchone()
    if not row:
        raise ValueError("Unknown or expired history entry")
    return row[0], json.loads(row[1]), row[2]


def check_case(fd, name):
    if any(n != name and n.casefold() == name.casefold() for n in os.listdir(fd)):
        raise ValueError("Use the original Windows spelling")


@contextlib.contextmanager
def folder(share, parts, create=False):
    with contextlib.ExitStack() as stack:
        fd = os.open(share, DIR)
        stack.callback(os.close, fd)
        for part in ["Developer", *parts]:
            check_case(fd, component(part))
            if create:
                with contextlib.suppress(FileExistsError):
                    os.mkdir(part, 0o700, dir_fd=fd)
            fd = os.open(part, DIR, dir_fd=fd)
            stack.callback(os.close, fd)
        yield fd


def read_bytes(fd, name):
    check_case(fd, name)
    try:
        src = os.open(name, os.O_RDONLY | os.O_NOFOLLOW | os.O_NONBLOCK, dir_fd=fd)
    except FileNotFoundError:
        return None
    with os.fdopen(src, "rb") as f:
        st = os.fstat(src)
        if not stat.S_ISREG(st.st_mode) or st.st_nlink != 1:
            raise ValueError("Only ordinary documents")
        b = f.read(MAX_BYTES + 1)
        if len(b) > MAX_BYTES or b"\0" in b:
            raise ValueError("Expected UTF-8 text up to 64 KiB")
        b.decode("utf8")
        return b


def revision(b):
    return hashlib.sha256(b).hexdigest() if b is not None else "new"


def files(db, share, action, path, text="", target="", expected="new"):
    if action == "list":
        parts = path.split("/") if path else []
        if len(parts) > 2:
            raise ValueError("At most two subfolders")
        entries = []
        try:
            with folder(share, parts) as fd:
                for n in sorted(os.listdir(fd)):
                    st = os.stat(n, dir_fd=fd, follow_symlinks=False)
                    try:
                        if stat.S_ISDIR(st.st_mode) and len(parts) < 2:
                            entries.append(component(n) + "/")
                        elif stat.S_ISREG(st.st_mode) and st.st_nlink == 1:
                            document(n)
                            entries.append(n)
                    except ValueError:
                        continue
                    if len(entries) > 500:
                        raise ValueError("Folder exceeds 500 entries")
        except FileNotFoundError:
            if path:
                raise
        return dict(entries=entries)
    *parents, name = document(path)
    with folder(share, parents, action == "write") as fd:
        before = read_bytes(fd, name)
        if before is None and action != "write":
            raise FileNotFoundError(path)
        if action == "read":
            return dict(text=before.decode(), revision=revision(before))
        if expected != revision(before):
            raise ValueError("Document changed. Read the current revision first.")
        if action == "move":
            *dest, leaf = document(target)
            with folder(share, dest, True) as other:
                check_case(other, leaf)
                os.link(
                    name, leaf, src_dir_fd=fd, dst_dir_fd=other, follow_symlinks=False
                )
                try:
                    os.unlink(name, dir_fd=fd)
                except OSError:
                    os.unlink(leaf, dir_fd=other)
                    raise
            info = dict(path=path, target=target, revision=expected)
            return dict(id=record(db, "move", info), **info)
        if action != "write":
            raise ValueError("Unsupported document action")
        data = text.encode()
        if len(data) > MAX_BYTES or b"\0" in data:
            raise ValueError("Expected UTF-8 text up to 64 KiB")
        temp = ".rb-" + secrets.token_hex(16)
        tmp = os.open(temp, os.O_WRONLY | os.O_CREAT | os.O_EXCL, 0o600, dir_fd=fd)
        try:
            with os.fdopen(tmp, "wb") as stream:
                stream.write(data)
                stream.flush()
                os.fsync(stream)
            if before is None:
                os.link(temp, name, src_dir_fd=fd, dst_dir_fd=fd)
            else:
                if before != read_bytes(fd, name):
                    raise ValueError("Concurrent edit")
                os.replace(temp, name, src_dir_fd=fd, dst_dir_fd=fd)
        finally:
            with contextlib.suppress(FileNotFoundError):
                os.unlink(temp, dir_fd=fd)
        info = dict(path=path, revision=revision(data), created=before is None)
        return dict(id=record(db, "write", info, before), **info)


def undo_file(db, share, idx):
    action, info, before = event(db, idx)
    if action == "move":
        return files(
            db,
            share,
            "move",
            info["target"],
            target=info["path"],
            expected=info["revision"],
        )
    if action == "write" and before is not None:
        return files(
            db, share, "write", info["path"], before.decode(), expected=info["revision"]
        )
    raise ValueError(
        "Only overwrites and moves can be undone. New documents are preserved."
    )
