"""Pure-Python ROM scanner and IPS / BPS translation patch engine for R36HD Studio."""
from __future__ import annotations

import difflib
import os
import re
import shutil
import struct
import zipfile
import zlib
from dataclasses import dataclass
from pathlib import Path
from typing import Any

from studio.systems import SystemDef, is_rom_file, resolve_system

# Extensions treated as raw ROMs inside .zip archives
INNER_ROM_EXTS = {
    ".gba", ".sfc", ".smc", ".fig", ".swc", ".md", ".gen", ".smd", ".bin",
    ".gb", ".gbc", ".sgb", ".nes", ".unf", ".sms", ".gg", ".pce", ".sgx",
    ".ngc", ".ngp", ".ws", ".wsc", ".a26", ".a78", ".lnx", ".32x", ".fds",
    ".vb", ".min", ".iso", ".img", ".pbp", ".chd",
}

COVER_EXTS = (".png", ".jpg", ".jpeg", ".bmp")


def normalize_title(name: str) -> str:
    """Strip region/translation/revision tags and punctuation for fuzzy matching."""
    stem = os.path.splitext(name)[0]
    # Remove bracketed & parenthesized tags
    stem = re.sub(r"\s*[\(\[][^\)\]]*[\)\]]", " ", stem)
    # Handle trailing ", The" or "- The"
    stem = re.sub(r"[\s,\-]+the$", "", stem, flags=re.IGNORECASE)
    stem = re.sub(r"^the\s+", "", stem, flags=re.IGNORECASE)
    # Normalize symbols & spacing
    stem = stem.replace("&", " and ").replace("'", "").replace("’", "")
    stem = re.sub(r"[^a-zA-Z0-9]+", " ", stem).strip().lower()
    return stem


def find_cover_path(rom_path: Path) -> Path | None:
    res_dir = rom_path.parent / ".res"
    if not res_dir.is_dir():
        return None
    stem = rom_path.stem
    for ext in COVER_EXTS:
        candidate = res_dir / f"{stem}{ext}"
        if candidate.is_file():
            return candidate
    return None


@dataclass
class RomHashInfo:
    rom_path: str
    folder: str
    system_id: str
    filename: str
    inner_name: str | None
    is_zip: bool
    size: int
    crc32: str
    alt_crc32: str | None  # e.g. SNES header stripped/added or NES headerless
    alt_mode: str | None   # "strip_512", "add_512", "strip_16"
    norm_title: str


def compute_rom_hashes(rom_path: Path, system: SystemDef) -> RomHashInfo | None:
    """Inspect a ROM file (or inner ROM inside a .zip) and compute exact + header-variant CRC32s."""
    try:
        is_zip = rom_path.suffix.lower() == ".zip"
        inner_name: str | None = None
        if is_zip:
            with zipfile.ZipFile(rom_path, "r") as zf:
                infos = [i for i in zf.infolist() if not i.is_dir() and not i.filename.startswith("__MACOSX")]
                if not infos:
                    return None
                # Prefer known ROM extension, else largest file
                rom_infos = [i for i in infos if Path(i.filename).suffix.lower() in INNER_ROM_EXTS]
                target = max(rom_infos or infos, key=lambda i: i.file_size)
                inner_name = target.filename
                size = target.file_size
                crc_val = target.CRC & 0xFFFFFFFF
                crc_hex = f"{crc_val:08X}"
                alt_crc = None
                alt_mode = None
        else:
            size = rom_path.stat().st_size
            # Skip CRC hashing multi-hundred-MB PS1 disc images unless explicitly needed
            if size > 64 * 1024 * 1024:
                return RomHashInfo(
                    rom_path=str(rom_path),
                    folder=rom_path.parent.name,
                    system_id=system.id,
                    filename=rom_path.name,
                    inner_name=None,
                    is_zip=False,
                    size=size,
                    crc32="",
                    alt_crc32=None,
                    alt_mode=None,
                    norm_title=normalize_title(rom_path.name),
                )
            data = rom_path.read_bytes()
            crc_hex = f"{zlib.crc32(data) & 0xFFFFFFFF:08X}"
            alt_crc = None
            alt_mode = None
            if system.snes_header_aware:
                if size % 1024 == 512:
                    alt_crc = f"{zlib.crc32(data[512:]) & 0xFFFFFFFF:08X}"
                    alt_mode = "strip_512"
                elif size % 1024 == 0:
                    alt_crc = f"{zlib.crc32(b'\x00' * 512 + data) & 0xFFFFFFFF:08X}"
                    alt_mode = "add_512"
            elif system.nes_header_aware and data[:4] == b"NES\x1a":
                alt_crc = f"{zlib.crc32(data[16:]) & 0xFFFFFFFF:08X}"
                alt_mode = "strip_16"

        return RomHashInfo(
            rom_path=str(rom_path),
            folder=rom_path.parent.name,
            system_id=system.id,
            filename=rom_path.name,
            inner_name=inner_name,
            is_zip=is_zip,
            size=size,
            crc32=crc_hex,
            alt_crc32=alt_crc,
            alt_mode=alt_mode,
            norm_title=normalize_title(rom_path.name),
        )
    except Exception:
        return None


