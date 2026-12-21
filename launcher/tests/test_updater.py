# Portal 2 VR Launcher. Copyright (C) 2026 EPOS05
# SPDX-License-Identifier: GPL-3.0-only
import hashlib
import io
import json
import threading
import zipfile
from http.server import BaseHTTPRequestHandler, HTTPServer

import pytest

from p2vr.updater import (UpdateError, download_and_stage, fetch_latest_launcher_release, fetch_latest_release,
                          read_version)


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


def api_payload(server, zip_bytes, digest=True, prerelease=False, tag="v0.3.0"):
    return json.dumps([
        {"tag_name": "v9-draft", "draft": True, "assets": []},
        {"tag_name": "v0.4.0-preview", "prerelease": True, "html_url": "x", "published_at": "2026-01-01",
         "assets": [{"name": "pre.zip", "size": 1, "browser_download_url": server.url + "/pre.zip"}]},
        {"tag_name": tag, "prerelease": prerelease, "html_url": "https://example/r", "published_at": "2026-01-02",
         "assets": [{"name": "notes.txt", "browser_download_url": server.url + "/n"},
                    {"name": "mod.zip", "size": len(zip_bytes), "browser_download_url": server.url + "/mod.zip",
                     **({"digest": "sha256:" + hashlib.sha256(zip_bytes).hexdigest()} if digest else {})}]},
    ]).encode()


def test_release_selection_skips_drafts_and_optionally_prereleases(server):
    z = build_zip()
    server.routes["/api"] = (200, api_payload(server, z), {})
    rel = fetch_latest_release(True, api_url=server.url + "/api")
    assert rel.tag == "v0.4.0-preview" and rel.prerelease
    rel = fetch_latest_release(False, api_url=server.url + "/api")
    assert rel.tag == "v0.3.0" and rel.asset_name == "mod.zip" and rel.sha256


def test_launcher_and_mod_releases_are_told_apart_by_tag(server):
    asset = lambda n: [{"name": n, "size": 1, "browser_download_url": server.url + "/" + n}]
    server.routes["/api"] = (200, json.dumps([
        {"tag_name": "launcher-v4.1.0", "html_url": "https://example/l", "assets": asset("portal2_vr_launcher.zip")},
        {"tag_name": "v0.3.0", "html_url": "https://example/m", "assets": asset("mod.zip")},
        {"tag_name": "launcher-v4.0.0", "assets": asset("portal2_vr_launcher.zip")},
    ]).encode(), {})
    assert fetch_latest_release(True, api_url=server.url + "/api").tag == "v0.3.0"
    rel = fetch_latest_launcher_release(True, api_url=server.url + "/api")
    assert rel.tag == "launcher-v4.1.0" and rel.asset_name.endswith(".zip") and rel.page == "https://example/l"


def test_no_launcher_release_is_a_clean_error(server):
    server.routes["/api"] = (200, api_payload(server, build_zip()), {})
    with pytest.raises(UpdateError, match="launcher"):
        fetch_latest_launcher_release(True, api_url=server.url + "/api")


def test_rate_limit_message(server):
    server.routes["/api"] = (403, b"{}", {"X-RateLimit-Reset": "9999999999"})
    with pytest.raises(UpdateError, match="rate-limiting"):
        fetch_latest_release(api_url=server.url + "/api")


def test_unreachable_server_message():
    with pytest.raises(UpdateError, match="Could not reach GitHub"):
        fetch_latest_release(api_url="http://127.0.0.1:9/x", timeout=2)


@pytest.mark.parametrize("wrapper", ["", "portal2vr-v0.3.0/"])
def test_download_stage_and_swap(server, tmp_path, wrapper):
    z = build_zip(wrapper)
    server.routes["/api"] = (200, api_payload(server, z), {})
    server.routes["/mod.zip"] = (200, z, {})
    rel = fetch_latest_release(False, api_url=server.url + "/api")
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
    server.routes["/api"] = (200, api_payload(server, z), {})
    server.routes["/mod.zip"] = (200, z + b"tampered", {})
    rel = fetch_latest_release(False, api_url=server.url + "/api")
    dest = tmp_path / "dest"
    (dest / "modfiles").mkdir(parents=True)
    (dest / "modfiles" / "keep.txt").write_text("keep")
    with pytest.raises(UpdateError, match="integrity"):
        download_and_stage(rel, dest)
    assert (dest / "modfiles" / "keep.txt").read_text() == "keep"


def test_zip_slip_is_blocked(server, tmp_path):
    z = build_zip(extra={"../../evil.txt": "pwned"})
    server.routes["/api"] = (200, api_payload(server, z, digest=False), {})
    server.routes["/mod.zip"] = (200, z, {})
    rel = fetch_latest_release(False, api_url=server.url + "/api")
    dest = tmp_path / "dest"
    with pytest.raises(UpdateError, match="Unsafe path"):
        download_and_stage(rel, dest)
    assert not (tmp_path / "evil.txt").exists() and not (dest.parent / "evil.txt").exists()


def test_archive_without_mod_is_rejected_and_old_files_survive(server, tmp_path):
    z = build_zip(with_marker=False)
    server.routes["/api"] = (200, api_payload(server, z, digest=False), {})
    server.routes["/mod.zip"] = (200, z, {})
    rel = fetch_latest_release(False, api_url=server.url + "/api")
    dest = tmp_path / "dest"
    (dest / "modfiles").mkdir(parents=True)
    (dest / "modfiles" / "keep.txt").write_text("keep")
    with pytest.raises(UpdateError, match="does not look like"):
        download_and_stage(rel, dest)
    assert (dest / "modfiles" / "keep.txt").exists()
