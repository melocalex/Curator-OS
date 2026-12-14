"""Live 60 FPS Libretro host bridge (Native Apps + REAL TreeFrogUI) & RFC 6455 WebSocket."""
from __future__ import annotations

import base64
import ctypes
import hashlib
import json
import os
import re
import socket
import struct
import threading
import time
from pathlib import Path
from typing import Any

from studio.builder import list_apps, sanitize_id
from studio.systems import resolve_system

WS_GUID = "258EAFA5-E914-47DA-95CA-C5AB0DC85B11"
FROGUI_DYLIB = Path(__file__).resolve().parent.parent / "build" / "frogui_real.dylib"
SD_SYMLINK = Path("/tmp/r36hd_sd")

# Keep a lock around FrogUI since it has static C globals (single instance at a time)
FROGUI_LOCK = threading.Lock()


class EmulatorSession:
    """Runs a compiled macOS .dylib R36HD studio app at 60 FPS with audio + gamepad bitmask."""

    def __init__(self, dylib_path: str):
        self.dylib_path = dylib_path
        self.lib = ctypes.CDLL(dylib_path)
        self.lib.retro_init.argtypes = []
        self.lib.retro_init.restype = None
        self.lib.r36_host_width.argtypes = []
        self.lib.r36_host_width.restype = ctypes.c_int
        self.lib.r36_host_height.argtypes = []
        self.lib.r36_host_height.restype = ctypes.c_int
        self.lib.r36_host_audio_frames.argtypes = []
        self.lib.r36_host_audio_frames.restype = ctypes.c_int
        self.lib.r36_host_step.argtypes = [
            ctypes.c_uint32,
            ctypes.POINTER(ctypes.c_uint8),
            ctypes.POINTER(ctypes.c_int16),
        ]
        self.lib.r36_host_step.restype = None

        self.lib.retro_init()
        self.width = self.lib.r36_host_width()
        self.height = self.lib.r36_host_height()
        self.audio_frames = self.lib.r36_host_audio_frames()
        self._rgba = (ctypes.c_uint8 * (self.width * self.height * 4))()
        self._audio = (ctypes.c_int16 * (self.audio_frames * 2))()
        self._lock = threading.Lock()
        self.btn_mask = 0

    def reset(self) -> None:
        with self._lock:
            self.lib.retro_init()

    def step_packet(self) -> bytes:
        """Advance 1 frame: <HHHB (w, h, audio_frames, fmt=0 RGBA) + RGBA + PCM16 stereo."""
        with self._lock:
            self.lib.r36_host_step(ctypes.c_uint32(self.btn_mask), self._rgba, self._audio)
            header = struct.pack("<HHHH", self.width, self.height, self.audio_frames, 0)
            return header + bytes(self._rgba) + bytes(self._audio)


