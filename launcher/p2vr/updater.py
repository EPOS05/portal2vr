# Portal 2 VR Launcher. Copyright (C) 2026 EPOS05
# SPDX-License-Identifier: GPL-3.0-only
"""Fetch the latest Portal 2 VR mod release from GitHub and stage it safely.

Improvements over the old launcher:
* uses only the standard library (no `requests`),
* understands rate limits / HTTP errors and gives human-readable messages,
* can skip or include pre-releases,
* verifies GitHub's sha256 digest when the API provides one,
* extracts into a staging folder with a zip-slip guard and swaps it in atomically,
  so a failed download can never destroy the mod files you already have.
"""
from __future__ import annotations

import hashlib
import json
import logging
import os
import shutil
import threading
import time
import urllib.error
import urllib.request
import zipfile
from dataclasses import dataclass
from pathlib import Path
from typing import Callable, Optional

from . import GITHUB_RELEASES_API, __version__
from .fsutil import safe_join

log = logging.getLogger("p2vr.updater")

API_URL = GITHUB_RELEASES_API
LAUNCHER_TAG_PREFIX = "launcher-"   # launcher releases are tagged launcher-v4.0.0, mod releases v0.3.0
MARKER_FILE = "bin/d3d9.dll"          # a valid mod archive must contain this
VERSION_FILE = "version.json"

ProgressCb = Callable[[float, str], None]


class UpdateError(Exception):
    """Raised with a message that is safe to show to the user."""


class Cancelled(UpdateError):
    pass


@dataclass
class ReleaseInfo:
    tag: str
    name: str
    prerelease: bool
    published_at: str
    asset_name: str
    url: str
    size: int
    sha256: Optional[str]
    page: str


def _headers() -> dict:
    return {
        "User-Agent": f"Portal2VRLauncher/{__version__}",
        "Accept": "application/vnd.github+json",
        "X-GitHub-Api-Version": "2022-11-28",
    }


def _open(url: str, timeout: float, opener=urllib.request.urlopen):
    req = urllib.request.Request(url, headers=_headers())
    try:
        return opener(req, timeout=timeout)
    except urllib.error.HTTPError as exc:
        if exc.code in (403, 429):
            reset = exc.headers.get("X-RateLimit-Reset") if exc.headers else None
            when = ""
            if reset and reset.isdigit():
                mins = max(1, int((int(reset) - time.time()) / 60))
                when = f" Try again in about {mins} min."
            raise UpdateError("GitHub is rate-limiting requests from this connection." + when) from exc
        if exc.code == 404:
            raise UpdateError("Release not found on GitHub (HTTP 404).") from exc
        raise UpdateError(f"GitHub returned HTTP {exc.code}.") from exc
    except urllib.error.URLError as exc:
        raise UpdateError(f"Could not reach GitHub ({exc.reason}). Check your internet connection.") from exc
    except TimeoutError as exc:
        raise UpdateError("GitHub did not answer in time.") from exc


def _fetch_release(include_prereleases: bool, timeout: float, api_url: str, opener,
                   launcher: bool) -> ReleaseInfo:
    """Newest release of the mod (tag v0.3.0, a .zip asset) or of the launcher (tag launcher-v4.0.0, a .zip asset)."""
    suffix = ".zip"      # mod: the files to install; launcher: the zipped launcher folder (the tag tells them apart)
    with _open(api_url, timeout, opener) as resp:
        try:
            releases = json.loads(resp.read().decode("utf-8"))
        except ValueError as exc:
            raise UpdateError("GitHub sent an unreadable answer.") from exc
    if not isinstance(releases, list):
        raise UpdateError("Unexpected answer from GitHub.")
    for rel in releases:
        if rel.get("draft"):
            continue
        if rel.get("prerelease") and not include_prereleases:
            continue
        if str(rel.get("tag_name", "")).lower().startswith(LAUNCHER_TAG_PREFIX) != launcher:
            continue
        for asset in rel.get("assets", []):
            name = str(asset.get("name", ""))
            if name.lower().endswith(suffix) and asset.get("browser_download_url"):
                digest = str(asset.get("digest") or "")
                return ReleaseInfo(
                    tag=str(rel.get("tag_name", "unknown")),
                    name=str(rel.get("name") or rel.get("tag_name") or ""),
                    prerelease=bool(rel.get("prerelease")),
                    published_at=str(rel.get("published_at") or ""),
                    asset_name=name,
                    url=str(asset["browser_download_url"]),
                    size=int(asset.get("size") or 0),
                    sha256=digest.split(":", 1)[1] if digest.startswith("sha256:") else None,
                    page=str(rel.get("html_url") or ""),
                )
    raise UpdateError("No downloadable launcher release found on GitHub." if launcher
                      else "No downloadable mod release found on GitHub.")


