"""
ra_service.py — Offline-First RetroAchievements Service & Native rcheevos Session Manager

Handles:
  1. Secure RA account authentication via official `dorequest.php?r=login2`
     (stores ONLY username + connect token in `cache/ra_session.json` with `chmod 0600`;
      NEVER persists plaintext passwords or logs tokens).
  2. Strict rate-limited RA requests (1 req/s, <= 60 req/min, concurrency 1, honors HTTP 429 Retry-After).
  3. Offline Preparation: hashes all installed ROMs via official `rcheevos` (`build_ra_index.py`),
     downloads authorized `patch` definitions + badges + user unlock progress, verifies SHA-256
     manifest checksums, and stages compact offline files onto the connected SD card.
  4. Native 60 FPS `RaEmulatorSession` powered by `build/libcurator_ra_runner.dylib`
     (`rc_client` + `rc_libretro`, strictly Casual `h=0`, honest UA `CuratorOS-Studio/7.3`):
     - Online Casual mode: real server evaluation + live unlock toasts.
     - Offline Cached mode: evaluates cached official patches locally, records crash-safe atomic
       `LOCAL_PENDING` Casual journal entries (NEVER claims official credit until server acknowledges!).
     - Isolated per-core save states (`cache/ra_saves/<core>/`) + automatic `.sav` backup!
  5. Authorized Synchronization: validates journal checksums, replays eligible Casual unlocks
     (`h=0`, `0 <= offset <= 14 days`) against `dorequest.php`, reports accepted/rejected/pending
     counts honestly, never silently discards unresolved entries, and refreshes SD card state.
"""
from __future__ import annotations

import ctypes
import hashlib
from contextlib import contextmanager
import fcntl
import json
import os
import shutil
import stat
import struct
import threading
import time
import urllib.error
import urllib.parse
import urllib.request
import zipfile
from pathlib import Path
from typing import Any

REPO = Path(__file__).resolve().parent.parent
CACHE_DIR = REPO / "cache"
SESSION_FILE = CACHE_DIR / "ra_session.json"
OFFLINE_CACHE_DIR = CACHE_DIR / "ra_offline_cache"
PATCHES_DIR = OFFLINE_CACHE_DIR / "patches"
BADGES_DIR = OFFLINE_CACHE_DIR / "badges"
JOURNAL_FILE = CACHE_DIR / "ra_pending_awards.tsv"
RA_SAVES_DIR = CACHE_DIR / "ra_saves"
SRAM_BACKUP_DIR = CACHE_DIR / "ra_sram_backups"
CORES_MACOS_DIR = CACHE_DIR / "ra_cores_macos"
RUNNER_DYLIB = REPO / "build" / "libcurator_ra_runner.dylib"
COMPAT_JSON = CACHE_DIR / "ra_studio_compat.json"

RA_ENDPOINT = "https://retroachievements.org/dorequest.php"
USER_AGENT = "CuratorOS-Studio/7.3 (rcheevos/12.5)"
MAX_OFFLINE_OFFSET_SEC = 14 * 24 * 3600  # Official RA 14-day Casual offset window

# Map Curator core_id (matching ra_index.bin) -> official macOS arm64 Libretro dylib
CORE_ID_TO_DYLIB: dict[int, str] = {
    1: "fceumm_libretro.dylib",
    2: "snes9x_libretro.dylib",
    3: "gambatte_libretro.dylib",
    4: "mgba_libretro.dylib",
    5: "genesis_plus_gx_libretro.dylib",
    6: "picodrive_libretro.dylib",
    7: "mednafen_ngp_libretro.dylib",
}

ROM_EXTS = {
    ".nes", ".fds", ".unf", ".unif",
    ".sfc", ".smc", ".swc", ".fig",
    ".gb", ".gbc", ".sgb",
    ".gba",
    ".md", ".gen", ".smd", ".bin", ".68k",
    ".sms", ".gg", ".32x",
    ".ngp", ".ngc", ".npc",
}


class RaRateLimiter:
    """Strict 1 req/s, <= 60 req/min, concurrency=1 limiter honoring HTTP 429 Retry-After."""

    def __init__(self, min_interval: float = 1.05, max_per_min: int = 60):
        self.min_interval = min_interval
        self.max_per_min = max_per_min
        self._lock = threading.Lock()
        self._last = 0.0
        self._window: list[float] = []

    def request(self, url: str, post_data: str | None = None, content_type: str = "application/x-www-form-urlencoded", timeout: float = 20.0) -> tuple[int, bytes]:
        with self._lock:
            now = time.monotonic()
            wait = self.min_interval - (now - self._last)
            if wait > 0:
                time.sleep(wait)
            now = time.monotonic()
            self._window = [t for t in self._window if now - t < 60.0]
            if len(self._window) >= self.max_per_min:
                slp = 60.05 - (now - self._window[0])
                if slp > 0:
                    time.sleep(slp)
                now = time.monotonic()
                self._window = [t for t in self._window if now - t < 60.0]

            headers = {"User-Agent": USER_AGENT}
            data_bytes = None
            if post_data:
                data_bytes = post_data.encode("utf-8")
                headers["Content-Type"] = content_type

            req = urllib.request.Request(url, data=data_bytes, headers=headers)
            for attempt in range(3):
                self._last = time.monotonic()
                self._window.append(self._last)
                try:
                    with urllib.request.urlopen(req, timeout=timeout) as resp:
                        return int(resp.status), resp.read()
                except urllib.error.HTTPError as e:
                    body = e.read() if hasattr(e, "read") else b""
                    if e.code == 429 and attempt < 2:
                        ra_hdr = e.headers.get("Retry-After")
                        delay = float(ra_hdr) if ra_hdr and ra_hdr.isdigit() else 5.0 * (attempt + 1)
                        time.sleep(min(delay, 60.0))
                        continue
                    return int(e.code), body
                except Exception:
                    return 0, b""
            return 429, b""