class RealFrogUISession:
    """Runs the REAL compiled tzubertowski/FrogUI (r36sx) at 640x480 reading live SD card!"""

    def __init__(self, sd_root: str):
        self.sd_root = sd_root
        # Point /tmp/r36hd_sd symlink at the selected SD root
        if SD_SYMLINK.is_symlink() or SD_SYMLINK.exists():
            SD_SYMLINK.unlink()
        SD_SYMLINK.symlink_to(sd_root)

        # Clear any stale launch file before booting FrogUI
        launch_file = Path(sd_root) / "cubegm" / "frogui_launch.txt"
        if launch_file.exists():
            launch_file.unlink(missing_ok=True)

        self.btn_mask = 0
        self.shutdown_requested = False
        self.last_w = 640
        self.last_h = 480
        self.last_rgb565: bytes | None = None
        self._pcm_buf = bytearray()

        self.lib = ctypes.CDLL(str(FROGUI_DYLIB))

        ENV_CB = ctypes.CFUNCTYPE(ctypes.c_bool, ctypes.c_uint, ctypes.c_void_p)
        VID_CB = ctypes.CFUNCTYPE(None, ctypes.c_void_p, ctypes.c_uint, ctypes.c_uint, ctypes.c_size_t)
        AUD_CB = ctypes.CFUNCTYPE(None, ctypes.c_int16, ctypes.c_int16)
        AUDB_CB = ctypes.CFUNCTYPE(ctypes.c_size_t, ctypes.POINTER(ctypes.c_int16), ctypes.c_size_t)
        INP_POLL = ctypes.CFUNCTYPE(None)
        INP_STATE = ctypes.CFUNCTYPE(ctypes.c_int16, ctypes.c_uint, ctypes.c_uint, ctypes.c_uint, ctypes.c_uint)

        def _env_cb(cmd: int, data: Any) -> bool:
            if cmd == 10:  # SET_PIXEL_FORMAT
                return True
            if cmd == 13:  # SHUTDOWN
                self.shutdown_requested = True
                return True
            return False

        def _vid_cb(data: Any, width: int, height: int, pitch: int) -> None:
            if not data:
                return
            self.last_w = width
            self.last_h = height
            row_bytes = width * 2
            if pitch == row_bytes:
                self.last_rgb565 = ctypes.string_at(data, height * row_bytes)
            else:
                raw = ctypes.string_at(data, height * pitch)
                out = bytearray(height * row_bytes)
                for y in range(height):
                    out[y * row_bytes : (y + 1) * row_bytes] = raw[y * pitch : y * pitch + row_bytes]
                self.last_rgb565 = bytes(out)

        def _aud_cb(l: int, r: int) -> None:
            pass

        def _audb_cb(d: Any, f: int) -> int:
            if d and f > 0:
                self._pcm_buf.extend(ctypes.string_at(d, f * 4))
            return f

        def _inp_poll() -> None:
            pass

        def _inp_state(port: int, dev: int, idx: int, bid: int) -> int:
            if port != 0:
                return 0
            return 1 if (self.btn_mask & (1 << bid)) else 0

        # Keep strong references to ctypes callbacks
        self._cbs = (
            ENV_CB(_env_cb),
            VID_CB(_vid_cb),
            AUD_CB(_aud_cb),
            AUDB_CB(_audb_cb),
            INP_POLL(_inp_poll),
            INP_STATE(_inp_state),
        )
        self.lib.retro_set_environment(self._cbs[0])
        self.lib.retro_set_video_refresh(self._cbs[1])
        self.lib.retro_set_audio_sample(self._cbs[2])
        self.lib.retro_set_audio_sample_batch(self._cbs[3])
        self.lib.retro_set_input_poll(self._cbs[4])
        self.lib.retro_set_input_state(self._cbs[5])
        self.lib.retro_init()
        self.lib.retro_load_game(None)
        self._click_fn = getattr(self.lib, "curator_handle_click", None)
        if self._click_fn is not None:
            self._click_fn.argtypes = [ctypes.c_int, ctypes.c_int]
            self._click_fn.restype = ctypes.c_int

    def handle_click(self, x: int, y: int) -> int:
        if self._click_fn is not None:
            return int(self._click_fn(ctypes.c_int(x), ctypes.c_int(y)))
        return 0

    def reset(self) -> None:
        self.shutdown_requested = False
        self.lib.retro_deinit()
        self.lib.retro_init()
        self.lib.retro_load_game(None)
        self._click_fn = getattr(self.lib, "curator_handle_click", None)
        if self._click_fn is not None:
            self._click_fn.argtypes = [ctypes.c_int, ctypes.c_int]
            self._click_fn.restype = ctypes.c_int

    def handle_click(self, x: int, y: int) -> int:
        if self._click_fn is not None:
            return int(self._click_fn(ctypes.c_int(x), ctypes.c_int(y)))
        return 0

    def step_packet(self) -> bytes | None:
        self._pcm_buf.clear()
        self.lib.retro_run()
        if not self.last_rgb565:
            return None
        audio_frames = len(self._pcm_buf) // 4
        if audio_frames > 2048:
            audio_frames = 2048
            pcm = bytes(self._pcm_buf[: audio_frames * 4])
        else:
            pcm = bytes(self._pcm_buf)
        # fmt=1 means raw RGB565 + stereo PCM16 audio
        header = struct.pack("<HHHH", self.last_w, self.last_h, audio_frames, 1)
        return header + self.last_rgb565 + pcm

    def read_launch_request(self) -> dict[str, Any] | None:
        launch_file = Path(self.sd_root) / "cubegm" / "frogui_launch.txt"
        if not launch_file.is_file():
            return None
        lines = [l.strip() for l in launch_file.read_text("utf-8", errors="ignore").splitlines() if l.strip()]
        launch_file.unlink(missing_ok=True)
        if not lines:
            return None

        # Resolve /tmp/r36hd_sd AND /mnt/sdcard back to real sd_root path
        def _real(p: str) -> str:
            return p.replace("/tmp/r36hd_sd", self.sd_root).replace("/mnt/sdcard", self.sd_root)

        studio_apps = {a["id"]: a for a in list_apps()}
        studio_by_name = {a["name"].lower(): a["id"] for a in studio_apps.values()}

        if lines[0] == "standalone" and len(lines) >= 2:
            bin_path = _real(lines[1])
            arg_path = _real(lines[2]) if len(lines) >= 3 else ""
            target = arg_path or bin_path
            # Check if it's a Port launcher (.sh)
            if target.endswith(".sh") or bin_path.endswith(".sh"):
                sh_path = Path(target if target.endswith(".sh") else bin_path)
                name = sh_path.stem
                sub_id = sanitize_id(name)
                try:
                    m = re.search(r"/roms/ports/([^/\s]+)/run\.sh", sh_path.read_text("utf-8", errors="ignore"))
                    if m:
                        sub_id = m.group(1)
                except Exception:
                    pass
                native_id = sub_id if sub_id in studio_apps else studio_by_name.get(name.lower())
                if native_id:
                    return {"type": "native", "app_id": native_id, "name": name}
                return {"type": "unsupported_port", "name": name, "path": str(sh_path)}
            return {"type": "unsupported_app", "name": Path(target).name, "path": target}

        if len(lines) >= 2:
            core_path = _real(lines[0])
            rom_path = _real(lines[1])
            rp = Path(rom_path)
            folder = rp.parent.name
            sys_def = resolve_system(folder)
            return {
                "type": "rom",
                "rom_path": rom_path,
                "folder": folder,
                "system_id": sys_def.id if sys_def else "snes",
                "title": rp.stem,
                "core_path": core_path,
            }
        return None

    def close(self) -> None:
        try:
            self.lib.retro_deinit()
        except Exception:
            pass


