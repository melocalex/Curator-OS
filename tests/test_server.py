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


# --- Phase 5/6 hardening: DNS rebinding on GET/HEAD, symlinks, Linux-portable traversal, RA tokens & auth ---

def test_get_and_head_reject_dns_rebinding_host(srv):
    base, _ = srv
    st_get, _ = _req(base + "/api/roots", headers={"Host": "evil.rebind.example:8765"})
    assert st_get == 403
    st_head, _ = _req(base + "/api/rom?path=/etc/passwd", headers={"Host": "evil.rebind.example:8765"}, method="HEAD")
    assert st_head == 403


def test_linux_portable_traversal_and_symlink_escape_blocked(srv, tmp_path, monkeypatch):
    base, _ = srv
    allowed_sd = tmp_path / "sd"
    allowed_sd.mkdir()
    outside = tmp_path / "outside_secret.sfc"
    outside.write_bytes(b"SECRET_ROM_OUTSIDE")
    symlink_rom = allowed_sd / "escape.sfc"
    symlink_rom.symlink_to(outside)
    non_rom_inside = allowed_sd / "notes.txt"
    non_rom_inside.write_text("PRIVATE_NOTE", encoding="utf-8")
    valid_rom = allowed_sd / "legit.sfc"
    valid_rom.write_bytes(b"VALID_SNES_ROM")

    monkeypatch.setattr(server, "ALLOWED_ROOTS_OVERRIDE", [allowed_sd])

    # Direct ../ traversal from allowed_sd to outside
    evil_rel = str(allowed_sd) + "/../outside_secret.sfc"
    st1, body1 = _req(base + "/api/rom?path=" + urllib.parse.quote(evil_rel))
    assert st1 == 403 and b"SECRET_ROM_OUTSIDE" not in body1

    # Symlink inside allowed_sd pointing outside MUST be blocked
    st2, body2 = _req(base + "/api/rom?path=" + urllib.parse.quote(str(symlink_rom)))
    assert st2 == 403 and b"SECRET_ROM_OUTSIDE" not in body2

    # Non-ROM file extension inside allowed_sd MUST be blocked
    st3, body3 = _req(base + "/api/rom?path=" + urllib.parse.quote(str(non_rom_inside)))
    assert st3 == 403 and b"PRIVATE_NOTE" not in body3

    # Legit ROM inside allowed_sd MUST succeed
    st4, body4 = _req(base + "/api/rom?path=" + urllib.parse.quote(str(valid_rom)))
    assert st4 == 200 and body4 == b"VALID_SNES_ROM"


def test_emu_frame_blocks_protocol_relative_urls_and_never_leaks_ra_token(srv, tmp_path, monkeypatch):
    base, _ = srv
    # Plant a fake RA session token in both ra_session.json and legacy ra_config.json
    secret_tok = "SUPER_SECRET_RA_TOKEN_987654321"
    fake_sess = tmp_path / "ra_session.json"
    fake_sess.write_text(json.dumps({"username": "tester", "token": secret_tok}), encoding="utf-8")
    monkeypatch.setattr(server.ra_service, "SESSION_FILE", fake_sess)

    st_f, body_f = _req(
        base + "/emu-frame?rom=" + urllib.parse.quote("//evil.example/pwn.sfc")
        + "&bios=" + urllib.parse.quote("//evil.example/bios.bin")
    )
    assert st_f == 200
    assert b"//evil.example/" not in body_f
    assert secret_tok.encode() not in body_f

    st_s, body_s = _req(base + "/api/ra/status")
    assert st_s == 200
    assert secret_tok.encode() not in body_s


def test_side_effecting_get_routes_rejected_and_post_root_validated(srv, tmp_path, monkeypatch):
    base, _ = srv
    allowed_sd = tmp_path / "sd"
    allowed_sd.mkdir()
    monkeypatch.setattr(server, "ALLOWED_ROOTS_OVERRIDE", [allowed_sd])

    # scan_downloads is POST-only now
    st_get, _ = _req(base + "/api/patch/scan_downloads?root=" + urllib.parse.quote(str(allowed_sd)))
    assert st_get == 405

    # POST /api/apps/deploy rejects untrusted root
    st_dep, _ = _req(
        base + "/api/apps/deploy",
        json.dumps({"id": "demo", "root": str(tmp_path / "evil")}).encode(),
        {"Content-Type": "application/json", "Origin": base},
        "POST",
    )
    assert st_dep == 403


def test_ra_sync_keeps_pending_on_auth_error(tmp_path, monkeypatch):
    from studio import ra_service

    jpath = tmp_path / "ra_pending_awards.tsv"
    spath = tmp_path / "ra_session.json"
    spath.write_text(json.dumps({"username": "u", "token": "expired_tok"}), encoding="utf-8")
    monkeypatch.setattr(ra_service, "JOURNAL_FILE", jpath)
    monkeypatch.setattr(ra_service, "SESSION_FILE", spath)

    ra_service.record_local_casual_unlock(1, 101, "deadbeef" * 4, "snes9x")

    class FakeLimiter:
        def request(self, url, post_data=None):
            return 401, b'{"Success": false, "Error": "Invalid credentials"}'

    monkeypatch.setattr(ra_service, "RA_LIMITER", FakeLimiter())
    res = ra_service.sync_pending_awards()
    assert res["auth_required"] is True
    assert res["rejected"] == 0
    rows = ra_service.read_journal(jpath)
    assert len(rows) == 1
    assert rows[0]["status"] == "LOCAL_PENDING"


def test_patcher_strip_16_preserves_ines_header(tmp_path):
    from pipeline import patcher

    ines_hdr = b"NES\x1a\x01\x00\x00\x00" + b"\x00" * 8
    prg = b"\xAA" * 64
    rom = tmp_path / "test.nes"
    rom.write_bytes(ines_hdr + prg)
    # Minimal IPS patch: change byte at offset 0 of headerless PRG from 0xAA to 0xBB
    ips = b"PATCH" + b"\x00\x00\x00" + b"\x00\x01" + b"\xBB" + b"EOF"
    res = patcher.apply_patch_to_rom(
        rom_path=rom,
        patch_bytes=ips,
        patch_name="test.ips",
        backup_root=tmp_path / "backups",
        mode="copy_ptbr",
        header_fix="strip_16",
    )
    out = Path(res["output_rom"]).read_bytes()
    assert out[:16] == ines_hdr, "NES iNES 16-byte header was lost!"
    assert out[16] == 0xBB
