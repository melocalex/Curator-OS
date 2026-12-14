"""Local web server + JSON API for R36HD Studio (Box Art Scraper + PT-BR Patcher)."""
from __future__ import annotations

import base64
import json
import mimetypes
import os
import subprocess
import threading
import time
import urllib.parse
import uuid
from http import HTTPStatus
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path
import sys
from typing import Any

if str(Path(__file__).resolve().parent.parent) not in sys.path:
    sys.path.insert(0, str(Path(__file__).resolve().parent.parent))

from studio.builder import APPS_DIR, build_mac_dylib, build_mips_so, deploy_app_to_sd, list_apps, sanitize_id
from studio.emulator import EmulatorSession, run_ws_emulator_loop, run_ws_frogui_loop, run_ws_ra_loop, ws_accept_key
from studio import ra_service
from pipeline.patcher import (
    RomHashInfo,
    apply_patch_to_rom,
    compute_rom_hashes,
    extract_patches_from_upload,
    find_cover_path,
    inspect_patch_bytes,
    match_patch_to_roms,
)
from pipeline.pobre import download_and_apply_pobre_patch, find_translations_for_roms
from pipeline.scraper import ThumbnailIndex, download_and_resize_cover, scrape_folder
from studio.systems import SYSTEMS, is_rom_file, resolve_system
from studio.usb_bridge import BRIDGE as USB_BRIDGE

APP_DIR = Path(__file__).resolve().parent.parent
STATIC_DIR = APP_DIR / "static"
BACKUP_ROOT = APP_DIR / "backups"
ALLOWED_COVER_EXTS = {".png", ".jpg", ".jpeg", ".webp", ".bmp"}


ALLOWED_ROM_SERVE_EXTS = {
    ".zip", ".7z", ".sfc", ".smc", ".fig", ".swc", ".gba", ".gb", ".gbc",
    ".md", ".gen", ".smd", ".bin", ".32x", ".sms", ".gg", ".nes",
    ".ngp", ".ngc", ".chd", ".pbp", ".cue", ".iso", ".rom",
}
ALLOWED_ROOTS_OVERRIDE: list[Path] | None = None
MAX_PATCH_STORE = 64


def _store_patch(pid: str, entry: dict[str, Any]) -> None:
    with STATE_LOCK:
        PATCH_STORE[pid] = entry
        while len(PATCH_STORE) > MAX_PATCH_STORE:
            oldest = next(iter(PATCH_STORE))
            PATCH_STORE.pop(oldest, None)


def default_local_backup_root() -> Path:
    env_root = os.environ.get("CURATOR_SD_ROOT") or os.environ.get("CURATOR_BACKUP_ROOT")
    if env_root:
        return Path(env_root).expanduser()
    return APP_DIR.parent / "r36s-gb350-backup" / "clean-games"


def allowed_media_roots() -> list[Path]:
    if ALLOWED_ROOTS_OVERRIDE is not None:
        return [Path(p).expanduser().resolve(strict=False) for p in ALLOWED_ROOTS_OVERRIDE]
    roots: list[Path] = []
    # Narrowed from blanket /Volumes: only include mounted SD volumes that look like R36HD/retro cards
    # (have roms/ or frogui/), plus explicit CURATOR_SD_ROOT / CURATOR_BACKUP_ROOT / default backup root!
    vol = Path("/Volumes")
    if vol.is_dir():
        try:
            for child in sorted(vol.iterdir()):
                if child.name.startswith(".") or not child.is_dir():
                    continue
                if (child / "roms").is_dir() or (child / "frogui").is_dir():
                    rp = child.resolve()
                    if rp not in roots:
                        roots.append(rp)
        except OSError:
            pass
    for raw in (
        os.environ.get("CURATOR_SD_ROOT"),
        os.environ.get("CURATOR_BACKUP_ROOT"),
        str(default_local_backup_root()),
    ):
        if raw:
            p = Path(raw).expanduser()
            if p.is_dir():
                rp = p.resolve()
                if rp not in roots:
                    roots.append(rp)
    return roots


def is_within_allowed_roots(target: Path, *, require_volume_subpath: bool = True) -> bool:
    try:
        resolved = target.expanduser().resolve(strict=False)
    except Exception:
        return False
    for root in allowed_media_roots():
        if resolved.is_relative_to(root):
            return True
    return False


def is_safe_rom_file(raw_path: str) -> Path | None:
    if not raw_path:
        return None
    try:
        resolved = Path(raw_path).expanduser().resolve(strict=True)
    except (OSError, RuntimeError):
        return None
    if not resolved.is_file():
        return None
    if resolved.suffix.lower() not in ALLOWED_ROM_SERVE_EXTS:
        return None
    if not is_within_allowed_roots(resolved):
        return None
    return resolved


def safe_json_for_script(value: Any) -> str:
    """Serialize JSON safe for embedding inside an HTML <script> block (prevents </script> XSS)."""
    return (
        json.dumps(value)
        .replace("<", "\\u003c")
        .replace(">", "\\u003e")
        .replace("&", "\\u0026")
        .replace("\u2028", "\\u2028")
        .replace("\u2029", "\\u2029")
    )

# In-memory state
STATE_LOCK = threading.Lock()
ROM_HASH_CACHE: dict[str, list[RomHashInfo]] = {}
PATCH_STORE: dict[str, dict[str, Any]] = {}  # patch_id -> {name, bytes, info}
SCRAPE_JOB: dict[str, Any] = {"running": False, "progress": [], "summary": None, "error": None}
HASH_JOB: dict[str, Any] = {"running": False, "done": 0, "total": 0, "root": None}


def detect_sd_roots() -> list[dict[str, Any]]:
    candidates: list[dict[str, Any]] = []
    volumes = Path("/Volumes")
    if volumes.is_dir():
        for v in sorted(volumes.iterdir()):
            if v.name == "Macintosh HD" or not v.is_dir():
                continue
            roms_dir = v / "roms"
            is_tf = (v / "frogui").is_dir() or (v / "cubegm").is_dir()
            if roms_dir.is_dir() or is_tf:
                candidates.append({
                    "path": str(v),
                    "label": f"{v.name} (TreeFrogUI SD)" if is_tf else v.name,
                    "is_treefrog": is_tf,
                })
    # Also include local backup if present (env override or sibling workspace directory)
    local_bk = default_local_backup_root()
    if local_bk.is_dir():
        candidates.append({
            "path": str(local_bk),
            "label": f"Local Backup ({local_bk.name})",
            "is_treefrog": (local_bk / "frogui").is_dir() or (local_bk / "cubegm").is_dir(),
        })
    return candidates


