#!/usr/bin/env python3
"""Atomic Co-Pilot model + tokenizer promotion (`cli.py copilot promote`).

Verifies that the candidate TinyLM model and CTK1 tokenizer carry identical `CPST` pair stamps
before atomically deploying BOTH files together into `build/` and the target SD root.
Never copies a model without its matching tokenizer!
"""
from __future__ import annotations

import os
import struct
import sys
from pathlib import Path
from typing import Any

REPO_ROOT = Path(__file__).resolve().parent.parent
if str(REPO_ROOT) not in sys.path:
    sys.path.insert(0, str(REPO_ROOT))

from studio.env_config import atomic_write_bytes


def read_pair_stamp(path: Path) -> int | None:
    """Read trailing 8-byte `CPST` + uint32 pair stamp if present, else None."""
    if not path.is_file():
        return None
    sz = path.stat().st_size
    if sz < 8:
        return None
    with path.open("rb") as f:
        f.seek(sz - 8)
        tail = f.read(8)
    if tail[:4] == b"CPST":
        return struct.unpack_from("<I", tail, 4)[0]
    return None


def promote_copilot_pair(
    model_src: Path,
    tok_src: Path,
    *,
    build_dir: Path | None = None,
    sd_root: Path | None = None,
    allow_legacy_unstamped: bool = False,
) -> dict[str, Any]:
    model_src = Path(model_src).resolve()
    tok_src = Path(tok_src).resolve()
    if not model_src.is_file():
        raise FileNotFoundError(f"Candidate model not found: {model_src}")
    if not tok_src.is_file():
        raise FileNotFoundError(f"Candidate tokenizer not found: {tok_src}")

    tok_hdr = tok_src.read_bytes()[:4]
    if tok_hdr != b"CTK1":
        raise ValueError(f"Tokenizer {tok_src.name} is not a valid CTK1 binary")

    m_stamp = read_pair_stamp(model_src)
    t_stamp = read_pair_stamp(tok_src)
    if m_stamp is None or t_stamp is None:
        if not allow_legacy_unstamped:
            raise ValueError(
                f"Refusing to promote unstamped Co-Pilot pair (model_stamp={m_stamp}, tok_stamp={t_stamp}). "
                "Re-export with tools/train_couch_llm_natural.py or pass --allow-legacy."
            )
    elif m_stamp != t_stamp:
        raise ValueError(
            f"Co-Pilot model/tokenizer CPST pair stamp mismatch: model=0x{m_stamp:08x} != tok=0x{t_stamp:08x}. "
            "Refusing to promote mismatched pair!"
        )

    m_bytes = model_src.read_bytes()
    t_bytes = tok_src.read_bytes()
    targets: list[Path] = []

    bdir = Path(build_dir) if build_dir is not None else (REPO_ROOT / "build")
    bdir.mkdir(parents=True, exist_ok=True)
    atomic_write_bytes(bdir / "curator_couch_llm.bin", m_bytes)
    atomic_write_bytes(bdir / "curator_couch_tok.bin", t_bytes)
    targets.append(bdir / "curator_couch_llm.bin")
    targets.append(bdir / "curator_couch_tok.bin")

    if sd_root is not None:
        sd_cur = Path(sd_root) / "frogui" / "curator"
        if sd_cur.is_dir() or Path(sd_root).is_dir():
            sd_cur.mkdir(parents=True, exist_ok=True)
            atomic_write_bytes(sd_cur / "curator_couch_llm.bin", m_bytes)
            atomic_write_bytes(sd_cur / "curator_couch_tok.bin", t_bytes)
            targets.append(sd_cur / "curator_couch_llm.bin")
            targets.append(sd_cur / "curator_couch_tok.bin")

    return {
        "ok": True,
        "pair_stamp": f"0x{m_stamp:08x}" if m_stamp is not None else "legacy",
        "model_bytes": len(m_bytes),
        "tok_bytes": len(t_bytes),
        "deployed": [str(p) for p in targets],
    }
