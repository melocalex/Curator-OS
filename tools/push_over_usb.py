#!/usr/bin/env python3
"""
push_over_usb.py — Reliable MD5-verified OTA file uploader over the live USB-C CDC-NCM bridge.
Streams gzip-compressed base64 chunks via http://127.0.0.1:8765/api/device/exec, verifies exact
remote md5sum on /tmp/ota.bin, then atomically moves into place and runs sync.
"""
from __future__ import annotations

import base64
import gzip
import hashlib
import json
import sys
import time
import urllib.request
from pathlib import Path

API_EXEC = "http://127.0.0.1:8765/api/device/exec"
CHUNK_B64 = 900  # fits cleanly inside CMD_EXEC 1024-byte cmdbuf with printf wrapper


def exec_remote(cmd: str, timeout: float = 15.0, retries: int = 4) -> str:
    payload = json.dumps({"cmd": cmd}).encode("utf-8")
    last_err = None
    for attempt in range(retries):
        try:
            req = urllib.request.Request(
                API_EXEC,
                data=payload,
                headers={"Content-Type": "application/json"},
                method="POST",
            )
            with urllib.request.urlopen(req, timeout=timeout) as resp:
                data = json.loads(resp.read().decode("utf-8"))
                if not data.get("ok"):
                    raise RuntimeError(f"exec failed: {data}")
                return data.get("output", "")
        except Exception as exc:
            last_err = exc
            time.sleep(0.15 * (attempt + 1))
    raise RuntimeError(f"CMD_EXEC failed after {retries} attempts: {last_err}")


def push_file(local_path: Path, remote_path: str) -> None:
    raw = local_path.read_bytes()
    local_md5 = hashlib.md5(raw).hexdigest()
    gz = gzip.compress(raw, compresslevel=9)
    b64 = base64.b64encode(gz).decode("ascii")
    total_chunks = (len(b64) + CHUNK_B64 - 1) // CHUNK_B64
    t0 = time.time()
    print(
        f"==> Pushing {local_path.name} ({len(raw)/1024:.1f} KB raw -> {len(gz)/1024:.1f} KB gz, {total_chunks} chunks) -> {remote_path}",
        flush=True,
    )

    # Clear staging files in tmpfs
    exec_remote("rm -f /tmp/ota.b64 /tmp/ota.bin")

    for i in range(total_chunks):
        chunk = b64[i * CHUNK_B64 : (i + 1) * CHUNK_B64]
        exec_remote(f"printf '%s' '{chunk}'>>/tmp/ota.b64")
        if (i + 1) % 250 == 0 or (i + 1) == total_chunks:
            dt = time.time() - t0
            pct = (i + 1) * 100 // total_chunks
            rate = ((i + 1) * CHUNK_B64 * 0.75 / 1024) / max(dt, 0.01)
            print(f"    {i+1}/{total_chunks} ({pct}%) [{dt:.1f}s, {rate:.1f} KB/s gz]", flush=True)

    # Decode + gunzip + verify MD5 strictly in tmpfs before touching FAT32 SD card!
    out = exec_remote("base64 -d /tmp/ota.b64 | gunzip > /tmp/ota.bin && md5sum /tmp/ota.bin", timeout=30.0)
    remote_md5 = out.strip().split()[0] if out.strip() else ""
    if remote_md5 != local_md5:
        raise RuntimeError(f"MD5 MISMATCH for {local_path.name}: local={local_md5} remote={remote_md5} (raw={out!r})")

    # Atomic copy to tmp file on SD, rename into place, sync!
    tmp_sd = f"{remote_path}.ota_tmp"
    parent = str(Path(remote_path).parent)
    exec_remote(
        f"mkdir -p '{parent}' && cp /tmp/ota.bin '{tmp_sd}' && sync && mv -f '{tmp_sd}' '{remote_path}' && rm -f /tmp/ota.b64 /tmp/ota.bin && sync",
        timeout=30.0,
    )
    verify_sd = exec_remote(f"md5sum '{remote_path}'", timeout=20.0).strip().split()[0]
    if verify_sd != local_md5:
        raise RuntimeError(f"POST-INSTALL SD MD5 MISMATCH: local={local_md5} sd={verify_sd}")
    print(f"    OK! Verified MD5={local_md5} on R36HD SD in {time.time()-t0:.1f}s!", flush=True)


def main() -> None:
    if len(sys.argv) < 3 or (len(sys.argv) - 1) % 2 != 0:
        print("Usage: push_over_usb.py <local1> <remote1> [<local2> <remote2> ...]")
        sys.exit(2)
    args = sys.argv[1:]
    for i in range(0, len(args), 2):
        push_file(Path(args[i]), args[i + 1])


if __name__ == "__main__":
    main()