def resolve_roms_dir(root_path: str) -> Path:
    p = Path(root_path)
    if (p / "roms").is_dir():
        return p / "roms"
    return p


def scan_library(root_path: str) -> dict[str, Any]:
    roms_dir = resolve_roms_dir(root_path)
    if not roms_dir.is_dir():
        raise FileNotFoundError(f"ROM directory not found: {roms_dir}")

    consoles: list[dict[str, Any]] = []
    total_games = 0
    total_covers = 0

    for entry in sorted(roms_dir.iterdir(), key=lambda x: x.name.lower()):
        if not entry.is_dir() or entry.name.startswith("."):
            continue
        sys_def = resolve_system(entry.name)
        if not sys_def:
            continue
        games = [f for f in entry.iterdir() if f.is_file() and is_rom_file(f.name, sys_def)]
        if not games:
            continue
        covers = sum(1 for g in games if find_cover_path(g) is not None)
        total_games += len(games)
        total_covers += covers
        consoles.append({
            "folder": entry.name,
            "system_id": sys_def.id,
            "name": sys_def.name,
            "short": sys_def.short,
            "color": sys_def.color,
            "games": len(games),
            "covers": covers,
            "romhacking_platform": sys_def.romhacking_platform,
            "thumbnail_repos": list(sys_def.thumbnail_repos),
        })

    consoles.sort(key=lambda c: c["games"], reverse=True)
    return {
        "root": root_path,
        "roms_dir": str(roms_dir),
        "total_games": total_games,
        "total_covers": total_covers,
        "consoles": consoles,
        "all_supported_systems": [
            {"id": s.id, "name": s.name, "short": s.short, "folders": list(s.folders)}
            for s in SYSTEMS
        ],
    }


def list_games(root_path: str, folder: str, query: str = "", missing_only: bool = False) -> list[dict[str, Any]]:
    roms_dir = resolve_roms_dir(root_path)
    folder_path = roms_dir / folder
    sys_def = resolve_system(folder)
    if not folder_path.is_dir() or not sys_def:
        return []
    q = query.strip().lower()
    out: list[dict[str, Any]] = []
    for p in sorted(folder_path.iterdir(), key=lambda x: x.name.lower()):
        if not p.is_file() or not is_rom_file(p.name, sys_def):
            continue
        if q and q not in p.name.lower():
            continue
        cov = find_cover_path(p)
        if missing_only and cov is not None:
            continue
        out.append({
            "name": p.name,
            "stem": p.stem,
            "path": str(p),
            "size": p.stat().st_size,
            "has_cover": cov is not None,
            "cover_path": str(cov) if cov else None,
            "is_ptbr": "(pt-br)" in p.name.lower() or "[t-br]" in p.name.lower(),
            "romhacking_platform": sys_def.romhacking_platform,
        })
    return out


def ensure_rom_hash_index(root_path: str, force: bool = False) -> list[RomHashInfo]:
    with STATE_LOCK:
        if not force and root_path in ROM_HASH_CACHE:
            return ROM_HASH_CACHE[root_path]

    roms_dir = resolve_roms_dir(root_path)
    all_roms: list[tuple[Path, Any]] = []
    for entry in sorted(roms_dir.iterdir()):
        if not entry.is_dir() or entry.name.startswith("."):
            continue
        sys_def = resolve_system(entry.name)
        if not sys_def:
            continue
        for p in entry.iterdir():
            if p.is_file() and is_rom_file(p.name, sys_def):
                all_roms.append((p, sys_def))

    with STATE_LOCK:
        HASH_JOB.update({"running": True, "done": 0, "total": len(all_roms), "root": root_path})

    results: list[RomHashInfo] = []
    for idx, (p, sys_def) in enumerate(all_roms, 1):
        info = compute_rom_hashes(p, sys_def)
        if info:
            results.append(info)
        if idx % 20 == 0 or idx == len(all_roms):
            with STATE_LOCK:
                HASH_JOB["done"] = idx

    with STATE_LOCK:
        ROM_HASH_CACHE[root_path] = results
        HASH_JOB["running"] = False
    return results


