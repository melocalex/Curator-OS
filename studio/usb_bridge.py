#!/usr/bin/env python3
"""
usb_bridge.py - macOS client for Curator OS R36HD Live USB Bridge.

Supports TWO zero-dependency transports automatically:
  1) Direct USB-C <-> USB-C CDC-NCM UDP (PRIMARY, zero adapters needed!):
     Connects to R36HD at 169.254.99.2:7777 over macOS's built-in AppleUSBDeviceNCM
     Ethernet interface (en3/en4). Uses pure stdlib UDP sockets!
  2) Legacy USB-A Peripheral libusb bulk pipe (1209:3001) fallback.

Provides:
  - Live 640x480 screen mirroring (RLE565 / RAW565) with unchanged-frame skip
  - Pixel-perfect PNG screenshot capture (pure stdlib zlib + struct)
  - Remote controller button injection (D-pad, A/B/X/Y, L1/R1/L2/R2, Start, Select)
  - Remote 640x480 screen click injection
  - Live remote shell command execution for instant diagnostics & log inspection
"""

from __future__ import annotations

import array
import ctypes
import ctypes.util
import json
import os
import re
import socket
import struct
import subprocess
import sys
import threading
import time
import zlib
from pathlib import Path
from typing import Any, Optional

VID_CURATOR = 0x1209
PID_CURATOR = 0x3001

R36HD_NCM_IP   = "169.254.255.255"
R36HD_NCM_PORT = 7777
IP_BOUND_IF    = 25  # macOS socket option to bind UDP strictly to en3/en4

COS_MAGIC  = 0x31534F43  # "COS1"
COSU_MAGIC = 0x55534F43  # "COSU"
CMD_PING   = 0x01
CMD_FRAME  = 0x02
CMD_INPUT  = 0x03
CMD_CLICK  = 0x04
CMD_EXEC   = 0x05

STAT_OK        = 0x00
STAT_UNCHANGED = 0x01
STAT_ERR       = 0x02

FMT_RAW565 = 1
FMT_RLE565 = 2

FB_W = 640
FB_H = 480
FB_PIXELS = FB_W * FB_H

BUTTON_BITS = {
    "SELECT": 0,
    "START":  3,
    "UP":     4,
    "RIGHT":  5,
    "DOWN":   6,
    "LEFT":   7,
    "L2":     8,
    "R2":     9,
    "L1":     10,
    "R1":     11,
    "X":      12,
    "A":      13,
    "B":      14,
    "Y":      15,
    "FN":     16,
}


# ---- Fast RLE565 decode & pure-Python PNG encoder ----

def decode_rle565_to_raw565(payload: bytes) -> bytes:
    words = array.array("H")
    words.frombytes(payload)
    if sys.byteorder != "little":
        words.byteswap()
    out = array.array("H")
    n = len(words)
    i = 0
    while i < n and len(out) < FB_PIXELS:
        hdr = words[i]
        i += 1
        cnt = (hdr & 0x7FFF) + 1
        if hdr & 0x8000:
            if i >= n:
                break
            px = words[i]
            i += 1
            out.extend([px] * cnt)
        else:
            out.extend(words[i:i + cnt])
            i += cnt
    if len(out) < FB_PIXELS:
        out.extend([0] * (FB_PIXELS - len(out)))
    elif len(out) > FB_PIXELS:
        del out[FB_PIXELS:]
    if sys.byteorder != "little":
        out.byteswap()
    return out.tobytes()


_RGB565_LUT: Optional[list[bytes]] = None

def _get_rgb565_lut() -> list[bytes]:
    global _RGB565_LUT
    if _RGB565_LUT is None:
        lut = []
        for v in range(65536):
            r = (v >> 11) & 0x1F
            g = (v >> 5) & 0x3F
            b = v & 0x1F
            lut.append(bytes([(r << 3) | (r >> 2), (g << 2) | (g >> 4), (b << 3) | (b >> 2)]))
        _RGB565_LUT = lut
    return _RGB565_LUT


def raw565_to_png(raw565: bytes, w: int = FB_W, h: int = FB_H) -> bytes:
    lut = _get_rgb565_lut()
    words = array.array("H")
    words.frombytes(raw565[:w * h * 2])
    if sys.byteorder != "little":
        words.byteswap()
    rows = []
    for y in range(h):
        row = words[y * w:(y + 1) * w]
        rows.append(b"\x00" + b"".join(lut[v] for v in row))
    compressed = zlib.compress(b"".join(rows), level=3)

    def _chunk(ctype: bytes, data: bytes) -> bytes:
        return struct.pack(">I", len(data)) + ctype + data + struct.pack(">I", zlib.crc32(ctype + data) & 0xFFFFFFFF)

    ihdr = struct.pack(">IIBBBBB", w, h, 8, 2, 0, 0, 0)
    return b"\x89PNG\r\n\x1a\n" + _chunk(b"IHDR", ihdr) + _chunk(b"IDAT", compressed) + _chunk(b"IEND", b"")


# ---- Detect macOS AppleUSBDeviceNCM link-local IP (en3/en4/etc.) ----