# ---------------- BPS Patch Engine (full byuu BPS 1.0 spec) ----------------

def _bps_read_varint(buf: bytes, pos: int) -> tuple[int, int]:
    data = 0
    shift = 1
    while True:
        x = buf[pos]
        pos += 1
        data += (x & 0x7F) * shift
        if x & 0x80:
            break
        shift <<= 7
        data += shift
    return data, pos


def inspect_bps(patch_bytes: bytes) -> dict[str, Any]:
    if len(patch_bytes) < 16 or patch_bytes[:4] != b"BPS1":
        raise ValueError("Invalid BPS header (expected BPS1)")
    patch_crc_expected = struct.unpack("<I", patch_bytes[-4:])[0]
    patch_crc_actual = zlib.crc32(patch_bytes[:-4]) & 0xFFFFFFFF
    if patch_crc_actual != patch_crc_expected:
        raise ValueError(f"Corrupt BPS patch CRC ({patch_crc_actual:08X} != {patch_crc_expected:08X})")
    source_crc, target_crc = struct.unpack("<II", patch_bytes[-12:-4])
    pos = 4
    source_size, pos = _bps_read_varint(patch_bytes, pos)
    target_size, pos = _bps_read_varint(patch_bytes, pos)
    meta_size, pos = _bps_read_varint(patch_bytes, pos)
    metadata = patch_bytes[pos : pos + meta_size].decode("utf-8", errors="ignore")
    return {
        "format": "bps",
        "source_size": source_size,
        "target_size": target_size,
        "source_crc32": f"{source_crc:08X}",
        "target_crc32": f"{target_crc:08X}",
        "metadata": metadata.strip(),
    }


def apply_bps(source: bytes, patch_bytes: bytes) -> bytes:
    info = inspect_bps(patch_bytes)
    actual_src_crc = f"{zlib.crc32(source) & 0xFFFFFFFF:08X}"
    if actual_src_crc != info["source_crc32"]:
        raise ValueError(
            f"Source ROM CRC32 mismatch: got {actual_src_crc}, patch requires {info['source_crc32']}"
        )
    if len(source) != info["source_size"]:
        raise ValueError(
            f"Source ROM size mismatch: got {len(source)}, patch requires {info['source_size']}"
        )

    pos = 4
    source_size, pos = _bps_read_varint(patch_bytes, pos)
    target_size, pos = _bps_read_varint(patch_bytes, pos)
    meta_size, pos = _bps_read_varint(patch_bytes, pos)
    pos += meta_size
    end_pos = len(patch_bytes) - 12

    target = bytearray(target_size)
    out_offset = 0
    src_rel = 0
    tgt_rel = 0

    while pos < end_pos:
        data, pos = _bps_read_varint(patch_bytes, pos)
        command = data & 3
        length = (data >> 2) + 1
        if command == 0:  # SourceRead
            target[out_offset : out_offset + length] = source[out_offset : out_offset + length]
            out_offset += length
        elif command == 1:  # TargetRead
            target[out_offset : out_offset + length] = patch_bytes[pos : pos + length]
            pos += length
            out_offset += length
        elif command == 2:  # SourceCopy
            delta, pos = _bps_read_varint(patch_bytes, pos)
            src_rel += (-1 if (delta & 1) else 1) * (delta >> 1)
            target[out_offset : out_offset + length] = source[src_rel : src_rel + length]
            src_rel += length
            out_offset += length
        else:  # TargetCopy (must copy byte-by-byte for overlapping RLE copies)
            delta, pos = _bps_read_varint(patch_bytes, pos)
            tgt_rel += (-1 if (delta & 1) else 1) * (delta >> 1)
            for _ in range(length):
                target[out_offset] = target[tgt_rel]
                out_offset += 1
                tgt_rel += 1

    result = bytes(target)
    actual_tgt_crc = f"{zlib.crc32(result) & 0xFFFFFFFF:08X}"
    if actual_tgt_crc != info["target_crc32"]:
        raise ValueError(
            f"Patched ROM CRC32 mismatch: got {actual_tgt_crc}, expected {info['target_crc32']}"
        )
    return result