def ws_accept_key(sec_ws_key: str) -> str:
    h = hashlib.sha1((sec_ws_key.strip() + WS_GUID).encode("ascii")).digest()
    return base64.b64encode(h).decode("ascii")


def ws_send_frame(sock: Any, payload: bytes, opcode: int = 2) -> None:
    n = len(payload)
    if n < 126:
        hdr = bytes([0x80 | opcode, n])
    elif n < 65536:
        hdr = struct.pack("!BBH", 0x80 | opcode, 126, n)
    else:
        hdr = struct.pack("!BBQ", 0x80 | opcode, 127, n)
    sock.sendall(hdr + payload)


def _recv_exact(sock: Any, n: int) -> bytes | None:
    buf = bytearray()
    while len(buf) < n:
        chunk = sock.recv(n - len(buf))
        if not chunk:
            return None
        buf.extend(chunk)
    return bytes(buf)


def ws_recv_frame(sock: Any) -> tuple[int, bytes] | None:
    hdr = _recv_exact(sock, 2)
    if not hdr:
        return None
    b1, b2 = hdr[0], hdr[1]
    opcode = b1 & 0x0F
    masked = bool(b2 & 0x80)
    plen = b2 & 0x7F
    if plen == 126:
        ext = _recv_exact(sock, 2)
        if not ext:
            return None
        plen = struct.unpack("!H", ext)[0]
    elif plen == 127:
        ext = _recv_exact(sock, 8)
        if not ext:
            return None
        plen = struct.unpack("!Q", ext)[0]
    mask = _recv_exact(sock, 4) if masked else b""
    data = _recv_exact(sock, plen) if plen else b""
    if data is None:
        return None
    if masked and mask:
        data = bytes(b ^ mask[i & 3] for i, b in enumerate(data))
    return opcode, data