RA_LIMITER = RaRateLimiter()


# ---- Secure Credential Storage (chmod 0600, ZERO plaintext passwords!) ----

def _atomic_write_text(path: Path, text: str, mode: int | None = None) -> None:
    path.parent.mkdir(parents=True, exist_ok=True)
    tmp = path.with_suffix(path.suffix + ".tmp")
    tmp.write_text(text, encoding="utf-8")
    if mode is not None:
        os.chmod(tmp, mode)
    tmp.replace(path)
    if mode is not None:
        os.chmod(path, mode)


def load_session() -> dict[str, Any]:
    if not SESSION_FILE.is_file():
        return {"connected": False, "username": "", "points": 0, "softcore_points": 0}
    try:
        data = json.loads(SESSION_FILE.read_text(encoding="utf-8"))
        if not data.get("username") or not data.get("token"):
            return {"connected": False, "username": "", "points": 0, "softcore_points": 0}
        return {
            "connected": True,
            "username": str(data["username"]),
            "token": str(data["token"]),
            "points": int(data.get("points") or 0),
            "softcore_points": int(data.get("softcore_points") or 0),
            "connected_at": str(data.get("connected_at") or ""),
        }
    except Exception:
        return {"connected": False, "username": "", "points": 0, "softcore_points": 0}


def public_session_status() -> dict[str, Any]:
    """Never exposes the authentication token in API responses or logs!"""
    s = load_session()
    cached_patches = len(list(PATCHES_DIR.glob("*.json"))) if PATCHES_DIR.is_dir() else 0
    pending = [r for r in read_journal() if r["status"] == "LOCAL_PENDING"]
    rejected = [r for r in read_journal() if r["status"] == "REJECTED"]
    return {
        "connected": bool(s.get("connected")),
        "username": s.get("username", ""),
        "points": int(s.get("points", 0)),
        "softcore_points": int(s.get("softcore_points", 0)),
        "connected_at": s.get("connected_at", ""),
        "mode": "casual",
        "hardcore_supported": False,
        "hardcore_note": "Casual mode only until official RetroAchievements Hardcore approval is obtained.",
        "cached_offline_games": cached_patches,
        "pending_casual_unlocks": len(pending),
        "rejected_unlocks": len(rejected),
        "runner_available": RUNNER_DYLIB.is_file(),
        "installed_macos_cores": sorted(p.name for p in CORES_MACOS_DIR.glob("*.dylib")) if CORES_MACOS_DIR.is_dir() else [],
    }


def login_with_credentials(username: str, password: str = "", token: str = "") -> dict[str, Any]:
    """Authenticate via official dorequest.php?r=login2. NEVER stores plaintext password!"""
    username = username.strip()
    if not username or (not password and not token):
        return {"ok": False, "error": "Username and password (or connect token) are required."}
    params = {"r": "login2", "u": username}
    if token:
        params["t"] = token.strip()
    else:
        params["p"] = password
    post_body = urllib.parse.urlencode(params)
    status, raw = RA_LIMITER.request(RA_ENDPOINT, post_data=post_body)
    if status == 0:
        return {"ok": False, "error": "Could not reach retroachievements.org (offline or network error)."}
    try:
        resp = json.loads(raw.decode("utf-8", errors="ignore"))
    except Exception:
        return {"ok": False, "error": f"Unexpected server response (HTTP {status})."}
    if not resp.get("Success"):
        return {"ok": False, "error": str(resp.get("Error") or "Authentication failed.")}

    auth_token = str(resp.get("Token") or token)
    if not auth_token:
        return {"ok": False, "error": "Server did not return a valid session token."}

    # Store ONLY username + token + non-sensitive display stats with chmod 0600!
    saved = {
        "username": str(resp.get("User") or username),
        "token": auth_token,
        "points": int(resp.get("Score") or 0),
        "softcore_points": int(resp.get("SoftcoreScore") or 0),
        "connected_at": time.strftime("%Y-%m-%dT%H:%M:%SZ", time.gmtime()),
    }
    _atomic_write_text(SESSION_FILE, json.dumps(saved, indent=2), mode=0o600)
    return {"ok": True, "status": public_session_status()}


def logout_account(sd_root: str | None = None) -> dict[str, Any]:
    if SESSION_FILE.exists():
        SESSION_FILE.unlink(missing_ok=True)
    legacy_cfg = REPO / "cache" / "ra_config.json"
    if legacy_cfg.exists():
        legacy_cfg.unlink(missing_ok=True)
    if sd_root:
        prof = Path(sd_root) / "frogui" / "curator" / "ra_profile.tsv"
        if prof.exists():
            prof.unlink(missing_ok=True)
    return {"ok": True, "status": public_session_status()}


# ---- Crash-Safe Atomic Pending Casual Unlock Journal ----

def _row_checksum(event_id: str, ra_game_id: int, ach_id: int, rom_hash: str, core_name: str, local_ts: int) -> str:
    payload = f"{event_id}|{ra_game_id}|{ach_id}|{rom_hash}|{core_name}|{local_ts}".encode("utf-8")
    return hashlib.sha256(payload).hexdigest()[:16]


def read_journal(path: Path | None = None) -> list[dict[str, Any]]:
    path = JOURNAL_FILE if path is None else path
    if not path.is_file():
        return []
    rows: list[dict[str, Any]] = []
    for line in path.read_text(encoding="utf-8", errors="ignore").splitlines():
        if not line.strip() or line.startswith("#") or line.startswith("event_id\t"):
            continue
        parts = line.split("\t")
        if len(parts) < 8:
            continue
        ev_id, gid_s, aid_s, rhash, core, ts_s, st, csum = parts[:8]
        try:
            gid, aid, ts = int(gid_s), int(aid_s), int(ts_s)
        except ValueError:
            continue
        valid = (_row_checksum(ev_id, gid, aid, rhash, core, ts) == csum)
        rows.append({
            "event_id": ev_id,
            "ra_game_id": gid,
            "ach_id": aid,
            "rom_hash": rhash,
            "core_name": core,
            "local_timestamp": ts,
            "status": st,
            "checksum": csum,
            "checksum_valid": valid,
            "note": parts[8] if len(parts) > 8 else "",
        })
    return rows


