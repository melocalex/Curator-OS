"""Security and regression tests for R36HD Studio HTTP server (server.py)."""
from __future__ import annotations

import json
import sys
import threading
import urllib.error
import urllib.parse
import urllib.request
from http.server import ThreadingHTTPServer
from pathlib import Path

import pytest

REPO_ROOT = Path(__file__).resolve().parent.parent
if str(REPO_ROOT) not in sys.path:
    sys.path.insert(0, str(REPO_ROOT))

from studio import server  # noqa: E402


class FakeBridge:
    def __init__(self) -> None:
        self.calls: list[str] = []

    def exec_cmd(self, cmd: str) -> dict:
        self.calls.append(cmd)
        return {"ok": True, "rc": 0, "output": "mock-ok"}


@pytest.fixture
def srv(monkeypatch):
    fake = FakeBridge()
    monkeypatch.setattr(server, "USB_BRIDGE", fake)
    httpd = ThreadingHTTPServer(("127.0.0.1", 0), server.StudioHandler)
    t = threading.Thread(target=httpd.serve_forever, daemon=True)
    t.start()
    try:
        yield f"http://127.0.0.1:{httpd.server_address[1]}", fake
    finally:
        httpd.shutdown()
        httpd.server_close()


def _req(url: str, data: bytes | None = None, headers: dict | None = None, method: str | None = None):
    req = urllib.request.Request(url, data=data, headers=headers or {}, method=method)
    try:
        with urllib.request.urlopen(req) as resp:
            return resp.status, resp.read()
    except urllib.error.HTTPError as exc:
        return exc.code, exc.read()


# --- Bug 1: CSRF & DNS rebinding on POST endpoints ---

def test_exec_rejects_text_plain(srv):
    base, fake = srv
    st, _ = _req(
        base + "/api/device/exec",
        b'{"cmd":"id"}',
        {"Content-Type": "text/plain"},
        "POST",
    )
    assert st == 403
    assert fake.calls == []


def test_exec_rejects_missing_content_type(srv):
    base, fake = srv
    st, _ = _req(base + "/api/device/exec", b'{"cmd":"id"}', {}, "POST")
    assert st == 403
    assert fake.calls == []


def test_exec_rejects_foreign_origin(srv):
    base, fake = srv
    st, _ = _req(
        base + "/api/device/exec",
        b'{"cmd":"id"}',
        {"Content-Type": "application/json", "Origin": "https://evil.example"},
        "POST",
    )
    assert st == 403
    assert fake.calls == []


def test_exec_rejects_cross_site_fetch_metadata(srv):
    base, fake = srv
    st, _ = _req(
        base + "/api/device/exec",
        b'{"cmd":"id"}',
        {"Content-Type": "application/json", "Sec-Fetch-Site": "cross-site"},
        "POST",
    )
    assert st == 403
    assert fake.calls == []


def test_exec_allows_valid_same_origin_json(srv):
    base, fake = srv
    st, body = _req(
        base + "/api/device/exec",
        b'{"cmd":"uname -a"}',
        {"Content-Type": "application/json", "Origin": base},
        "POST",
    )
    assert st == 200
    assert json.loads(body)["ok"] is True
    assert fake.calls == ["uname -a"]


# --- Bug 2: Path traversal on /api/rom, /api/bios, /api/cover ---

def test_rom_traversal_blocked(srv, tmp_path):
    base, _ = srv
    secret = tmp_path / "secret.txt"
    secret.write_text("TOP_SECRET_DATA", encoding="utf-8")
    evil = "/Volumes/.." + str(secret)
    st, body = _req(base + "/api/rom?path=" + urllib.parse.quote(evil))
    assert st in (403, 404)
    assert b"TOP_SECRET_DATA" not in body


def test_rom_head_traversal_blocked(srv, tmp_path):
    base, _ = srv
    secret = tmp_path / "secret.txt"
    secret.write_text("TOP_SECRET_DATA", encoding="utf-8")
    evil = "/Volumes/.." + str(secret)
    st, _ = _req(base + "/api/rom?path=" + urllib.parse.quote(evil), method="HEAD")
    assert st in (403, 404)


def test_bios_untrusted_root_blocked(srv, tmp_path):
    base, _ = srv
    bios_dir = tmp_path / "cubegm" / "bios"
    bios_dir.mkdir(parents=True)
    f = bios_dir / "secret.bin"
    f.write_bytes(b"BIOS_SECRET")
    st, body = _req(
        base + "/api/bios?root=" + urllib.parse.quote(str(tmp_path)) + "&name=secret.bin"
    )
    assert st in (403, 404)
    assert b"BIOS_SECRET" not in body


def test_cover_untrusted_boxart_blocked(srv, tmp_path):
    base, _ = srv
    f = tmp_path / "boxart.png"
    f.write_bytes(b"PNG_SECRET")
    st, body = _req(base + "/api/cover?path=" + urllib.parse.quote(str(f)))
    assert st in (403, 404)
    assert b"PNG_SECRET" not in body


def test_rom_inside_allowed_root_served(srv, tmp_path, monkeypatch):
    base, _ = srv
    monkeypatch.setenv("CURATOR_SD_ROOT", str(tmp_path))
    rom = tmp_path / "game.sfc"
    rom.write_bytes(b"SNESROMDATA")
    st, body = _req(base + "/api/rom?path=" + urllib.parse.quote(str(rom)))
    assert st == 200
    assert body == b"SNESROMDATA"


# --- Bug 3: Reflected XSS in /emu-frame ---

def test_emu_frame_escapes_script_breakout(srv):
    base, _ = srv
    payload = "</script><script>alert(1)</script>"
    q = urllib.parse.urlencode({"title": payload, "core": payload, "rom": "/api/rom?x=" + payload})
    st, body = _req(base + "/emu-frame?" + q)
    assert st == 200
    assert b"</script><script>alert(1)" not in body
    assert b"\\u003c/script\\u003e\\u003cscript\\u003ealert(1)\\u003c/script\\u003e" in body


def test_emu_frame_never_leaks_cheevos_password(srv):
    base, _ = srv
    st, body = _req(base + "/emu-frame?title=Test")
    assert st == 200
    assert b"cheevos_password" not in body