def start_scrape_background(root_path: str, folders: list[str], overwrite: bool = False) -> bool:
    with STATE_LOCK:
        if SCRAPE_JOB["running"]:
            return False
        SCRAPE_JOB.update({"running": True, "progress": [], "current": None, "summary": None, "error": None})

    def _run():
        try:
            roms_dir = resolve_roms_dir(root_path)
            summaries = []
            for folder in folders:
                fp = roms_dir / folder
                sys_def = resolve_system(folder)
                if not fp.is_dir() or not sys_def:
                    continue

                def _cb(prog: dict[str, Any]):
                    with STATE_LOCK:
                        SCRAPE_JOB["current"] = prog

                summary = scrape_folder(fp, sys_def, overwrite=overwrite, workers=10, progress_cb=_cb)
                summaries.append(summary)
                with STATE_LOCK:
                    SCRAPE_JOB["progress"].append(summary)

            # Clean any stray AppleDouble files on FAT32
            subprocess.run(["dot_clean", "-m", str(roms_dir)], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
            with STATE_LOCK:
                SCRAPE_JOB["summary"] = summaries
                SCRAPE_JOB["running"] = False
        except Exception as exc:
            with STATE_LOCK:
                SCRAPE_JOB["error"] = str(exc)
                SCRAPE_JOB["running"] = False

    threading.Thread(target=_run, daemon=True).start()
    return True


class StudioHandler(BaseHTTPRequestHandler):
    def log_message(self, fmt: str, *args: Any) -> None:
        pass  # Keep console clean

    def _allowed_hosts(self) -> set[str]:
        port = self.server.server_address[1]
        return {f"127.0.0.1:{port}", f"localhost:{port}", f"[::1]:{port}"}

    def _allowed_origins(self) -> set[str]:
        port = self.server.server_address[1]
        return {f"http://127.0.0.1:{port}", f"http://localhost:{port}", f"http://[::1]:{port}"}

    def _check_host(self) -> bool:
        """Block DNS rebinding on ALL HTTP methods (GET, HEAD, POST, WebSocket)."""
        host = (self.headers.get("Host") or "").strip().lower()
        if not host:
            return False
        return host in self._allowed_hosts()

    def _check_same_origin(self, *, require_json_ct: bool = False) -> tuple[bool, int, str]:
        if not self._check_host():
            return False, HTTPStatus.FORBIDDEN, "Forbidden Host"
        origin = (self.headers.get("Origin") or "").strip().lower()
        if origin and origin not in self._allowed_origins():
            return False, HTTPStatus.FORBIDDEN, "Cross-origin request blocked"
        fetch_site = (self.headers.get("Sec-Fetch-Site") or "").strip().lower()
        if fetch_site and fetch_site not in ("same-origin", "none"):
            return False, HTTPStatus.FORBIDDEN, "Cross-site request blocked"
        if require_json_ct:
            ct = (self.headers.get("Content-Type") or "").split(";", 1)[0].strip().lower()
            if ct != "application/json":
                return False, HTTPStatus.FORBIDDEN, "Content-Type must be application/json"
        return True, HTTPStatus.OK, ""

    def _send_json(self, data: Any, status: int = 200) -> None:
        raw = json.dumps(data).encode("utf-8")
        self.send_response(status)
        self.send_header("Content-Type", "application/json; charset=utf-8")
        self.send_header("X-Content-Type-Options", "nosniff")
        self.send_header("Content-Length", str(len(raw)))
        self.end_headers()
        self.wfile.write(raw)

    def _read_json(self) -> dict[str, Any]:
        n = int(self.headers.get("Content-Length", "0"))
        if n < 0 or n > 64 * 1024 * 1024:
            raise ValueError("Request body too large")
        body = self.rfile.read(n) if n > 0 else b"{}"
        return json.loads(body.decode("utf-8"))

    def do_HEAD(self) -> None:
        if not self._check_host():
            self.send_error(HTTPStatus.FORBIDDEN, "Forbidden Host")
            return
        parsed = urllib.parse.urlparse(self.path)
        qs = urllib.parse.parse_qs(parsed.query)
        if parsed.path.startswith("/ejs-data/"):
            rel = parsed.path[len("/ejs-data/"):].lstrip("/")
            ejs_root = (STATIC_DIR / "ejs-data").resolve()
            p = (ejs_root / rel).resolve()
            if p.is_relative_to(ejs_root) and p.is_file():
                self.send_response(200)
                self.send_header("Content-Length", str(p.stat().st_size))
                self.end_headers()
                return
            self.send_error(HTTPStatus.NOT_FOUND)
            return
        if parsed.path == "/api/rom":
            raw_path = qs.get("path", [""])[0]
            rom_p = is_safe_rom_file(raw_path)
            if rom_p is not None:
                self.send_response(200)
                self.send_header("Content-Type", "application/octet-stream")
                self.send_header("Content-Length", str(rom_p.stat().st_size))
                self.end_headers()
                return
            self.send_error(HTTPStatus.FORBIDDEN if raw_path else HTTPStatus.NOT_FOUND)
            return
        self.send_response(200)
        self.end_headers()

    def do_GET(self) -> None:
        if not self._check_host():
            self.send_error(HTTPStatus.FORBIDDEN, "Forbidden Host")
            return
        parsed = urllib.parse.urlparse(self.path)
        qs = urllib.parse.parse_qs(parsed.query)

        if parsed.path in ("/", "/index.html"):
            html = (STATIC_DIR / "index.html").read_bytes()
            self.send_response(200)
            self.send_header("Content-Type", "text/html; charset=utf-8")
            self.send_header("Content-Length", str(len(html)))
            self.end_headers()
            self.wfile.write(html)
            return

        if parsed.path == "/ws/frogui":
            ok, st, msg = self._check_same_origin(require_json_ct=False)
            if not ok:
                self.send_error(st, msg)
                return
            ws_key = self.headers.get("Sec-WebSocket-Key")
            if not ws_key:
                self.send_error(HTTPStatus.BAD_REQUEST, "Missing WebSocket key")
                return
            sd_root = qs.get("root", ["/Volumes/R36HD"])[0]
            sd_p = Path(sd_root).expanduser().resolve(strict=False)
            if not is_within_allowed_roots(sd_p) or not sd_p.is_dir():
                self.send_error(HTTPStatus.NOT_FOUND, "SD root not found")
                return
            accept = ws_accept_key(ws_key)
            resp = (
                "HTTP/1.1 101 Switching Protocols\r\n"
                "Upgrade: websocket\r\n"
                "Connection: Upgrade\r\n"
                f"Sec-WebSocket-Accept: {accept}\r\n\r\n"
            )
            self.connection.sendall(resp.encode("ascii"))
            run_ws_frogui_loop(self.connection, str(sd_p))
            self.close_connection = True
            return

        if parsed.path == "/ws/emu":
            ok, st, msg = self._check_same_origin(require_json_ct=False)
            if not ok:
                self.send_error(st, msg)
                return
            ws_key = self.headers.get("Sec-WebSocket-Key")
            if not ws_key:
                self.send_error(HTTPStatus.BAD_REQUEST, "Missing WebSocket key")
                return
            app_id = sanitize_id(qs.get("app", ["pocket_synth"])[0])
            if not app_id:
                self.send_error(HTTPStatus.BAD_REQUEST, "Invalid app id")
                return
            build = build_mac_dylib(app_id)
            if not build.get("ok"):
                self.send_error(HTTPStatus.INTERNAL_SERVER_ERROR, build.get("error", "Build failed"))
                return
            accept = ws_accept_key(ws_key)
            resp = (
                "HTTP/1.1 101 Switching Protocols\r\n"
                "Upgrade: websocket\r\n"
                "Connection: Upgrade\r\n"
                f"Sec-WebSocket-Accept: {accept}\r\n\r\n"
            )
            self.connection.sendall(resp.encode("ascii"))
            session = EmulatorSession(build["dylib"])
            run_ws_emulator_loop(self.connection, session)
            self.close_connection = True
            return

        if parsed.path == "/ws/ra":
            ok, st, msg = self._check_same_origin(require_json_ct=False)
            if not ok:
                self.send_error(st, msg)
                return
            ws_key = self.headers.get("Sec-WebSocket-Key")
            if not ws_key:
                self.send_error(HTTPStatus.BAD_REQUEST, "Missing WebSocket key")
                return
            game_id = qs.get("game_id", [""])[0]
            offline_mode = qs.get("offline", ["0"])[0] == "1"
            prefer_ptbr = qs.get("ptbr", ["0"])[0] == "1"
            sd_root = qs.get("root", [""])[0] or None
            if not game_id:
                self.send_error(HTTPStatus.BAD_REQUEST, "Missing game_id")
                return
            accept = ws_accept_key(ws_key)
            resp = (
                "HTTP/1.1 101 Switching Protocols\r\n"
                "Upgrade: websocket\r\n"
                "Connection: Upgrade\r\n"
                f"Sec-WebSocket-Accept: {accept}\r\n\r\n"
            )
            self.connection.sendall(resp.encode("ascii"))
            run_ws_ra_loop(self.connection, game_id, offline_mode=offline_mode, prefer_ptbr=prefer_ptbr, sd_root=sd_root)
            self.close_connection = True
            return

        if parsed.path == "/api/ra/status":
            rep_p = APP_DIR / "curator-data" / "ra_compatibility_report.json"
            rep = json.loads(rep_p.read_text("utf-8")) if rep_p.is_file() else {}
            return self._send_json({
                **ra_service.public_session_status(),
                "coverage": rep.get("totals", {}),
                "by_platform": rep.get("by_platform", {}),
            })

        if parsed.path == "/api/ra/journal":
            return self._send_json({"entries": ra_service.read_journal()})

        if parsed.path == "/api/ra/select_core":
            gid = qs.get("game_id", [""])[0]
            ra_en = qs.get("ra_enabled", ["1"])[0] != "0"
            ptbr = qs.get("ptbr", ["0"])[0] == "1"
            return self._send_json(ra_service.select_core_for_game(gid, ra_enabled=ra_en, prefer_ptbr=ptbr))

        if parsed.path == "/api/ra/games":
            q = (qs.get("q", [""])[0] or "").strip().lower()
            plat = (qs.get("platform", [""])[0] or "").strip()
            compat = json.loads(ra_service.COMPAT_JSON.read_text("utf-8")) if ra_service.COMPAT_JSON.is_file() else {}
            items = []
            for v in compat.values():
                if not (v.get("orig_supported") or v.get("ptbr_supported")):
                    continue
                if plat and v.get("platform") != plat:
                    continue
                if q and q not in (v.get("title") or "").lower():
                    continue
                items.append({
                    "game_id": v["game_id"],
                    "title": v["title"],
                    "platform": v["platform"],
                    "ra_id": v["ra_id"],
                    "num_achievements": v["num_achievements"],
                    "points": v["points"],
                    "recommended_core": v["recommended_core"],
                    "orig_supported": v["orig_supported"],
                    "ptbr_supported": v["ptbr_supported"],
                    "cached_offline": (ra_service.PATCHES_DIR / f"{v['ra_id']}.json").is_file(),
                })
            items.sort(key=lambda x: (-x["num_achievements"], x["title"]))
            return self._send_json({"total": len(items), "games": items[:150]})

        if parsed.path == "/api/device/status":
            return self._send_json(USB_BRIDGE.status())

        if parsed.path == "/api/device/frame":
            since = int(qs.get("since", ["0"])[0] or "0")
            try:
                fr = USB_BRIDGE.fetch_frame(since_seq=since)
            except Exception as exc:
                return self._send_json({"error": str(exc)}, 503)
            if fr["unchanged"]:
                self.send_response(204)
                self.send_header("X-Frame-Seq", str(fr["seq"]))
                self.send_header("Cache-Control", "no-store")
                self.end_headers()
                return
            payload = fr["payload"]
            self.send_response(200)
            self.send_header("Content-Type", "application/octet-stream")
            self.send_header("Content-Length", str(len(payload)))
            self.send_header("X-Frame-Seq", str(fr["seq"]))
            self.send_header("X-Frame-Fmt", str(fr["fmt"]))
            self.send_header("Cache-Control", "no-store")
            self.end_headers()
            self.wfile.write(payload)
            return

        if parsed.path == "/api/device/screenshot.png":
            try:
                png, seq = USB_BRIDGE.capture_png()
            except Exception as exc:
                return self._send_json({"error": str(exc)}, 503)
            # GET is strictly read-only (disk saves use POST /api/device/screenshot/save)
            self.send_response(200)
            self.send_header("Content-Type", "image/png")
            self.send_header("Content-Length", str(len(png)))
            self.send_header("Content-Disposition", f'inline; filename="r36hd_live_{seq}.png"')
            self.send_header("Cache-Control", "no-store")
            self.end_headers()
            self.wfile.write(png)
            return

        if parsed.path == "/api/apps":
            return self._send_json({"apps": list_apps()})

        if parsed.path == "/api/apps/source":
            app_id = sanitize_id(qs.get("id", [""])[0])
            src = APPS_DIR / f"{app_id}.c"
            if not src.is_file():
                return self._send_json({"error": "App not found"}, 404)
            return self._send_json({"id": app_id, "code": src.read_text("utf-8", errors="replace")})

        if parsed.path == "/api/roots":
            return self._send_json({"roots": detect_sd_roots()})

        if parsed.path == "/api/library":
            root = qs.get("root", [""])[0]
            try:
                return self._send_json(scan_library(root))
            except Exception as exc:
                return self._send_json({"error": str(exc)}, 400)

        if parsed.path == "/api/games":
            root = qs.get("root", [""])[0]
            folder = qs.get("folder", [""])[0]
            q = qs.get("q", [""])[0]
            missing = qs.get("missing", ["0"])[0] == "1"
            return self._send_json({"games": list_games(root, folder, q, missing)})

        if parsed.path == "/api/ports":
            root = qs.get("root", [""])[0]
            roms_dir = resolve_roms_dir(root)
            ports_dir = roms_dir / "ports"
            res_dir = ports_dir / ".res"
            studio_apps = {a["id"]: a for a in list_apps()}
            studio_by_name = {a["name"].lower(): a["id"] for a in studio_apps.values()}
            items = []
            if ports_dir.is_dir():
                for sh in sorted(ports_dir.glob("*.sh"), key=lambda p: p.name.lower()):
                    if sh.name.startswith("._"):
                        continue
                    name = sh.stem
                    # Try finding port subfolder from launcher script
                    sub_id = sanitize_id(name)
                    try:
                        txt = sh.read_text("utf-8", errors="ignore")
                        import re as _re
                        m = _re.search(r"/roms/ports/([^/\s]+)/run\.sh", txt)
                        if m:
                            sub_id = m.group(1)
                    except Exception:
                        pass
                    cov = None
                    for cand in (
                        res_dir / f"{name}.png",
                        res_dir / f"{name}.jpg",
                        ports_dir / sub_id / "boxart.png",
                    ):
                        if cand.is_file():
                            cov = str(cand)
                            break
                    native_id = sub_id if sub_id in studio_apps else studio_by_name.get(name.lower())
                    items.append({
                        "name": name,
                        "id": sub_id,
                        "launcher": str(sh),
                        "has_cover": cov is not None,
                        "cover_path": cov,
                        "native_app_id": native_id,
                    })
            return self._send_json({"ports": items})

        if parsed.path == "/api/rom":
            raw_path = qs.get("path", [""])[0]
            if not raw_path:
                self.send_error(HTTPStatus.NOT_FOUND)
                return
            rom_p = is_safe_rom_file(raw_path)
            if rom_p is None:
                self.send_error(HTTPStatus.FORBIDDEN)
                return
            data = rom_p.read_bytes()
            self.send_response(200)
            self.send_header("Content-Type", "application/octet-stream")
            self.send_header("X-Content-Type-Options", "nosniff")
            self.send_header("Content-Disposition", f'inline; filename="{rom_p.name.replace(chr(34), "")}"')
            self.send_header("Content-Length", str(len(data)))
            self.end_headers()
            self.wfile.write(data)
            return

        if parsed.path == "/api/bios":
            raw_root = qs.get("root", [""])[0]
            name = os.path.basename(qs.get("name", [""])[0])
            if not raw_root or not name or name in (".", ".."):
                self.send_error(HTTPStatus.NOT_FOUND)
                return
            root_p = Path(raw_root).expanduser().resolve(strict=False)
            if not is_within_allowed_roots(root_p):
                self.send_error(HTTPStatus.FORBIDDEN)
                return
            bios_dir = (root_p / "cubegm" / "bios").resolve(strict=False)
            p = (bios_dir / name).resolve(strict=False)
            if not p.is_relative_to(bios_dir) or not p.is_file():
                self.send_error(HTTPStatus.NOT_FOUND)
                return
            data = p.read_bytes()
            self.send_response(200)
            self.send_header("Content-Type", "application/octet-stream")
            self.send_header("X-Content-Type-Options", "nosniff")
            self.send_header("Content-Length", str(len(data)))
            self.end_headers()
            self.wfile.write(data)
            return

        if parsed.path.startswith("/ejs-data/"):
            rel = parsed.path[len("/ejs-data/"):].lstrip("/")
            ejs_root = (STATIC_DIR / "ejs-data").resolve()
            p = (ejs_root / rel).resolve(strict=False)
            if not p.is_relative_to(ejs_root):
                self.send_error(HTTPStatus.FORBIDDEN)
                return
            if not p.is_file():
                self.send_error(HTTPStatus.NOT_FOUND)
                return
            ext = p.suffix.lower()
            ctype = {
                ".js": "application/javascript; charset=utf-8",
                ".css": "text/css; charset=utf-8",
                ".wasm": "application/wasm",
                ".json": "application/json; charset=utf-8",
                ".data": "application/octet-stream",
            }.get(ext, "application/octet-stream")
            raw = p.read_bytes()
            self.send_response(200)
            self.send_header("Content-Type", ctype)
            self.send_header("X-Content-Type-Options", "nosniff")
            self.send_header("Content-Length", str(len(raw)))
            self.send_header("Cache-Control", "public, max-age=86400")
            self.end_headers()
            self.wfile.write(raw)
            return

        if parsed.path == "/emu-frame":
            core = qs.get("core", ["snes"])[0]
            rom_url = qs.get("rom", [""])[0]
            bios_url = qs.get("bios", [""])[0]
            title = qs.get("title", ["ROM"])[0]
            # Strict /api/ prefix blocks protocol-relative URLs like //evil.example/rom.sfc
            if rom_url and not rom_url.startswith("/api/"):
                rom_url = ""
            if bios_url and not bios_url.startswith("/api/"):
                bios_url = ""
            # Never inject RA session tokens or passwords into iframe HTML (RA runs server-side via curator_ra_proxy)
            ra_js = ""
            # Exact user controls: Arrows = D-Pad, Q = X, W = Y, S = B, D = A, A = L1, E = R1, Enter = Start, Shift = Select
            frame_html = f"""<!doctype html>
<html><head><meta charset="utf-8"><style>
html,body,#game{{margin:0;padding:0;width:100%;height:100%;background:#000;overflow:hidden;}}
</style></head><body>
<div id="game"></div>
<script>
window.EJS_player = "#game";
window.EJS_core = {safe_json_for_script(core)};
window.EJS_gameUrl = {safe_json_for_script(rom_url)};
window.EJS_gameName = {safe_json_for_script(title)};
window.EJS_biosUrl = {safe_json_for_script(bios_url)};
window.EJS_pathtodata = "/ejs-data/";
window.EJS_startOnLoaded = true;
window.EJS_color = "#8b5cf6";
window.EJS_backgroundColor = "#000000";
{ra_js}
window.EJS_defaultControls = {{
  0: {{
    0: {{ value: "s", value2: "BUTTON_2" }},
    1: {{ value: "w", value2: "BUTTON_4" }},
    2: {{ value: "shift", value2: "SELECT" }},
    3: {{ value: "enter", value2: "START" }},
    4: {{ value: "up arrow", value2: "DPAD_UP" }},
    5: {{ value: "down arrow", value2: "DPAD_DOWN" }},
    6: {{ value: "left arrow", value2: "DPAD_LEFT" }},
    7: {{ value: "right arrow", value2: "DPAD_RIGHT" }},
    8: {{ value: "d", value2: "BUTTON_1" }},
    9: {{ value: "q", value2: "BUTTON_3" }},
    10: {{ value: "a", value2: "LEFT_TOP_SHOULDER" }},
    11: {{ value: "e", value2: "RIGHT_TOP_SHOULDER" }},
    12: {{ value: "1", value2: "LEFT_BOTTOM_SHOULDER" }},
    13: {{ value: "2", value2: "RIGHT_BOTTOM_SHOULDER" }}
  }},
  1: {{}}, 2: {{}}, 3: {{}}
}};
window.addEventListener("keydown", function(e) {{
  if (e.key === "Escape") {{
    window.parent.postMessage({{ type: "exit-rom" }}, window.location.origin);
  }}
}});
window.addEventListener("message", function(ev) {{
  if (ev.origin !== window.location.origin) return;
  if (!ev.data || ev.data.type !== "synth-key") return;
  const evt = new KeyboardEvent(ev.data.down ? "keydown" : "keyup", {{
    key: ev.data.key, code: ev.data.code, keyCode: ev.data.keyCode, which: ev.data.keyCode, bubbles: true
  }});
  window.dispatchEvent(evt);
  document.dispatchEvent(evt);
}});
</script>
<script src="/ejs-data/loader.js"></script>
</body></html>"""
            raw = frame_html.encode("utf-8")
            self.send_response(200)
            self.send_header("Content-Type", "text/html; charset=utf-8")
            self.send_header("X-Content-Type-Options", "nosniff")
            self.send_header("X-Frame-Options", "SAMEORIGIN")
            self.send_header("Content-Length", str(len(raw)))
            self.end_headers()
            self.wfile.write(raw)
            return

        if parsed.path == "/api/cover":
            cov_path = qs.get("path", [""])[0]
            if not cov_path:
                self.send_error(HTTPStatus.NOT_FOUND)
                return
            p = Path(cov_path).expanduser().resolve(strict=False)
            in_allowed = is_within_allowed_roots(p) or p.is_relative_to((APP_DIR / "covers").resolve(strict=False))
            if (
                in_allowed
                and p.is_file()
                and p.suffix.lower() in ALLOWED_COVER_EXTS
                and (p.parent.name == ".res" or p.name == "boxart.png" or p.is_relative_to((APP_DIR / "covers").resolve(strict=False)))
            ):
                raw = p.read_bytes()
                ctype = mimetypes.guess_type(str(p))[0] or "image/png"
                self.send_response(200)
                self.send_header("Content-Type", ctype)
                self.send_header("X-Content-Type-Options", "nosniff")
                self.send_header("Cache-Control", "max-age=60")
                self.send_header("Content-Length", str(len(raw)))
                self.end_headers()
                self.wfile.write(raw)
                return
            self.send_error(HTTPStatus.FORBIDDEN if not in_allowed else HTTPStatus.NOT_FOUND)
            return

        if parsed.path == "/api/scrape/status":
            with STATE_LOCK:
                return self._send_json(dict(SCRAPE_JOB))

        if parsed.path == "/api/pobre/matches":
            root = qs.get("root", [""])[0]
            if not root:
                return self._send_json({"error": "root required"}, 400)
            rom_index = ensure_rom_hash_index(root)
            return self._send_json(find_translations_for_roms(rom_index))

        if parsed.path == "/api/patch/index":
            root = qs.get("root", [""])[0]
            q = qs.get("q", [""])[0].strip().lower()
            folder_filter = qs.get("folder", [""])[0].strip()
            if not root:
                return self._send_json({"error": "root required"}, 400)
            if not is_within_allowed_roots(Path(root)):
                return self._send_json({"error": "Root outside allowed directories"}, 403)
            # GET is strictly read-only (use POST /api/patch/index for force rehash!)
            rom_index = ensure_rom_hash_index(root, force=False)
            out = []
            for r in rom_index:
                if folder_filter and r.folder != folder_filter:
                    continue
                if q and q not in r.filename.lower() and q not in r.crc32.lower():
                    continue
                out.append(r.__dict__)
            return self._send_json({"total": len(rom_index), "matched": len(out), "roms": out[:200]})

        if parsed.path == "/api/patch/scan_downloads":
            return self._send_json({"error": "Use POST /api/patch/scan_downloads"}, 405)

        if parsed.path == "/api/hash/status":
            with STATE_LOCK:
                return self._send_json(dict(HASH_JOB))

        if parsed.path == "/api/cover/search":
            folder = qs.get("folder", [""])[0]
            q = qs.get("q", [""])[0].strip().lower()
            sys_def = resolve_system(folder)
            if not sys_def or not q:
                return self._send_json({"results": []})
            idx = ThumbnailIndex(sys_def.thumbnail_repos)
            hits = []
            for nk, repo, fn in idx.all_entries:
                if q in nk or q in fn.lower():
                    hits.append({
                        "repo": repo,
                        "filename": fn,
                        "preview_url": f"https://raw.githubusercontent.com/libretro-thumbnails/{repo}/master/Named_Boxarts/{urllib.parse.quote(fn, safe='')}",
                    })
                    if len(hits) >= 24:
                        break
            return self._send_json({"results": hits})

        self.send_error(HTTPStatus.NOT_FOUND)

    def do_POST(self) -> None:
        ok, st, msg = self._check_same_origin(require_json_ct=True)
        if not ok:
            return self._send_json({"error": msg}, int(st))
        parsed = urllib.parse.urlparse(self.path)
        try:
            body = self._read_json()
        except Exception as exc:
            return self._send_json({"error": f"Invalid JSON: {exc}"}, 400)

        if parsed.path == "/api/device/input":
            try:
                hold_ms = int(body.get("hold_ms", 120))
                if "mask" in body:
                    res = USB_BRIDGE.send_input(int(body["mask"]), hold_ms)
                else:
                    btns = body.get("buttons") or ([body["button"]] if body.get("button") else [])
                    res = USB_BRIDGE.send_buttons([str(b) for b in btns], hold_ms)
                return self._send_json(res)
            except Exception as exc:
                return self._send_json({"error": str(exc)}, 503)

        if parsed.path == "/api/device/click":
            try:
                x = int(body.get("x", 0))
                y = int(body.get("y", 0))
                return self._send_json(USB_BRIDGE.send_click(x, y))
            except Exception as exc:
                return self._send_json({"error": str(exc)}, 503)

        if parsed.path == "/api/device/exec":
            try:
                cmd = str(body.get("cmd", "")).strip()
                if not cmd:
                    return self._send_json({"error": "Missing cmd"}, 400)
                return self._send_json(USB_BRIDGE.exec_cmd(cmd))
            except Exception as exc:
                return self._send_json({"error": str(exc)}, 503)

        if parsed.path == "/api/ra/login":
            user = str(body.get("username") or body.get("user") or "").strip()
            pwd = str(body.get("password") or "")
            tok = str(body.get("token") or "").strip()
            res = ra_service.login_with_credentials(user, password=pwd, token=tok)
            if res.get("ok"):
                sd_r = body.get("root") or ""
                if sd_r and Path(sd_r).is_dir():
                    ra_service.write_sd_ra_profile(Path(sd_r))
                return self._send_json(res)
            return self._send_json(res, 400)

        if parsed.path == "/api/ra/logout":
            sd_r = body.get("root") or None
            return self._send_json(ra_service.logout_account(sd_r))

        if parsed.path == "/api/ra/prepare":
            sd_r = str(body.get("root") or default_local_backup_root())
            max_g = max(1, min(100, int(body.get("max_games") or 20)))
            ra_ids = body.get("ra_game_ids") or None
            res = ra_service.prepare_offline_cache(sd_r, ra_game_ids=ra_ids, max_games=max_g)
            return self._send_json(res, 200 if res.get("ok") else 400)

        if parsed.path == "/api/ra/sync":
            sd_r = body.get("root") or None
            res = ra_service.sync_pending_awards(sd_r)
            return self._send_json(res, 200 if res.get("ok") else 400)

        if parsed.path == "/api/ra/config":
            # Backwards-compatible alias that validates via login_with_credentials (no plaintext password!)
            user = str(body.get("user") or body.get("username") or "").strip()
            tok = str(body.get("token") or "").strip()
            if user and tok:
                res = ra_service.login_with_credentials(user, token=tok)
                return self._send_json(res, 200 if res.get("ok") else 400)
            return self._send_json({"ok": False, "error": "Use /api/ra/login with username + password or connect token"}, 400)

        if parsed.path == "/api/apps/save":
            app_id = sanitize_id(body.get("id", ""))
            code = body.get("code", "")
            if not app_id or not code.strip():
                return self._send_json({"error": "id and code required"}, 400)
            APPS_DIR.mkdir(parents=True, exist_ok=True)
            (APPS_DIR / f"{app_id}.c").write_text(code, "utf-8")
            mac = build_mac_dylib(app_id)
            return self._send_json({"id": app_id, "build": mac})

        if parsed.path == "/api/apps/build_mips":
            app_id = sanitize_id(body.get("id", ""))
            if not app_id:
                return self._send_json({"error": "id required"}, 400)
            return self._send_json(build_mips_so(app_id))

        if parsed.path == "/api/device/screenshot/save":
            try:
                png, seq = USB_BRIDGE.capture_png()
            except Exception as exc:
                return self._send_json({"error": str(exc)}, 503)
            shot_dir = APP_DIR / "cache" / "live_screenshots"
            shot_dir.mkdir(parents=True, exist_ok=True)
            fname = f"r36hd_{time.strftime('%Y%m%d_%H%M%S')}_seq{seq}.png"
            (shot_dir / fname).write_bytes(png)
            return self._send_json({"ok": True, "filename": fname, "seq": seq})

        if parsed.path == "/api/patch/index":
            root = str(body.get("root", ""))
            q = str(body.get("q", "")).strip().lower()
            folder_filter = str(body.get("folder", "")).strip()
            force = bool(body.get("force", False))
            if not root:
                return self._send_json({"error": "root required"}, 400)
            if not is_within_allowed_roots(Path(root)):
                return self._send_json({"error": "Root outside allowed directories"}, 403)
            rom_index = ensure_rom_hash_index(root, force=force)
            out = []
            for r in rom_index:
                if folder_filter and r.folder != folder_filter:
                    continue
                if q and q not in r.filename.lower() and q not in r.crc32.lower():
                    continue
                out.append(r.__dict__)
            return self._send_json({"total": len(rom_index), "matched": len(out), "roms": out[:200]})

        if parsed.path == "/api/patch/scan_downloads":
            root = str(body.get("root", ""))
            if not root:
                return self._send_json({"error": "root required"}, 400)
            if not is_within_allowed_roots(Path(root)):
                return self._send_json({"error": "Root outside allowed directories"}, 403)
            rom_index = ensure_rom_hash_index(root)
            dl_dir = Path.home() / "Downloads"
            inspected: list[dict[str, Any]] = []
            if dl_dir.is_dir():
                cands = sorted(
                    [p for p in dl_dir.iterdir() if p.is_file() and p.suffix.lower() in (".bps", ".ips", ".zip") and p.stat().st_size < 25 * 1024 * 1024],
                    key=lambda p: p.stat().st_mtime,
                    reverse=True,
                )
                for p in cands[:40]:
                    try:
                        extracted = extract_patches_from_upload(p.name, p.read_bytes())
                    except Exception:
                        continue
                    for pname, pbytes in extracted:
                        try:
                            pinfo = inspect_patch_bytes(pname, pbytes)
                            pinfo["source_file"] = str(p)
                            pid = uuid.uuid4().hex[:12]
                            _store_patch(pid, {"name": pname, "bytes": pbytes, "info": pinfo})
                            matches = match_patch_to_roms(pinfo, rom_index)
                            inspected.append({"patch_id": pid, "info": pinfo, "matches": matches})
                        except Exception:
                            pass
            return self._send_json({"indexed_roms": len(rom_index), "patches": inspected})

        if parsed.path == "/api/apps/deploy":
            app_id = sanitize_id(body.get("id", ""))
            root = str(body.get("root", ""))
            if not app_id or not root:
                return self._send_json({"error": "id and root required"}, 400)
            if not is_within_allowed_roots(Path(root)):
                return self._send_json({"error": "Root outside allowed directories"}, 403)
            return self._send_json(deploy_app_to_sd(app_id, root))

        if parsed.path == "/api/scrape/start":
            root = str(body.get("root", ""))
            folders = body.get("folders", [])
            overwrite = bool(body.get("overwrite", False))
            if not root or not folders:
                return self._send_json({"error": "root and folders required"}, 400)
            if not is_within_allowed_roots(Path(root)):
                return self._send_json({"error": "Root outside allowed directories"}, 403)
            started = start_scrape_background(root, folders, overwrite=overwrite)
            return self._send_json({"started": started})

        if parsed.path == "/api/cover/assign":
            raw_rom = str(body.get("rom_path", ""))
            rom_path = is_safe_rom_file(raw_rom)
            repo = body.get("repo", "")
            png_name = body.get("filename", "")
            if rom_path is None:
                return self._send_json({"error": "rom_path outside allowed directories or not a ROM"}, 403)
            if not repo or not png_name:
                return self._send_json({"error": "Missing parameters"}, 400)
            dest = rom_path.parent / ".res" / f"{rom_path.stem}.png"
            try:
                ok = download_and_resize_cover(repo, png_name, dest)
                return self._send_json({"ok": ok, "cover_path": str(dest)})
            except Exception as exc:
                return self._send_json({"error": str(exc)}, 500)

        if parsed.path == "/api/patch/inspect":
            root = str(body.get("root", ""))
            files = body.get("files", [])  # [{name, b64}]
            force_rehash = bool(body.get("force_rehash", False))
            if not root:
                return self._send_json({"error": "root is required"}, 400)
            if not is_within_allowed_roots(Path(root)):
                return self._send_json({"error": "Root outside allowed directories"}, 403)
            rom_index = ensure_rom_hash_index(root, force=force_rehash)
            inspected: list[dict[str, Any]] = []
            for item in files:
                fname = item.get("name", "patch")
                raw = base64.b64decode(item.get("b64", ""))
                extracted = extract_patches_from_upload(fname, raw)
                if not extracted:
                    inspected.append({"filename": fname, "error": "No .bps or .ips files found"})
                    continue
                for pname, pbytes in extracted:
                    try:
                        pinfo = inspect_patch_bytes(pname, pbytes)
                        pid = uuid.uuid4().hex[:12]
                        _store_patch(pid, {"name": pname, "bytes": pbytes, "info": pinfo})
                        matches = match_patch_to_roms(pinfo, rom_index)
                        inspected.append({
                            "patch_id": pid,
                            "info": pinfo,
                            "matches": matches,
                        })
                    except Exception as exc:
                        inspected.append({"filename": pname, "error": str(exc)})
            return self._send_json({"indexed_roms": len(rom_index), "patches": inspected})

        if parsed.path == "/api/pobre/apply":
            tr_id = body.get("translation_id", "")
            rom_path = is_safe_rom_file(str(body.get("rom_path", "")))
            mode = body.get("mode", "copy_ptbr")
            if rom_path is None:
                return self._send_json({"error": "rom_path outside allowed directories or not a ROM"}, 403)
            if not tr_id:
                return self._send_json({"error": "translation_id required"}, 400)
            try:
                res = download_and_apply_pobre_patch(
                    translation_id=tr_id,
                    rom_path=rom_path,
                    backup_root=BACKUP_ROOT,
                    mode=mode,
                )
                with STATE_LOCK:
                    ROM_HASH_CACHE.clear()
                return self._send_json(res)
            except Exception as exc:
                return self._send_json({"error": str(exc)}, 400)

        if parsed.path == "/api/patch/apply":
            pid = body.get("patch_id", "")
            rom_path = is_safe_rom_file(str(body.get("rom_path", "")))
            mode = body.get("mode", "copy_ptbr")
            header_fix = body.get("header_fix")
            with STATE_LOCK:
                entry = PATCH_STORE.get(pid)
            if not entry:
                return self._send_json({"error": "Patch session expired; re-drop patch file"}, 404)
            if rom_path is None:
                return self._send_json({"error": "rom_path outside allowed directories or not a ROM"}, 403)
            try:
                res = apply_patch_to_rom(
                    rom_path=rom_path,
                    patch_bytes=entry["bytes"],
                    patch_name=entry["name"],
                    backup_root=BACKUP_ROOT,
                    mode=mode,
                    header_fix=header_fix,
                )
                return self._send_json(res)
            except Exception as exc:
                return self._send_json({"error": str(exc)}, 400)

        if parsed.path == "/api/eject":
            root = str(body.get("root", ""))
            vol_root = Path("/Volumes").resolve() if Path("/Volumes").is_dir() else Path("/Volumes")
            p = Path(root).expanduser().resolve(strict=False)
            if not p.is_relative_to(vol_root) or p.parent != vol_root:
                return self._send_json({"error": "Only direct /Volumes/<disk> mounts can be ejected"}, 400)
            subprocess.run(["sync"])
            res = subprocess.run(["diskutil", "eject", str(p)], capture_output=True, text=True)
            return self._send_json({"ok": res.returncode == 0, "output": (res.stdout + res.stderr).strip()})

        self.send_error(HTTPStatus.NOT_FOUND)


def serve(host: str = "127.0.0.1", port: int = 8765) -> None:
    server = ThreadingHTTPServer((host, port), StudioHandler)
    print(f"R36HD Studio running at http://{host}:{port}", flush=True)
    try:
        server.serve_forever()
    except KeyboardInterrupt:
        pass
    finally:
        server.server_close()


if __name__ == "__main__":
    serve()
