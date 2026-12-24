# Portal 2 VR Complete. Copyright (C) 2026 EPOS05
# SPDX-License-Identifier: GPL-3.0-only
import hashlib
import io
import json
import threading
import zipfile
from http.server import BaseHTTPRequestHandler, HTTPServer

import pytest

from p2vr.updater import ReleaseInfo, UpdateError, download_and_stage, fetch_bundle, read_version


def build_zip(wrapper="", extra=None, with_marker=True):
    buf = io.BytesIO()
    with zipfile.ZipFile(buf, "w") as z:
        if with_marker:
            z.writestr(f"{wrapper}bin/d3d9.dll", b"new-dll")
        z.writestr(f"{wrapper}VR/config.txt", "TurnSpeed=0.15\n")
        for name, data in (extra or {}).items():
            z.writestr(name, data)
    return buf.getvalue()


class Server:
    def __init__(self, routes):
        outer = self

        class H(BaseHTTPRequestHandler):
            def do_GET(self):
                status, body, headers = outer.routes.get(self.path, (404, b"", {}))
                self.send_response(status)
                for k, v in headers.items():
                    self.send_header(k, v)
                self.send_header("Content-Length", str(len(body)))
                self.end_headers()
                self.wfile.write(body)

            def log_message(self, *a):
                pass

        self.routes = routes
        self.httpd = HTTPServer(("127.0.0.1", 0), H)
        self.url = f"http://127.0.0.1:{self.httpd.server_port}"
        threading.Thread(target=self.httpd.serve_forever, daemon=True).start()

    def close(self):
        self.httpd.shutdown()


@pytest.fixture
def server():
    s = Server({})
    yield s
    s.close()


def release(server, zip_bytes, digest=True):
    """A release whose zip is served at /mod.zip."""
    server.routes["/mod.zip"] = (200, zip_bytes, {})
    return ReleaseInfo("v0.3.0", "v0.3.0", False, "2026-01-02", "mod.zip", server.url + "/mod.zip", len(zip_bytes),
                       hashlib.sha256(zip_bytes).hexdigest() if digest else None, "https://example/r")


def test_rate_limit_message(server):
    server.routes["/api"] = (403, b"{}", {"X-RateLimit-Reset": "9999999999"})
    with pytest.raises(UpdateError, match="rate-limiting"):
        fetch_bundle(api_url=server.url + "/api")


def test_unreachable_server_message():
    with pytest.raises(UpdateError, match="Could not reach GitHub"):
        fetch_bundle(api_url="http://127.0.0.1:9/x", timeout=2)


@pytest.mark.parametrize("wrapper", ["", "portal2vr-v0.3.0/"])
def test_download_stage_and_swap(server, tmp_path, wrapper):
    z = build_zip(wrapper)
    rel = release(server, z)
    dest = tmp_path / "dest"
    (dest / "modfiles").mkdir(parents=True)
    (dest / "modfiles" / "old.txt").write_text("old")
    seen = []
    out = download_and_stage(rel, dest, lambda f, t: seen.append(f))
    assert out == dest / "modfiles"
    assert (out / "bin" / "d3d9.dll").read_bytes() == b"new-dll"
    assert not (out / "old.txt").exists()
    assert read_version(out) == "v0.3.0"
    assert seen[-1] == 1.0 and seen == sorted(seen)
    assert not (dest / "_download").exists() and not (dest / "modfiles.old").exists()


def test_bad_digest_keeps_existing_files(server, tmp_path):
    z = build_zip()
    rel = release(server, z)
    server.routes["/mod.zip"] = (200, z + b"tampered", {})
    dest = tmp_path / "dest"
    (dest / "modfiles").mkdir(parents=True)
    (dest / "modfiles" / "keep.txt").write_text("keep")
    with pytest.raises(UpdateError, match="integrity"):
        download_and_stage(rel, dest)
    assert (dest / "modfiles" / "keep.txt").read_text() == "keep"


def test_zip_slip_is_blocked(server, tmp_path):
    z = build_zip(extra={"../../evil.txt": "pwned"})
    rel = release(server, z, digest=False)
    dest = tmp_path / "dest"
    with pytest.raises(UpdateError, match="Unsafe path"):
        download_and_stage(rel, dest)
    assert not (tmp_path / "evil.txt").exists() and not (dest.parent / "evil.txt").exists()


def test_archive_without_mod_is_rejected_and_old_files_survive(server, tmp_path):
    z = build_zip(with_marker=False)
    rel = release(server, z, digest=False)
    dest = tmp_path / "dest"
    (dest / "modfiles").mkdir(parents=True)
    (dest / "modfiles" / "keep.txt").write_text("keep")
    with pytest.raises(UpdateError, match="does not look like"):
        download_and_stage(rel, dest)
    assert (dest / "modfiles" / "keep.txt").exists()