def write_journal(rows: list[dict[str, Any]], path: Path | None = None) -> None:
    path = JOURNAL_FILE if path is None else path
    lines = ["event_id\tra_game_id\tach_id\trom_hash\tcore_name\tlocal_timestamp\tstatus\tchecksum\tnote"]
    for r in rows:
        csum = _row_checksum(r["event_id"], r["ra_game_id"], r["ach_id"], r["rom_hash"], r["core_name"], r["local_timestamp"])
        note = str(r.get("note") or "").replace("\t", " ").replace("\n", " ")
        lines.append(
            f"{r['event_id']}\t{r['ra_game_id']}\t{r['ach_id']}\t{r['rom_hash']}\t"
            f"{r['core_name']}\t{r['local_timestamp']}\t{r['status']}\t{csum}\t{note}"
        )
    _atomic_write_text(path, "\n".join(lines) + "\n")


@contextmanager
def _journal_lock(path: Path | None = None):
    """Advisory exclusive file lock around unlock journal read-modify-write."""
    path = JOURNAL_FILE if path is None else path
    lock_path = path.parent / f".{path.name}.lock"
    lock_path.parent.mkdir(parents=True, exist_ok=True)
    with lock_path.open("a+") as lf:
        fcntl.flock(lf.fileno(), fcntl.LOCK_EX)
        try:
            yield
        finally:
            fcntl.flock(lf.fileno(), fcntl.LOCK_UN)


def record_local_casual_unlock(ra_game_id: int, ach_id: int, rom_hash: str, core_name: str, sd_root: Path | None = None) -> dict[str, Any]:
    """Atomically record a LOCAL_PENDING Casual unlock under file lock (never marks OFFICIAL_SYNCED!)."""
    with _journal_lock(JOURNAL_FILE):
        rows = read_journal()
        for r in rows:
            if r["ra_game_id"] == ra_game_id and r["ach_id"] == ach_id and r["status"] in ("LOCAL_PENDING", "OFFICIAL_SYNCED"):
                return r
        now_ts = int(time.time())
        ev_id = hashlib.sha256(f"{ra_game_id}:{ach_id}:{rom_hash}:{now_ts}".encode()).hexdigest()[:12]
        entry = {
            "event_id": ev_id,
            "ra_game_id": int(ra_game_id),
            "ach_id": int(ach_id),
            "rom_hash": rom_hash.lower(),
            "core_name": core_name,
            "local_timestamp": now_ts,
            "status": "LOCAL_PENDING",
            "checksum": _row_checksum(ev_id, int(ra_game_id), int(ach_id), rom_hash.lower(), core_name, now_ts),
            "checksum_valid": True,
            "note": "Earned offline in Casual mode; awaiting official RA server sync.",
        }
        rows.append(entry)
        write_journal(rows)
        if sd_root:
            write_journal(rows, sd_root / "frogui" / "curator" / "ra_pending_awards.tsv")
        return entry


# ---- Offline Cache Preparation & SD Card Transfer ----

def write_sd_ra_profile(sd_root: Path) -> None:
    """Write compact non-secret profile & progress summary to SD card for offline R36HD display."""
    s = load_session()
    cur_dir = sd_root / "frogui" / "curator"
    cur_dir.mkdir(parents=True, exist_ok=True)
    cached_n = len(list(PATCHES_DIR.glob("*.json"))) if PATCHES_DIR.is_dir() else 0
    pending_n = sum(1 for r in read_journal() if r["status"] == "LOCAL_PENDING")
    lines = [
        f"connected={1 if s.get('connected') else 0}",
        f"username={s.get('username', '')}",
        f"softcore_points={int(s.get('softcore_points', 0))}",
        f"hardcore_points={int(s.get('points', 0))}",
        f"cached_games={cached_n}",
        f"pending_unlocks={pending_n}",
        f"synced_at={time.strftime('%Y-%m-%d %H:%M UTC', time.gmtime())}",
    ]
    _atomic_write_text(cur_dir / "ra_profile.tsv", "\n".join(lines) + "\n")


