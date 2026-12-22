# Portal 2 VR Complete. Copyright (C) 2026 EPOS05
import io
import json
import zipfile

from p2vr.updater import download_and_stage, fetch_bundle, read_version


def test_bundle_versions_and_partial_apply(tmp_path):
    buf = io.BytesIO()
    with zipfile.ZipFile(buf, "w") as z:
        z.writestr("app/portal2_vr_complete.exe", b"exe")
        z.writestr("app/data/modfiles/bin/d3d9.dll", b"dll")
    assets = [{"name": "Portal2VRComplete.zip", "browser_download_url": "http://x/zip"}]
    pages = {"http://x/api": json.dumps([{"tag_name": "v0.3.0", "assets": assets},       # an old-style release is skipped
                                           {"tag_name": "launcher-v9.0.0-mod-v1.0.0", "assets": assets}]).encode(),
             "http://x/zip": buf.getvalue()}

    def opener(req, timeout):
        resp = io.BytesIO(pages[req.full_url])
        resp.headers = {}
        return resp

    mod, launcher = fetch_bundle(api_url="http://x/api", opener=opener)
    assert (mod.tag, launcher.tag) == ("v1.0.0", "launcher-v9.0.0")
    download_and_stage(mod, tmp_path, opener=opener, mod=False, launcher_to=tmp_path / "new")
    assert (tmp_path / "new" / "portal2_vr_complete.exe").is_file()
    assert not (tmp_path / "new" / "data").exists() and not (tmp_path / "modfiles").exists()
    final = download_and_stage(mod, tmp_path, opener=opener)
    assert read_version(final) == "v1.0.0"