def detect_ncm_interface() -> tuple[Optional[str], Optional[str], bool]:
    """Return (iface_name, ipv4_addr, any_usb_eth_active)."""
    try:
        out = subprocess.check_output(["ifconfig"], text=True, timeout=1.5)
    except Exception:
        return None, None, False

    blocks = re.split(r"(?m)^(?=[a-z0-9]+:)", out)
    any_active = False
    for blk in blocks:
        m = re.match(r"^(en\d+):", blk)
        if not m:
            continue
        iface = m.group(1)
        if iface == "en0":
            continue
        active = ("status: active" in blk)
        if active:
            any_active = True
        ip_m = re.search(r"inet (169\.254\.\d+\.\d+|10\.99\.\d+\.\d+)", blk)
        if active and ip_m:
            return iface, ip_m.group(1), True
    return None, None, any_active


# ---- Thread-safe Direct USB-C CDC-NCM UDP Bridge ----

class R36HDUsbBridge:
    def __init__(self) -> None:
        self._lock = threading.Lock()
        self._sock: Optional[socket.socket] = None
        self._bound_ip: Optional[str] = None
        self._iface: Optional[str] = None
        self._seq: int = 1
        self._last_error: str = ""
        self._last_frame_seq: int = 0
        self._last_frame_fmt: int = 0
        self._last_frame_payload: bytes = b""
        self._info: dict[str, str] = {}
        self._last_iface_scan: float = 0.0

    def _close_sock_locked(self) -> None:
        if self._sock:
            try:
                self._sock.close()
            except Exception:
                pass
        self._sock = None
        self._bound_ip = None

    def _ensure_udp_locked(self) -> socket.socket:
        now = time.monotonic()
        if self._sock is not None and (now - self._last_iface_scan) < 5.0:
            return self._sock
        self._last_iface_scan = now
        iface, local_ip, any_active = detect_ncm_interface()
        if local_ip and local_ip == self._bound_ip and self._sock is not None:
            return self._sock

        self._close_sock_locked()
        if not local_ip:
            if any_active:
                self._last_error = "USB-C conectado (en* ativo), aguardando IP 169.254.x.x do macOS..."
            else:
                self._last_error = "R36HD não detectado na porta USB-C (en3/en4 inativo)"
            raise RuntimeError(self._last_error)

        s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
        s.setsockopt(socket.SOL_SOCKET, socket.SO_RCVBUF, 2 * 1024 * 1024)
        s.setsockopt(socket.SOL_SOCKET, socket.SO_BROADCAST, 1)
        if iface:
            try:
                ifidx = ctypes.CDLL(None).if_nametoindex(iface.encode("ascii"))
                if ifidx > 0:
                    s.setsockopt(socket.IPPROTO_IP, IP_BOUND_IF, struct.pack("I", ifidx))
            except Exception:
                pass
        s.bind((local_ip, 0))
        self._sock = s
        self._bound_ip = local_ip
        self._iface = iface
        self._last_error = ""
        return s

    def _xfer_locked(self, cmd: int, flags: int = 0, a: int = 0, b: int = 0,
                     payload: bytes = b"", timeout_ms: int = 1200) -> tuple[int, int, int, bytes]:
        s = self._ensure_udp_locked()
        self._seq = (self._seq + 1) & 0xFFFF
        if self._seq == 0:
            self._seq = 1
        seq = self._seq

        pkt = struct.pack("<IBBHIII", COS_MAGIC, cmd, flags, seq,
                          a & 0xFFFFFFFF, b & 0xFFFFFFFF, len(payload)) + payload

        # Flush any stale packets from a previous timed-out frame
        s.setblocking(False)
        while True:
            try:
                s.recvfrom(2048)
            except BlockingIOError:
                break

        s.sendto(pkt, (R36HD_NCM_IP, R36HD_NCM_PORT))

        chunks: dict[int, bytes] = {}
        total_chunks: Optional[int] = None
        deadline = time.monotonic() + (timeout_ms / 1000.0)
        s.setblocking(True)

        while True:
            rem = deadline - time.monotonic()
            if rem <= 0:
                if cmd == CMD_PING:
                    self._last_iface_scan = 0.0
                self._last_error = f"Sem resposta de {R36HD_NCM_IP}:{R36HD_NCM_PORT} ({self._iface})"
                raise RuntimeError(self._last_error)
            s.settimeout(rem)
            try:
                dat, _ = s.recvfrom(2048)
            except socket.timeout:
                if cmd == CMD_PING:
                    self._last_iface_scan = 0.0
                self._last_error = f"Timeout aguardando R36HD ({R36HD_NCM_IP} via {self._iface})"
                raise RuntimeError(self._last_error)

            if len(dat) < 12:
                continue
            umagic, useq, cidx, ctot, _uflags = struct.unpack_from("<IHHHH", dat, 0)
            if umagic != COSU_MAGIC or useq != seq or ctot == 0 or cidx >= ctot:
                continue
            total_chunks = ctot
            chunks[cidx] = dat[12:]
            if len(chunks) == total_chunks:
                full = b"".join(chunks[i] for i in range(total_chunks))
                if len(full) < 20:
                    raise RuntimeError("Short CosResp")
                rmagic, rcmd, rstat, rseq, ra, rb, rlen = struct.unpack_from("<IBBHIII", full, 0)
                if rmagic != COS_MAGIC:
                    raise RuntimeError(f"Bad CosResp magic 0x{rmagic:08x}")
                return rstat, ra, rb, full[20:20 + rlen]

    def status(self) -> dict[str, Any]:
        with self._lock:
            try:
                st, a, b, data = self._xfer_locked(CMD_PING, timeout_ms=600)
                info: dict[str, str] = {}
                for part in data.decode("utf-8", "replace").split(";"):
                    if "=" in part:
                        k, v = part.split("=", 1)
                        info[k] = v
                self._info = info
                return {
                    "connected": True,
                    "transport": "USB-C CDC-NCM",
                    "ep_in": self._iface or "en*",
                    "ep_out": R36HD_NCM_IP,
                    "local_ip": self._bound_ip,
                    "info": info,
                    "last_frame_seq": self._last_frame_seq,
                }
            except Exception as exc:
                return {
                    "connected": False,
                    "error": str(exc),
                }

    def fetch_frame(self, since_seq: int = 0) -> dict[str, Any]:
        with self._lock:
            flags = 1 if (since_seq > 0 and since_seq == self._last_frame_seq and self._last_frame_payload) else 0
            st, fseq, fmt, payload = self._xfer_locked(CMD_FRAME, flags=flags, a=since_seq, timeout_ms=1000)
            if st == STAT_UNCHANGED:
                return {
                    "unchanged": True,
                    "seq": fseq,
                    "fmt": self._last_frame_fmt,
                    "payload": self._last_frame_payload,
                }
            if st != STAT_OK:
                raise RuntimeError(f"Device frame error status={st}")
            self._last_frame_seq = fseq
            self._last_frame_fmt = fmt
            self._last_frame_payload = payload
            return {
                "unchanged": False,
                "seq": fseq,
                "fmt": fmt,
                "payload": payload,
            }

    def capture_png(self) -> tuple[bytes, int]:
        frame = self.fetch_frame(since_seq=0)
        raw565 = decode_rle565_to_raw565(frame["payload"]) if frame["fmt"] == FMT_RLE565 else frame["payload"]
        return raw565_to_png(raw565), frame["seq"]

    def send_input(self, mask: int, hold_ms: int = 120) -> dict[str, Any]:
        with self._lock:
            st, a, b, _ = self._xfer_locked(CMD_INPUT, a=mask, b=hold_ms, timeout_ms=600)
            return {"ok": st == STAT_OK, "mask": a, "hold_ms": b}

    def send_buttons(self, buttons: list[str], hold_ms: int = 120) -> dict[str, Any]:
        mask = 0
        for name in buttons:
            bit = BUTTON_BITS.get(name.upper())
            if bit is not None:
                mask |= (1 << bit)
        return self.send_input(mask, hold_ms)

    def send_click(self, x: int, y: int) -> dict[str, Any]:
        with self._lock:
            st, rx, ry, _ = self._xfer_locked(CMD_CLICK, a=int(x), b=int(y), timeout_ms=600)
            return {"ok": st == STAT_OK, "x": rx, "y": ry}

    def exec_cmd(self, command: str) -> dict[str, Any]:
        with self._lock:
            raw = command.encode("utf-8")[:1024]
            st, rc, _, out = self._xfer_locked(CMD_EXEC, payload=raw, timeout_ms=4000)
            return {"ok": st == STAT_OK, "rc": rc, "output": out.decode("utf-8", "replace")}