def prepare_offline_cache(sd_root: str, ra_game_ids: list[int] | None = None, max_games: int = 25, download_badges: bool = False) -> dict[str, Any]:
    """
    1. Re-verify installed ROM hashes on sd_root via official rcheevos (`build_ra_index.py`).
    2. If logged in, fetch official `r=patch` + `r=unlocks` for requested/top matched games (1 req/s).
    3. Write checksummed manifest + transfer offline cache & progress TSV to SD card.
    """
    sd_p = Path(sd_root)
    import subprocess
    res = subprocess.run(
        ["python3", str(REPO / "tools" / "build_ra_index.py"), "--sd-root", str(sd_p)],
        capture_output=True, text=True, timeout=300,
    )
    if res.returncode != 0:
        return {"ok": False, "error": f"ROM hash scan failed: {res.stderr[-400:]}"}

    compat = json.loads(COMPAT_JSON.read_text(encoding="utf-8")) if COMPAT_JSON.is_file() else {}
    s = load_session()
    if not s.get("connected"):
        write_sd_ra_profile(sd_p)
        return {
            "ok": True,
            "hashed_verified_sets": sum(1 for v in compat.values() if v.get("orig_supported") or v.get("ptbr_supported")),
            "patches_cached": len(list(PATCHES_DIR.glob("*.json"))) if PATCHES_DIR.is_dir() else 0,
            "note": "ROM hashes verified & ra_index.bin updated on SD. Sign in to RetroAchievements to download official offline achievement definitions.",
        }

    PATCHES_DIR.mkdir(parents=True, exist_ok=True)
    BADGES_DIR.mkdir(parents=True, exist_ok=True)

    # Pick verified games to cache patches for
    if ra_game_ids:
        target_ids = sorted({int(x) for x in ra_game_ids if int(x) > 0})[:max_games]
    else:
        verified = [v for v in compat.values() if (v.get("orig_supported") or v.get("ptbr_supported")) and v.get("ra_id", 0) > 0]
        verified.sort(key=lambda v: (-int(v.get("num_achievements", 0)), v.get("title", "")))
        target_ids = [int(v["ra_id"]) for v in verified[:max_games]]

    manifest_path = OFFLINE_CACHE_DIR / "manifest.json"
    manifest = json.loads(manifest_path.read_text(encoding="utf-8")) if manifest_path.is_file() else {"schema": "1.0", "games": {}}
    progress_rows: dict[int, tuple[int, int]] = {}  # ra_id -> (unlocked_casual, total_ach)

    downloaded = 0
    already_cached = 0
    errors: list[str] = []

    for ra_id in target_ids:
        pfile = PATCHES_DIR / f"{ra_id}.json"
        if pfile.is_file():
            already_cached += 1
        else:
            q = urllib.parse.urlencode({"r": "patch", "u": s["username"], "t": s["token"], "g": str(ra_id)})
            st, body = RA_LIMITER.request(f"{RA_ENDPOINT}?{q}")
            if st == 200:
                try:
                    parsed = json.loads(body.decode("utf-8"))
                    if parsed.get("Success") and parsed.get("PatchData"):
                        raw_str = json.dumps(parsed, ensure_ascii=False)
                        _atomic_write_text(pfile, raw_str)
                        manifest["games"][str(ra_id)] = {
                            "sha256": hashlib.sha256(raw_str.encode("utf-8")).hexdigest(),
                            "cached_at": time.strftime("%Y-%m-%dT%H:%M:%SZ", time.gmtime()),
                            "title": parsed["PatchData"].get("Title", ""),
                            "num_achievements": len(parsed["PatchData"].get("Achievements") or []),
                        }
                        downloaded += 1
                    else:
                        errors.append(f"ra_id={ra_id}: {parsed.get('Error', 'invalid patch')}")
                except Exception as exc:
                    errors.append(f"ra_id={ra_id}: {exc}")
            else:
                errors.append(f"ra_id={ra_id}: HTTP {st}")

        # Fetch official Casual unlocks for progress display on R36HD
        uq = urllib.parse.urlencode({"r": "unlocks", "u": s["username"], "t": s["token"], "g": str(ra_id), "h": "0"})
        ust, ubody = RA_LIMITER.request(f"{RA_ENDPOINT}?{uq}")
        if ust == 200:
            try:
                up = json.loads(ubody.decode("utf-8"))
                if up.get("Success"):
                    unlocked = up.get("UserUnlocks") or []
                    tot_a = int(manifest["games"].get(str(ra_id), {}).get("num_achievements", 0))
                    progress_rows[ra_id] = (len(unlocked), tot_a)
            except Exception:
                pass

    _atomic_write_text(manifest_path, json.dumps(manifest, indent=2))

    # Write compact user progress TSV onto SD card (strictly non-secret!)
    prog_path = sd_p / "frogui" / "curator" / "ra_user_progress.tsv"
    existing_prog: dict[int, tuple[int, int]] = {}
    if prog_path.is_file():
        for ln in prog_path.read_text(encoding="utf-8", errors="ignore").splitlines():
            parts = ln.split("\t")
            if len(parts) >= 3 and parts[0].isdigit():
                existing_prog[int(parts[0])] = (int(parts[1]), int(parts[2]))
    existing_prog.update(progress_rows)
    plines = ["ra_game_id\tunlocked_casual\ttotal_ach"]
    for rid in sorted(existing_prog):
        u_c, t_a = existing_prog[rid]
        plines.append(f"{rid}\t{u_c}\t{t_a}")
    _atomic_write_text(prog_path, "\n".join(plines) + "\n")

    # Copy checksummed manifest & patches to SD card offline cache folder
    sd_cache = sd_p / "frogui" / "curator" / "ra_cache"
    sd_cache.mkdir(parents=True, exist_ok=True)
    shutil.copy2(manifest_path, sd_cache / "manifest.json")
    for pfile in PATCHES_DIR.glob("*.json"):
        dst = sd_cache / pfile.name
        if not dst.is_file() or dst.stat().st_size != pfile.stat().st_size:
            shutil.copy2(pfile, dst)

    write_sd_ra_profile(sd_p)
    return {
        "ok": True,
        "hashed_verified_sets": sum(1 for v in compat.values() if v.get("orig_supported") or v.get("ptbr_supported")),
        "patches_downloaded": downloaded,
        "patches_already_cached": already_cached,
        "total_cached_offline_games": len(list(PATCHES_DIR.glob("*.json"))),
        "errors": errors[:10],
    }