def run_ws_emulator_loop(sock: Any, session: EmulatorSession) -> None:
    """Stream 60 FPS video+audio frames for a native C app."""
    stop = threading.Event()

    def _reader():
        try:
            while not stop.is_set():
                frame = ws_recv_frame(sock)
                if frame is None:
                    break
                op, data = frame
                if op == 8:
                    break
                elif op == 9:
                    ws_send_frame(sock, data, opcode=10)
                elif op in (1, 2):
                    txt = data.decode("utf-8", errors="ignore").strip()
                    if txt == "reset":
                        session.reset()
                    elif txt.startswith("btn:"):
                        try:
                            session.btn_mask = int(txt[4:])
                        except ValueError:
                            pass
        except Exception:
            pass
        finally:
            stop.set()

    threading.Thread(target=_reader, daemon=True).start()

    target_dt = 1.0 / 60.0
    next_t = time.perf_counter()
    try:
        while not stop.is_set():
            pkt = session.step_packet()
            ws_send_frame(sock, pkt, opcode=2)
            next_t += target_dt
            sleep_s = next_t - time.perf_counter()
            if sleep_s > 0:
                time.sleep(sleep_s)
            else:
                next_t = time.perf_counter()
    except Exception:
        pass
    finally:
        stop.set()


_FROGUI_ACTIVE_META_LOCK = threading.Lock()
_FROGUI_ACTIVE_STOP: threading.Event | None = None
_FROGUI_ACTIVE_SOCK: Any = None


def run_ws_frogui_loop(sock: Any, sd_root: str) -> None:
    """Stream the REAL TreeFrogUI (frogui_real.dylib) at 60 FPS and forward launch requests."""
    global _FROGUI_ACTIVE_STOP, _FROGUI_ACTIVE_SOCK
    stop = threading.Event()
    # Preempt any stale/previous tab holding FROGUI_LOCK so reload or a new tab NEVER shows a black screen!
    with _FROGUI_ACTIVE_META_LOCK:
        prev_stop = _FROGUI_ACTIVE_STOP
        prev_sock = _FROGUI_ACTIVE_SOCK
        _FROGUI_ACTIVE_STOP = stop
        _FROGUI_ACTIVE_SOCK = sock
    if prev_stop is not None:
        prev_stop.set()
    if prev_sock is not None:
        try:
            prev_sock.shutdown(socket.SHUT_RDWR)
        except Exception:
            pass
    btn_box = [0]
    reset_flag = [False]
    click_queue: list[tuple[int, int]] = []
    click_lock = threading.Lock()

    def _reader():
        try:
            while not stop.is_set():
                frame = ws_recv_frame(sock)
                if frame is None:
                    break
                op, data = frame
                if op == 8:
                    break
                elif op == 9:
                    ws_send_frame(sock, data, opcode=10)
                elif op in (1, 2):
                    txt = data.decode("utf-8", errors="ignore").strip()
                    if txt == "reset":
                        reset_flag[0] = True
                    elif txt.startswith("click:"):
                        try:
                            xs, ys = txt[6:].split(",", 1)
                            cx, cy = int(xs), int(ys)
                            with click_lock:
                                click_queue.append((cx, cy))
                        except ValueError:
                            pass
                    elif txt.startswith("btn:"):
                        try:
                            btn_box[0] = int(txt[4:])
                        except ValueError:
                            pass
        except Exception:
            pass
        finally:
            stop.set()

    threading.Thread(target=_reader, daemon=True).start()

    with FROGUI_LOCK:
        if stop.is_set():
            return
        session = RealFrogUISession(sd_root)
        target_dt = 1.0 / 60.0
        next_t = time.perf_counter()
        last_pkt: bytes | None = None
        try:
            while not stop.is_set():
                if reset_flag[0]:
                    reset_flag[0] = False
                    session.reset()
                    last_pkt = None
                session.btn_mask = btn_box[0]
                with click_lock:
                    pending_clicks = list(click_queue)
                    click_queue.clear()
                for cx, cy in pending_clicks:
                    session.handle_click(cx, cy)
                pkt = session.step_packet()
                if pkt is not None:
                    # Only send when framebuffer changes or first frame (saves CPU!)
                    if pkt != last_pkt:
                        ws_send_frame(sock, pkt, opcode=2)
                        last_pkt = pkt
                launch_path = Path(sd_root) / "cubegm" / "frogui_launch.txt"
                if session.shutdown_requested or launch_path.is_file():
                    req = session.read_launch_request()
                    if req:
                        ws_send_frame(sock, json.dumps({"launch": req}).encode("utf-8"), opcode=1)
                        break
                    else:
                        # Cleanly restart FrogUI if user clicked Restart/Shutdown
                        session.reset()
                        last_pkt = None
                next_t += target_dt
                sleep_s = next_t - time.perf_counter()
                if sleep_s > 0:
                    time.sleep(sleep_s)
                else:
                    next_t = time.perf_counter()
        except Exception:
            pass
        finally:
            stop.set()
            session.close()