# ---------------- IPS / IPS32 Patch Engine ----------------

def inspect_ips(patch_bytes: bytes) -> dict[str, Any]:
    if patch_bytes[:5] == b"PATCH":
        fmt = "ips"
    elif patch_bytes[:5] == b"IPS32":
        fmt = "ips32"
    else:
        raise ValueError("Invalid IPS header (expected PATCH or IPS32)")
    return {
        "format": fmt,
        "source_size": None,
        "target_size": None,
        "source_crc32": None,
        "target_crc32": None,
        "metadata": "",
    }


def apply_ips(source: bytes, patch_bytes: bytes) -> bytes:
    if patch_bytes[:5] == b"PATCH":
        addr_len = 3
        eof_marker = b"EOF"
    elif patch_bytes[:5] == b"IPS32":
        addr_len = 4
        eof_marker = b"EEOF"
    else:
        raise ValueError("Invalid IPS header")

    out = bytearray(source)
    pos = 5
    plen = len(patch_bytes)

    while pos < plen:
        if patch_bytes[pos : pos + addr_len] == eof_marker:
            pos += addr_len
            if pos + addr_len <= plen:
                trunc_size = int.from_bytes(patch_bytes[pos : pos + addr_len], "big")
                if trunc_size < len(out):
                    del out[trunc_size:]
            break
        offset = int.from_bytes(patch_bytes[pos : pos + addr_len], "big")
        pos += addr_len
        size = int.from_bytes(patch_bytes[pos : pos + 2], "big")
        pos += 2
        if size == 0:  # RLE
            rle_len = int.from_bytes(patch_bytes[pos : pos + 2], "big")
            pos += 2
            val = patch_bytes[pos]
            pos += 1
            end = offset + rle_len
            if end > len(out):
                out.extend(b"\x00" * (end - len(out)))
            out[offset:end] = bytes([val]) * rle_len
        else:
            payload = patch_bytes[pos : pos + size]
            pos += size
            end = offset + size
            if end > len(out):
                out.extend(b"\x00" * (end - len(out)))
            out[offset:end] = payload

    return bytes(out)


def inspect_patch_bytes(filename: str, patch_bytes: bytes) -> dict[str, Any]:
    if patch_bytes[:4] == b"BPS1":
        info = inspect_bps(patch_bytes)
    elif patch_bytes[:5] in (b"PATCH", b"IPS32"):
        info = inspect_ips(patch_bytes)
    else:
        raise ValueError(f"Unsupported patch format in {filename} (expected .bps or .ips)")
    info["filename"] = filename
    info["size"] = len(patch_bytes)
    info["norm_title"] = normalize_title(filename)
    return info


def extract_patches_from_upload(filename: str, raw: bytes) -> list[tuple[str, bytes]]:
    """Accept a single .bps/.ips file OR a .zip/.rar/.7z archive containing patches."""
    low = filename.lower()
    if low.endswith(".zip"):
        out: list[tuple[str, bytes]] = []
        with zipfile.ZipFile(io_bytes(raw), "r") as zf:
            for item in zf.infolist():
                if item.is_dir() or item.filename.startswith("__MACOSX"):
                    continue
                base = os.path.basename(item.filename)
                if base.startswith("._"):
                    continue
                if base.lower().endswith((".bps", ".ips")):
                    out.append((base, zf.read(item)))
        return out
    if low.endswith((".rar", ".7z")):
        import shutil, subprocess, tempfile
        unar = shutil.which("unar") or "/opt/homebrew/bin/unar"
        if os.path.exists(unar):
            with tempfile.TemporaryDirectory() as td:
                arc = os.path.join(td, os.path.basename(filename))
                ex_dir = os.path.join(td, "out")
                os.makedirs(ex_dir, exist_ok=True)
                with open(arc, "wb") as f:
                    f.write(raw)
                subprocess.run(
                    [unar, "-q", "-f", "-o", ex_dir, arc],
                    stdout=subprocess.DEVNULL,
                    stderr=subprocess.DEVNULL,
                    timeout=30,
                )
                out = []
                for root, _, files in os.walk(ex_dir):
                    for fn in sorted(files):
                        if fn.startswith("._") or "__MACOSX" in root:
                            continue
                        fp = os.path.join(root, fn)
                        if fn.lower().endswith((".bps", ".ips")):
                            out.append((fn, Path(fp).read_bytes()))
                        elif fn.lower().endswith(".zip"):
                            try:
                                out.extend(extract_patches_from_upload(fn, Path(fp).read_bytes()))
                            except Exception:
                                pass
                return out
    if low.endswith((".bps", ".ips")):
        return [(os.path.basename(filename), raw)]
    return []