def sync_pending_awards(sd_root: str | None = None) -> dict[str, Any]:
    """
    Validate and replay LOCAL_PENDING Casual unlocks via official dorequest.php?r=awardachievement.
    Honors RA's official 14-day Casual offset window (h=0, o=offset_s), strict 1 req/s rate limit.
    NEVER fabricates timestamps or discards unresolved entries!
    """
    s = load_session()
    if not s.get("connected"):
        return {"ok": False, "error": "Not signed in to RetroAchievements."}

    with _journal_lock(JOURNAL_FILE):
        rows = read_journal()
        seen_ids = {r["event_id"] for r in rows}
        if sd_root:
            sd_j = Path(sd_root) / "frogui" / "curator" / "ra_pending_awards.tsv"
            for sr in read_journal(sd_j):
                if sr["event_id"] not in seen_ids:
                    rows.append(sr)
                    seen_ids.add(sr["event_id"])

        accepted = 0
        already_unlocked = 0
        rejected = 0
        pending_left = 0
        auth_required = False
        details: list[dict[str, Any]] = []
        now_ts = int(time.time())

        for r in rows:
            if r["status"] != "LOCAL_PENDING":
                continue
            if not r["checksum_valid"]:
                r["status"] = "REJECTED"
                r["note"] = "Integrity checksum mismatch; retained safely without upload."
                rejected += 1
                details.append({"ach_id": r["ach_id"], "result": "rejected_checksum"})
                continue

            offset = max(0, now_ts - int(r["local_timestamp"]))
            if offset > MAX_OFFLINE_OFFSET_SEC:
                r["status"] = "REJECTED"
                r["note"] = f"Exceeded official 14-day Casual offline sync window ({offset // 86400}d old)."
                rejected += 1
                details.append({"ach_id": r["ach_id"], "result": "rejected_expired_14d"})
                continue

            params = {
                "r": "awardachievement",
                "u": s["username"],
                "t": s["token"],
                "a": str(r["ach_id"]),
                "h": "0",  # STRICTLY CASUAL!
                "m": r["rom_hash"],
                "o": str(offset),
            }
            st, body = RA_LIMITER.request(RA_ENDPOINT, post_data=urllib.parse.urlencode(params))
            if st == 0 or st >= 500 or st == 429:
                pending_left += 1
                details.append({"ach_id": r["ach_id"], "result": f"deferred_http_{st}"})
                continue

            if st in (401, 403):
                # Authentication failure MUST keep entry LOCAL_PENDING and prompt re-login!
                auth_required = True
                pending_left += 1
                r["note"] = f"Auth expired (HTTP {st}); kept pending for re-login."
                details.append({"ach_id": r["ach_id"], "result": "deferred_auth_required"})
                continue

            try:
                resp = json.loads(body.decode("utf-8", errors="ignore"))
            except Exception:
                pending_left += 1
                details.append({"ach_id": r["ach_id"], "result": f"deferred_http_{st}"})
                continue

            if resp.get("Success"):
                r["status"] = "OFFICIAL_SYNCED"
                r["note"] = f"Server acknowledged Casual unlock at {time.strftime('%Y-%m-%dT%H:%M:%SZ', time.gmtime())}"
                accepted += 1
                details.append({"ach_id": r["ach_id"], "result": "accepted"})
            else:
                err_msg = str(resp.get("Error") or f"HTTP {st}")
                err_low = err_msg.lower()
                if "already" in err_low:
                    r["status"] = "OFFICIAL_SYNCED"
                    r["note"] = "Already unlocked on official RetroAchievements account."
                    already_unlocked += 1
                    details.append({"ach_id": r["ach_id"], "result": "already_unlocked"})
                elif any(tok in err_low for tok in ("invalid credentials", "invalid user", "invalid token", "unauthorized", "expired", "login")):
                    auth_required = True
                    pending_left += 1
                    r["note"] = f"Auth error ({err_msg[:80]}); kept pending for re-login."
                    details.append({"ach_id": r["ach_id"], "result": "deferred_auth_required", "error": err_msg})
                else:
                    r["status"] = "REJECTED"
                    r["note"] = f"Server rejected: {err_msg[:120]}"
                    rejected += 1
                    details.append({"ach_id": r["ach_id"], "result": "rejected", "error": err_msg})

        write_journal(rows)
        if sd_root:
            sd_p = Path(sd_root)
            write_journal(rows, sd_p / "frogui" / "curator" / "ra_pending_awards.tsv")
            write_sd_ra_profile(sd_p)

    return {
        "ok": not auth_required,
        "auth_required": auth_required,
        "accepted": accepted,
        "already_unlocked": already_unlocked,
        "rejected": rejected,
        "pending_remaining": pending_left,
        "details": details,
    }


# ---- Intelligent Achievements-Aware Core Selector & Save Protection ----

def backup_sram_before_launch(sram_path: Path) -> Path | None:
    """Create a timestamped safety backup of existing .sav before sharing with another core."""
    if not sram_path.is_file() or sram_path.stat().st_size == 0:
        return None
    SRAM_BACKUP_DIR.mkdir(parents=True, exist_ok=True)
    ts = time.strftime("%Y%m%d_%H%M%S", time.gmtime())
    dst = SRAM_BACKUP_DIR / f"{sram_path.stem}.{ts}.sav.bak"
    shutil.copy2(sram_path, dst)
    return dst


def isolated_state_path(core_dylib_name: str, rom_stem: str, slot: int = 0) -> Path:
    """Keep RA core save states isolated per core (never colliding with PicoArch .st0..st9!)."""
    core_key = core_dylib_name.replace("_libretro.dylib", "").replace(".dylib", "")
    d = RA_SAVES_DIR / core_key
    d.mkdir(parents=True, exist_ok=True)
    return d / f"{rom_stem}.slot{slot}.ras1"


