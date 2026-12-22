# Portal 2 VR Complete. Copyright (C) 2026 EPOS05
# SPDX-License-Identifier: GPL-3.0-only
"""Small, careful file helpers (atomic writes, hashing, path safety)."""
from __future__ import annotations

import hashlib
import os
import tempfile
from pathlib import Path
from typing import Dict, Tuple, Union

PathLike = Union[str, "os.PathLike[str]"]


def atomic_write_bytes(path: PathLike, data: bytes) -> None:
    """Write via a temp file + os.replace so a crash never leaves a half-written file."""
    path = Path(path)
    path.parent.mkdir(parents=True, exist_ok=True)
    fd, tmp = tempfile.mkstemp(prefix=path.name + ".", suffix=".tmp", dir=str(path.parent))
    try:
        with os.fdopen(fd, "wb") as f:
            f.write(data)
            f.flush()
            os.fsync(f.fileno())
        os.replace(tmp, path)
    except BaseException:
        try:
            os.unlink(tmp)
        except OSError:
            pass
        raise


def atomic_write_text(path: PathLike, text: str, encoding: str = "utf-8") -> None:
    atomic_write_bytes(path, text.encode(encoding))


def is_within(child: PathLike, parent: PathLike) -> bool:
    """True if `child` is `parent` or lives below it (symlink/.. safe, case-insensitive on Windows)."""
    c = os.path.normcase(os.path.realpath(child))
    p = os.path.normcase(os.path.realpath(parent))
    try:
        return os.path.commonpath([c, p]) == p
    except ValueError:  # different drives
        return False


def safe_join(base: PathLike, rel: str) -> Path:
    """Join `rel` onto `base`, refusing anything that escapes `base` (zip-slip guard)."""
    target = Path(base) / rel
    if not is_within(target, base):
        raise ValueError(f"Unsafe path in archive: {rel!r}")
    return target


class HashCache:
    """sha256 of files, cached on (size, mtime) so status checks stay cheap."""

    def __init__(self) -> None:
        self._cache: Dict[str, Tuple[int, int, str]] = {}

    def sha256(self, path: PathLike) -> str:
        p = str(path)
        st = os.stat(p)
        hit = self._cache.get(p)
        if hit and hit[0] == st.st_size and hit[1] == st.st_mtime_ns:
            return hit[2]
        h = hashlib.sha256()
        with open(p, "rb") as f:
            for chunk in iter(lambda: f.read(1 << 20), b""):
                h.update(chunk)
        digest = h.hexdigest()
        self._cache[p] = (st.st_size, st.st_mtime_ns, digest)
        return digest


def sha256_file(path: PathLike) -> str:
    return HashCache().sha256(path)