def io_bytes(b: bytes):
    import io
    return io.BytesIO(b)


def match_patch_to_roms(patch_info: dict[str, Any], rom_index: list[RomHashInfo]) -> list[dict[str, Any]]:
    """Return ranked compatible ROM matches for a patch (exact CRC32 first, then title)."""
    matches: list[dict[str, Any]] = []
    req_crc = patch_info.get("source_crc32")
    req_size = patch_info.get("source_size")

    if req_crc:
        for r in rom_index:
            if r.crc32 == req_crc and (req_size is None or r.size == req_size):
                matches.append({
                    "rom": r.__dict__,
                    "match_type": "exact_crc",
                    "header_fix": None,
                    "confidence": 1.0,
                })
            elif r.alt_crc32 == req_crc:
                matches.append({
                    "rom": r.__dict__,
                    "match_type": "exact_crc_header_fix",
                    "header_fix": r.alt_mode,
                    "confidence": 0.99,
                })
        # On-demand SNES 512B header / NES 16B header check only for size-compatible zipped ROMs
        if not matches and req_size is not None:
            for r in rom_index:
                if not r.is_zip or r.alt_crc32 is not None:
                    continue
                if r.system_id == "snes" and abs(r.size - req_size) == 512:
                    try:
                        with zipfile.ZipFile(r.rom_path, "r") as zf:
                            data = zf.read(r.inner_name)
                        if r.size - req_size == 512:
                            r.alt_crc32 = f"{zlib.crc32(data[512:]) & 0xFFFFFFFF:08X}"
                            r.alt_mode = "strip_512"
                        else:
                            r.alt_crc32 = f"{zlib.crc32(b'\x00' * 512 + data) & 0xFFFFFFFF:08X}"
                            r.alt_mode = "add_512"
                        if r.alt_crc32 == req_crc:
                            matches.append({
                                "rom": r.__dict__,
                                "match_type": "exact_crc_header_fix",
                                "header_fix": r.alt_mode,
                                "confidence": 0.99,
                            })
                    except Exception:
                        pass
                elif r.system_id == "nes" and r.size - req_size == 16:
                    try:
                        with zipfile.ZipFile(r.rom_path, "r") as zf:
                            data = zf.read(r.inner_name)
                        if data[:4] == b"NES\x1a":
                            r.alt_crc32 = f"{zlib.crc32(data[16:]) & 0xFFFFFFFF:08X}"
                            r.alt_mode = "strip_16"
                            if r.alt_crc32 == req_crc:
                                matches.append({
                                    "rom": r.__dict__,
                                    "match_type": "exact_crc_header_fix",
                                    "header_fix": r.alt_mode,
                                    "confidence": 0.99,
                                })
                    except Exception:
                        pass

    if matches:
        return matches

    # Fuzzy title matching (primary for IPS, fallback info for BPS)
    pnorm = patch_info.get("norm_title", "")
    # Strip common patch words from patch filename
    pnorm_clean = re.sub(
        r"\b(?:pt[\s-]*br|br|portugues|portuguese|traducao|translation|patch|v\d[\d.]*|rev\d*|fixed|final|beta|ips|bps|pobre|romhacking)\b",
        " ",
        pnorm,
    )
    pnorm_clean = re.sub(r"\s+", " ", pnorm_clean).strip() or pnorm
    ptokens = set(pnorm_clean.split())

    scored: list[tuple[float, RomHashInfo]] = []
    for r in rom_index:
        if not r.norm_title:
            continue
        rtokens = set(r.norm_title.split())
        seq_ratio = difflib.SequenceMatcher(None, pnorm_clean, r.norm_title).ratio()
        tok_overlap = (len(ptokens & rtokens) / max(1, len(ptokens | rtokens))) if ptokens else 0.0
        sub_bonus = 0.2 if (pnorm_clean and (pnorm_clean in r.norm_title or r.norm_title in pnorm_clean)) else 0.0
        score = min(0.95, 0.55 * seq_ratio + 0.45 * tok_overlap + sub_bonus)
        if score >= 0.48:
            scored.append((score, r))

    scored.sort(key=lambda x: x[0], reverse=True)
    for score, r in scored[:8]:
        matches.append({
            "rom": r.__dict__,
            "match_type": "title_match" if not req_crc else "title_hint_crc_mismatch",
            "header_fix": None,
            "confidence": round(score, 3),
        })
    return matches