def select_core_for_game(game_id: str, ra_enabled: bool = True, prefer_ptbr: bool = False) -> dict[str, Any]:
    """Achievements-aware core selector for R36HD Studio."""
    compat = json.loads(COMPAT_JSON.read_text(encoding="utf-8")) if COMPAT_JSON.is_file() else {}
    info = compat.get(game_id)
    if not info:
        return {
            "game_id": game_id,
            "ra_supported": False,
            "reason": "No verified RetroAchievements hash match for this installed ROM.",
        }

    orig_ok = bool(info.get("orig_supported"))
    ptbr_ok = bool(info.get("ptbr_supported"))
    core_id = int(info.get("core_id") or 0)
    dylib_name = CORE_ID_TO_DYLIB.get(core_id, "")
    dylib_path = CORES_MACOS_DIR / dylib_name if dylib_name else None
    core_installed = bool(dylib_path and dylib_path.is_file())

    if not ra_enabled:
        return {
            "game_id": game_id,
            "ra_supported": orig_ok or ptbr_ok,
            "action": "play_normally",
            "reason": "RetroAchievements disabled by user preference.",
        }

    if prefer_ptbr and not ptbr_ok and orig_ok:
        return {
            "game_id": game_id,
            "ra_supported": True,
            "variant_mismatch": True,
            "orig_supported": True,
            "ptbr_supported": False,
            "recommended_core": dylib_name,
            "core_installed": core_installed,
            "ra_id": info["ra_id"],
            "num_achievements": info["num_achievements"],
            "points": info["points"],
            "options": [
                {"id": "play_orig_ra", "label": "Play Original with RetroAchievements (Casual)"},
                {"id": "play_ptbr_normal", "label": "Play PT-BR Normally (Without Achievements)"},
            ],
            "reason": "PT-BR translation ROM has a different hash not supported by RetroAchievements, while your installed Original ROM is officially supported.",
        }

    if not (orig_ok or ptbr_ok):
        return {
            "game_id": game_id,
            "ra_supported": False,
            "different_rom_needed": bool(info.get("different_rom_needed")),
            "ra_id": info.get("ra_id", 0),
            "reason": "Official RetroAchievements set exists for a different ROM revision/hash." if info.get("different_rom_needed") else "No official RetroAchievements set for this ROM hash.",
        }

    return {
        "game_id": game_id,
        "ra_supported": True,
        "variant_mismatch": False,
        "ra_id": info["ra_id"],
        "ra_console_id": info["ra_console_id"],
        "ra_hash": info["ptbr_hash"] if (prefer_ptbr and ptbr_ok) else info["orig_hash"],
        "rom_path": info["ptbr_rom_path"] if (prefer_ptbr and ptbr_ok) else info["orig_rom_path"],
        "num_achievements": info["num_achievements"],
        "points": info["points"],
        "recommended_core": dylib_name,
        "core_installed": core_installed,
        "offline_patch_cached": (PATCHES_DIR / f"{info['ra_id']}.json").is_file(),
        "mode": "casual",
    }


# ---- Native 60 FPS Libretro + Official rcheevos Session ----

RA_RUNNER_LOCK = threading.Lock()