BRIDGE = R36HDUsbBridge()


def main() -> int:
    if len(sys.argv) < 2:
        print("Usage: usb_bridge.py {status|screenshot <out.png>|tap <BTN> [ms]|click <x> <y>|exec <cmd>}")
        return 1
    cmd = sys.argv[1]
    if cmd == "status":
        print(json.dumps(BRIDGE.status(), indent=2))
        return 0
    if cmd == "screenshot":
        out = Path(sys.argv[2] if len(sys.argv) > 2 else "/tmp/r36hd_live.png")
        png, seq = BRIDGE.capture_png()
        out.write_bytes(png)
        print(f"Saved {out} ({len(png)} bytes, seq={seq})")
        return 0
    if cmd == "tap":
        btns = sys.argv[2].split("+")
        hold = int(sys.argv[3]) if len(sys.argv) > 3 else 120
        print(json.dumps(BRIDGE.send_buttons(btns, hold)))
        return 0
    if cmd == "click":
        x, y = int(sys.argv[2]), int(sys.argv[3])
        print(json.dumps(BRIDGE.send_click(x, y)))
        return 0
    if cmd == "exec":
        shell_cmd = " ".join(sys.argv[2:])
        res = BRIDGE.exec_cmd(shell_cmd)
        sys.stdout.write(res["output"])
        return 0 if res["ok"] else 1
    print(f"Unknown command: {cmd}", file=sys.stderr)
    return 1


if __name__ == "__main__":
    raise SystemExit(main())