def apply_patch_to_rom(
    rom_path: Path,
    patch_bytes: bytes,
    patch_name: str,
    backup_root: Path,
    mode: str = "copy_ptbr",  # "copy_ptbr" or "replace_inplace"
    header_fix: str | None = None,
) -> dict[str, Any]:
    """Safely apply a .bps or .ips patch to a ROM (zipped or raw), preserving covers and backups."""
    info = inspect_patch_bytes(patch_name, patch_bytes)
    is_zip = rom_path.suffix.lower() == ".zip"
    folder = rom_path.parent.name

    # Read original ROM bytes
    inner_name: str | None = None
    if is_zip:
        with zipfile.ZipFile(rom_path, "r") as zf:
            infos = [i for i in zf.infolist() if not i.is_dir() and not i.filename.startswith("__MACOSX")]
            rom_infos = [i for i in infos if Path(i.filename).suffix.lower() in INNER_ROM_EXTS]
            target = max(rom_infos or infos, key=lambda i: i.file_size)
            inner_name = target.filename
            orig_bytes = zf.read(target)
    else:
        orig_bytes = rom_path.read_bytes()

    # Apply header adaptation if needed for exact BPS match (e.g., SNES 512-byte SMC header or NES 16-byte iNES header)
    work_bytes = orig_bytes
    had_header_stripped = False
    saved_ines_hdr = b""
    if header_fix == "strip_512" and len(work_bytes) % 1024 == 512:
        work_bytes = work_bytes[512:]
        had_header_stripped = True
    elif header_fix == "add_512" and len(work_bytes) % 1024 == 0:
        work_bytes = (b"\x00" * 512) + work_bytes
    elif header_fix == "strip_16" and work_bytes[:4] == b"NES\x1a":
        saved_ines_hdr = work_bytes[:16]
        work_bytes = work_bytes[16:]

    # Apply patch
    if info["format"] == "bps":
        patched_bytes = apply_bps(work_bytes, patch_bytes)
    else:
        patched_bytes = apply_ips(work_bytes, patch_bytes)

    # Re-attach original 16-byte iNES header so patched .nes ROMs remain bootable!
    if saved_ines_hdr and patched_bytes[:4] != b"NES\x1a":
        patched_bytes = saved_ines_hdr + patched_bytes

    # Always back up the untouched original
    bdir = backup_root / "originals" / folder
    bdir.mkdir(parents=True, exist_ok=True)
    bpath = bdir / rom_path.name
    if not bpath.exists():
        shutil.copy2(rom_path, bpath)

    # Choose destination path
    if mode == "replace_inplace":
        dest_path = rom_path
    else:
        stem = rom_path.stem
        if "(PT-BR)" not in stem:
            stem = f"{stem} (PT-BR)"
        dest_path = rom_path.with_name(f"{stem}{rom_path.suffix}")

    # Write patched ROM
    if is_zip:
        out_inner = inner_name or f"{dest_path.stem}.rom"
        if had_header_stripped and out_inner.lower().endswith(".smc"):
            out_inner = out_inner[:-4] + ".sfc"
        tmp_path = dest_path.with_suffix(".tmpzip")
        with zipfile.ZipFile(tmp_path, "w", compression=zipfile.ZIP_DEFLATED, compresslevel=6) as zf:
            zf.writestr(out_inner, patched_bytes)
        os.replace(tmp_path, dest_path)
    else:
        dest_path.write_bytes(patched_bytes)

    # Copy existing box art to the new PT-BR filename if creating alongside
    copied_cover = None
    if dest_path != rom_path:
        orig_cover = find_cover_path(rom_path)
        if orig_cover:
            new_cover = orig_cover.with_name(f"{dest_path.stem}{orig_cover.suffix}")
            if not new_cover.exists():
                shutil.copy2(orig_cover, new_cover)
                copied_cover = str(new_cover)

    return {
        "ok": True,
        "format": info["format"],
        "source_rom": str(rom_path),
        "output_rom": str(dest_path),
        "backup_path": str(bpath),
        "output_size": len(patched_bytes),
        "output_crc32": f"{zlib.crc32(patched_bytes) & 0xFFFFFFFF:08X}",
        "copied_cover": copied_cover,
    }