def fetch_latest_release(include_prereleases: bool = True, timeout: float = 15,
                         api_url: str = API_URL, opener=urllib.request.urlopen) -> ReleaseInfo:
    return _fetch_release(include_prereleases, timeout, api_url, opener, launcher=False)


def fetch_latest_launcher_release(include_prereleases: bool = True, timeout: float = 15,
                                  api_url: str = API_URL, opener=urllib.request.urlopen) -> ReleaseInfo:
    return _fetch_release(include_prereleases, timeout, api_url, opener, launcher=True)


def read_version(mod_dir: Path) -> Optional[str]:
    try:
        return json.loads((Path(mod_dir) / VERSION_FILE).read_text(encoding="utf-8")).get("tag")
    except Exception:
        return None


def _find_mod_root(staging: Path) -> Optional[Path]:
    """The archive may have the files at top level or wrapped in one folder."""
    for depth_dir in [staging, *[p for p in staging.iterdir() if p.is_dir()]]:
        if (depth_dir / MARKER_FILE).is_file():
            return depth_dir
    return None


def download_and_stage(release: ReleaseInfo, dest_root: Path, progress: Optional[ProgressCb] = None,
                       cancel: Optional[threading.Event] = None, timeout: float = 30,
                       opener=urllib.request.urlopen) -> Path:
    """Download `release` and install it as <dest_root>/modfiles. Returns that folder."""
    dest_root = Path(dest_root)
    work = dest_root / "_download"
    if work.exists():
        shutil.rmtree(work, ignore_errors=True)
    work.mkdir(parents=True)
    report = progress or (lambda f, t: None)
    try:
        archive = work / "mod.zip"
        report(0.0, f"Downloading {release.asset_name}")
        sha = hashlib.sha256()
        with _open(release.url, timeout, opener) as resp, open(archive, "wb") as out:
            total = int(resp.headers.get("Content-Length") or release.size or 0)
            done, last = 0, 0.0
            while True:
                if cancel is not None and cancel.is_set():
                    raise Cancelled("Download cancelled.")
                chunk = resp.read(1 << 16)
                if not chunk:
                    break
                out.write(chunk)
                sha.update(chunk)
                done += len(chunk)
                now = time.monotonic()
                if total and now - last > 0.1:       # throttle UI updates
                    report(0.8 * done / total, f"Downloading {release.asset_name}")
                    last = now
        if release.sha256 and sha.hexdigest().lower() != release.sha256.lower():
            raise UpdateError("Downloaded file failed its integrity check (sha256 mismatch). Try again.")

        report(0.82, "Extracting")
        staging = work / "staging"
        staging.mkdir()
        try:
            with zipfile.ZipFile(archive) as zf:
                members = [m for m in zf.infolist() if not m.is_dir()]
                for i, m in enumerate(members, 1):
                    target = safe_join(staging, m.filename)
                    target.parent.mkdir(parents=True, exist_ok=True)
                    with zf.open(m) as src, open(target, "wb") as dst:
                        shutil.copyfileobj(src, dst)
                    if i % 5 == 0:
                        report(0.82 + 0.15 * i / len(members), "Extracting")
        except zipfile.BadZipFile as exc:
            raise UpdateError("The downloaded file is not a valid zip archive.") from exc
        except ValueError as exc:
            raise UpdateError(str(exc)) from exc

        root = _find_mod_root(staging)
        if root is None:
            raise UpdateError(f"The archive does not look like the Portal 2 VR mod ({MARKER_FILE} missing).")
        (root / VERSION_FILE).write_text(json.dumps({"tag": release.tag}), encoding="utf-8")

        # swap in: new -> modfiles, keeping the old one until the move succeeded
        final = dest_root / "modfiles"
        old = dest_root / "modfiles.old"
        if old.exists():
            shutil.rmtree(old, ignore_errors=True)
        if final.exists():
            os.replace(final, old)
        try:
            shutil.move(str(root), str(final))
        except Exception:
            if old.exists() and not final.exists():
                os.replace(old, final)
            raise
        shutil.rmtree(old, ignore_errors=True)
        report(1.0, f"Mod files {release.tag} ready")
        return final
    finally:
        shutil.rmtree(work, ignore_errors=True)