def run_ws_ra_loop(sock: Any, game_id: str, offline_mode: bool = False, prefer_ptbr: bool = False, sd_root: str | None = None) -> None:
    """Stream native 60 FPS Libretro + Official rcheevos Casual session with live achievement events."""
    from studio import ra_service

    sel = ra_service.select_core_for_game(game_id, ra_enabled=True, prefer_ptbr=prefer_ptbr)
    if not sel.get("ra_supported") or not sel.get("core_installed") or not sel.get("rom_path"):
        ws_send_frame(sock, json.dumps({"ra_error": sel.get("reason", "Unsupported game/core")}).encode("utf-8"), opcode=1)
        return

    stop = threading.Event()
    btn_box = [0]
    cmd_queue: list[str] = []
    cmd_lock = threading.Lock()

    def _reader():
        try:
            while not stop.is_set():
                frame = ws_recv_frame(sock)
                if frame is None:
                    break
                op, data = frame
                if op == 8:
                    break
                elif op == 9:
                    ws_send_frame(sock, data, opcode=10)
                elif op in (1, 2):
                    txt = data.decode("utf-8", errors="ignore").strip()
                    if txt.startswith("btn:"):
                        try:
                            btn_box[0] = int(txt[4:])
                        except ValueError:
                            pass
                    elif txt in ("reset", "save:0", "load:0"):
                        with cmd_lock:
                            cmd_queue.append(txt)
        except Exception:
            pass
        finally:
            stop.set()

    threading.Thread(target=_reader, daemon=True).start()

    with ra_service.RA_RUNNER_LOCK:
        session = ra_service.RaEmulatorSession(
            core_dylib_path=ra_service.CORES_MACOS_DIR / sel["recommended_core"],
            rom_zip_or_file=Path(sel["rom_path"]),
            console_id=int(sel["ra_console_id"]),
            ra_hash=sel["ra_hash"],
            ra_game_id=int(sel["ra_id"]),
            offline_mode=offline_mode,
            sd_root=Path(sd_root) if sd_root else None,
        )
        ws_send_frame(sock, json.dumps({"ra_status": session.status(), "selection": sel}).encode("utf-8"), opcode=1)
        target_dt = 1.0 / max(30.0, min(65.0, float(session.status().get("fps") or 60.0)))
        next_t = time.perf_counter()
        try:
            while not stop.is_set():
                with cmd_lock:
                    cmds = list(cmd_queue)
                    cmd_queue.clear()
                for c in cmds:
                    if c == "reset":
                        session.reset()
                    elif c == "save:0":
                        ok = session.save_state(0)
                        ws_send_frame(sock, json.dumps({"ra_state": "saved" if ok else "save_failed"}).encode("utf-8"), opcode=1)
                    elif c == "load:0":
                        ok = session.load_state(0)
                        ws_send_frame(sock, json.dumps({"ra_state": "loaded" if ok else "load_failed"}).encode("utf-8"), opcode=1)
                session.btn_mask = btn_box[0]
                pkt, events = session.step_packet()
                if pkt is not None:
                    ws_send_frame(sock, pkt, opcode=2)
                for ev in events:
                    ws_send_frame(sock, json.dumps({"ra_event": ev}).encode("utf-8"), opcode=1)
                next_t += target_dt
                sleep_s = next_t - time.perf_counter()
                if sleep_s > 0:
                    time.sleep(sleep_s)
                else:
                    next_t = time.perf_counter()
        except Exception:
            pass
        finally:
            stop.set()
            session.close()