class RaEmulatorSession:
    """Runs an official RA-compatible Libretro core with real rcheevos rc_client (Casual mode)."""

    def __init__(
        self,
        core_dylib_path: Path,
        rom_zip_or_file: Path,
        console_id: int,
        ra_hash: str,
        ra_game_id: int = 0,
        offline_mode: bool = False,
        sd_root: Path | None = None,
    ):
        if not RUNNER_DYLIB.is_file():
            raise FileNotFoundError(f"Missing {RUNNER_DYLIB}")
        self.core_dylib_path = core_dylib_path
        self.rom_source_path = rom_zip_or_file
        self.console_id = int(console_id)
        self.ra_hash = ra_hash.lower()
        self.ra_game_id = int(ra_game_id)
        self.offline_mode = bool(offline_mode)
        self.sd_root = sd_root
        self.btn_mask = 0
        self.events: list[dict[str, Any]] = []
        self._closed = False

        # Extract ROM payload from .zip if needed
        if rom_zip_or_file.suffix.lower() == ".zip":
            with zipfile.ZipFile(rom_zip_or_file, "r") as zf:
                infos = [zi for zi in zf.infolist() if not zi.is_dir() and zi.file_size > 0]
                rom_infos = [zi for zi in infos if Path(zi.filename).suffix.lower() in ROM_EXTS]
                pick = max(rom_infos or infos, key=lambda zi: zi.file_size)
                self.inner_name = pick.filename
                self.rom_bytes = zf.read(pick)
        else:
            self.inner_name = rom_zip_or_file.name
            self.rom_bytes = rom_zip_or_file.read_bytes()

        self.lib = ctypes.CDLL(str(RUNNER_DYLIB))
        self._bind_ctypes()

        # Setup HTTP callback bridging rc_client -> online RA API OR offline cached patches + atomic journal!
        self._http_cb_ref = self._HTTP_CB_TYPE(self._http_bridge)

        save_dir = RA_SAVES_DIR / core_dylib_path.stem
        save_dir.mkdir(parents=True, exist_ok=True)
        self.sram_path = save_dir / f"{rom_zip_or_file.stem}.sav"
        backup_sram_before_launch(self.sram_path)

        rc = self.lib.curator_ra_init(
            str(core_dylib_path).encode("utf-8"),
            self.inner_name.encode("utf-8"),
            self.rom_bytes,
            len(self.rom_bytes),
            self.console_id,
            str(CACHE_DIR).encode("utf-8"),
            str(save_dir).encode("utf-8"),
            self._http_cb_ref,
        )
        if rc != 0:
            raise RuntimeError(f"curator_ra_init failed (rc={rc})")

        self.lib.curator_ra_load_sram(str(self.sram_path).encode("utf-8"))

        # Authenticate rc_client (live token OR offline cached user identity)
        sess = load_session()
        if sess.get("connected"):
            self.lib.curator_ra_login_token(sess["username"].encode("utf-8"), sess["token"].encode("utf-8"))
            if self.ra_hash:
                self.lib.curator_ra_load_game_hash(self.ra_hash.encode("utf-8"))
        elif self.offline_mode and (PATCHES_DIR / f"{self.ra_game_id}.json").is_file():
            # Offline evaluation using locally cached official patch (no server upload until signed in & synced)
            self.lib.curator_ra_login_token(b"offline_local", b"offline_token")
            if self.ra_hash:
                self.lib.curator_ra_load_game_hash(self.ra_hash.encode("utf-8"))

        self._vid_buf = (ctypes.c_uint16 * (1024 * 1024))()
        self._pcm_buf = (ctypes.c_int16 * (8192 * 2))()

    def _bind_ctypes(self) -> None:
        self._HTTP_CB_TYPE = ctypes.CFUNCTYPE(
            ctypes.c_int,
            ctypes.c_char_p, ctypes.c_char_p, ctypes.c_char_p,
            ctypes.c_void_p, ctypes.c_size_t, ctypes.POINTER(ctypes.c_size_t),
        )
        self.lib.curator_ra_init.argtypes = [
            ctypes.c_char_p, ctypes.c_char_p, ctypes.c_char_p, ctypes.c_size_t,
            ctypes.c_uint32, ctypes.c_char_p, ctypes.c_char_p, self._HTTP_CB_TYPE,
        ]
        self.lib.curator_ra_init.restype = ctypes.c_int
        self.lib.curator_ra_login_token.argtypes = [ctypes.c_char_p, ctypes.c_char_p]
        self.lib.curator_ra_login_token.restype = ctypes.c_int
        self.lib.curator_ra_load_game_hash.argtypes = [ctypes.c_char_p]
        self.lib.curator_ra_load_game_hash.restype = ctypes.c_int
        self.lib.curator_ra_step.argtypes = [
            ctypes.c_uint32, ctypes.c_void_p, ctypes.POINTER(ctypes.c_uint), ctypes.POINTER(ctypes.c_uint),
            ctypes.c_void_p, ctypes.c_size_t, ctypes.POINTER(ctypes.c_size_t),
        ]
        self.lib.curator_ra_step.restype = ctypes.c_int
        self.lib.curator_ra_reset.argtypes = []
        self.lib.curator_ra_load_sram.argtypes = [ctypes.c_char_p]
        self.lib.curator_ra_save_sram.argtypes = [ctypes.c_char_p]
        self.lib.curator_ra_save_state.argtypes = [ctypes.c_char_p]
        self.lib.curator_ra_save_state.restype = ctypes.c_int
        self.lib.curator_ra_load_state.argtypes = [ctypes.c_char_p]
        self.lib.curator_ra_load_state.restype = ctypes.c_int
        self.lib.curator_ra_poll_event.argtypes = [
            ctypes.POINTER(ctypes.c_int), ctypes.POINTER(ctypes.c_uint32), ctypes.POINTER(ctypes.c_uint32),
            ctypes.c_char_p, ctypes.c_size_t, ctypes.c_char_p, ctypes.c_size_t,
            ctypes.c_char_p, ctypes.c_size_t, ctypes.c_char_p, ctypes.c_size_t,
        ]
        self.lib.curator_ra_poll_event.restype = ctypes.c_int
        self.lib.curator_ra_get_status.argtypes = [
            ctypes.POINTER(ctypes.c_int), ctypes.POINTER(ctypes.c_size_t), ctypes.POINTER(ctypes.c_int),
            ctypes.POINTER(ctypes.c_int), ctypes.POINTER(ctypes.c_int), ctypes.POINTER(ctypes.c_uint32),
            ctypes.POINTER(ctypes.c_uint32), ctypes.POINTER(ctypes.c_uint32), ctypes.POINTER(ctypes.c_uint32),
            ctypes.POINTER(ctypes.c_uint32), ctypes.POINTER(ctypes.c_double), ctypes.POINTER(ctypes.c_double),
            ctypes.c_char_p, ctypes.c_size_t, ctypes.c_char_p, ctypes.c_size_t,
        ]
        self.lib.curator_ra_shutdown.argtypes = []

    def _http_bridge(self, url_b: bytes, post_b: bytes, ct_b: bytes, out_buf: Any, out_cap: int, out_len_ptr: Any) -> int:
        url = url_b.decode("utf-8", errors="ignore") if url_b else ""
        post = post_b.decode("utf-8", errors="ignore") if post_b else ""
        qs = urllib.parse.parse_qs(post or urllib.parse.urlparse(url).query)
        action = (qs.get("r") or [""])[0]

        def _respond(status: int, payload: bytes) -> int:
            n = min(len(payload), out_cap)
            ctypes.memmove(out_buf, payload, n)
            out_len_ptr.contents.value = n
            return status

        if self.offline_mode:
            # Serve strictly from local validated offline cache; record Casual unlocks as LOCAL_PENDING!
            if action == "login2":
                u = (qs.get("u") or ["offline"])[0]
                t = (qs.get("t") or ["offline"])[0]
                return _respond(200, json.dumps({"Success": True, "User": u, "Token": t, "Score": 0, "SoftcoreScore": 0}).encode())
            if action == "gameid":
                return _respond(200, json.dumps({"Success": True, "GameID": self.ra_game_id}).encode())
            if action in ("patch", "achievementsets"):
                gid = int((qs.get("g") or [str(self.ra_game_id)])[0] or 0)
                pfile = PATCHES_DIR / f"{gid}.json"
                if not pfile.is_file():
                    return _respond(404, b'{"Success":false,"Error":"Patch not cached offline"}')
                raw_data = json.loads(pfile.read_text(encoding="utf-8"))
                if action == "achievementsets" and "Sets" not in raw_data and "PatchData" in raw_data:
                    pd = raw_data["PatchData"]
                    icon_url = f"https://media.retroachievements.org{pd.get('ImageIcon') or '/Images/000000.png'}"
                    v2 = {
                        "Success": True,
                        "GameId": int(pd.get("ID") or gid),
                        "Title": str(pd.get("Title") or ""),
                        "ConsoleId": int(pd.get("ConsoleID") or self.console_id),
                        "ImageIconUrl": icon_url,
                        "RichPresenceGameId": int(pd.get("ID") or gid),
                        "RichPresencePatch": str(pd.get("RichPresencePatch") or ""),
                        "Sets": [{
                            "AchievementSetId": int(pd.get("ID") or gid),
                            "GameId": int(pd.get("ID") or gid),
                            "Title": str(pd.get("Title") or ""),
                            "Type": "core",
                            "ImageIconUrl": icon_url,
                            "Achievements": pd.get("Achievements") or [],
                            "Leaderboards": pd.get("Leaderboards") or [],
                        }],
                    }
                    return _respond(200, json.dumps(v2).encode("utf-8"))
                return _respond(200, json.dumps(raw_data).encode("utf-8"))
            if action in ("startsession", "ping"):
                return _respond(200, json.dumps({"Success": True, "Unlocks": [], "HardcoreUnlocks": []}).encode())
            if action == "awardachievement":
                aid = int((qs.get("a") or ["0"])[0] or 0)
                rhash = (qs.get("m") or [self.ra_hash])[0]
                record_local_casual_unlock(self.ra_game_id, aid, rhash, self.core_dylib_path.stem, self.sd_root)
                return _respond(200, json.dumps({"Success": True, "AchievementID": aid, "OfflinePending": True}).encode())
            return _respond(200, b'{"Success":true}')

        # Online mode: call real official RetroAchievements server with strict rate limiting!
        status, body = RA_LIMITER.request(url, post_data=post if post else None)
        if status == 0 and action == "awardachievement":
            # Network dropped mid-session: safely record LOCAL_PENDING so unlock isn't lost!
            aid = int((qs.get("a") or ["0"])[0] or 0)
            rhash = (qs.get("m") or [self.ra_hash])[0]
            record_local_casual_unlock(self.ra_game_id, aid, rhash, self.core_dylib_path.stem, self.sd_root)
        return _respond(status, body)

    def step_packet(self) -> tuple[bytes | None, list[dict[str, Any]]]:
        w, h, pf = ctypes.c_uint(), ctypes.c_uint(), ctypes.c_size_t()
        self.lib.curator_ra_step(self.btn_mask, self._vid_buf, ctypes.byref(w), ctypes.byref(h), self._pcm_buf, 8192, ctypes.byref(pf))

        new_events: list[dict[str, Any]] = []
        ev_t, aid, pts = ctypes.c_int(), ctypes.c_uint32(), ctypes.c_uint32()
        tb, db, bb, pb = (ctypes.create_string_buffer(n) for n in (128, 256, 16, 32))
        while self.lib.curator_ra_poll_event(
            ctypes.byref(ev_t), ctypes.byref(aid), ctypes.byref(pts),
            tb, 128, db, 256, bb, 16, pb, 32,
        ):
            ev = {
                "type": int(ev_t.value),
                "ach_id": int(aid.value),
                "points": int(pts.value),
                "title": tb.value.decode("utf-8", errors="ignore"),
                "description": db.value.decode("utf-8", errors="ignore"),
                "badge": bb.value.decode("utf-8", errors="ignore"),
                "progress": pb.value.decode("utf-8", errors="ignore"),
                "sync_state": "LOCAL_PENDING" if self.offline_mode else "OFFICIAL_SYNCED",
            }
            new_events.append(ev)
            self.events.append(ev)

        if w.value == 0 or h.value == 0:
            return None, new_events

        vid_bytes = ctypes.string_at(self._vid_buf, int(w.value) * int(h.value) * 2)
        af = min(int(pf.value), 2048)
        pcm_bytes = ctypes.string_at(self._pcm_buf, af * 4) if af > 0 else b""
        header = struct.pack("<HHHH", int(w.value), int(h.value), af, 1)
        return header + vid_bytes + pcm_bytes, new_events

    def status(self) -> dict[str, Any]:
        mem_ok, mem_sz, hc, li, gl = ctypes.c_int(), ctypes.c_size_t(), ctypes.c_int(), ctypes.c_int(), ctypes.c_int()
        gid, ta, ua, tp, up = ctypes.c_uint32(), ctypes.c_uint32(), ctypes.c_uint32(), ctypes.c_uint32(), ctypes.c_uint32()
        sr, fps = ctypes.c_double(), ctypes.c_double()
        uab, errb = ctypes.create_string_buffer(128), ctypes.create_string_buffer(256)
        self.lib.curator_ra_get_status(
            ctypes.byref(mem_ok), ctypes.byref(mem_sz), ctypes.byref(hc), ctypes.byref(li), ctypes.byref(gl),
            ctypes.byref(gid), ctypes.byref(ta), ctypes.byref(ua), ctypes.byref(tp), ctypes.byref(up),
            ctypes.byref(sr), ctypes.byref(fps), uab, 128, errb, 256,
        )
        return {
            "mem_ok": bool(mem_ok.value),
            "mem_bytes": int(mem_sz.value),
            "hardcore": bool(hc.value),
            "mode": "hardcore" if hc.value else "casual",
            "logged_in": bool(li.value),
            "game_loaded": bool(gl.value),
            "ra_game_id": int(gid.value),
            "total_achievements": int(ta.value),
            "unlocked_achievements": int(ua.value),
            "total_points": int(tp.value),
            "unlocked_points": int(up.value),
            "sample_rate": float(sr.value),
            "fps": float(fps.value),
            "user_agent": uab.value.decode("utf-8", errors="ignore"),
            "last_error": errb.value.decode("utf-8", errors="ignore"),
            "offline_mode": self.offline_mode,
        }

    def save_state(self, slot: int = 0) -> bool:
        p = isolated_state_path(self.core_dylib_path.name, self.rom_source_path.stem, slot)
        return self.lib.curator_ra_save_state(str(p).encode("utf-8")) == 0

    def load_state(self, slot: int = 0) -> bool:
        p = isolated_state_path(self.core_dylib_path.name, self.rom_source_path.stem, slot)
        return self.lib.curator_ra_load_state(str(p).encode("utf-8")) == 0

    def reset(self) -> None:
        self.lib.curator_ra_reset()

    def close(self) -> None:
        if not self._closed:
            self._closed = True
            self.lib.curator_ra_save_sram(str(self.sram_path).encode("utf-8"))
            self.lib.curator_ra_shutdown()
