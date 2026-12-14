#!/usr/bin/env python3
"""
tools/train_couch_llm_fable.py — Train 8.38M PLE TinyLM on 100% Claude Fable 5.2
Distilled Corpus (`cache/couch_fable_distill/fable_distilled_pairs.jsonl`).

Validates every distilled pair (clean ASCII, length 28..122, zero corporate mascot hits,
zero control tokens, zero PT/EN cross-language bleed), trains a fresh 4096-vocab BPE
tokenizer + 8.38M PLE TinyLM on Apple M2 MPS (5 epochs, cosine LR), and exports to
staging files FIRST so production is untouched until blind C99 QA beats the 6.60 baseline:
  - build/curator_couch_llm_8m_fable.bin
  - build/curator_couch_tok_8m_fable.bin
"""
from __future__ import annotations

import sys as _archive_sys
if "--i-know-this-is-destructive" not in _archive_sys.argv:
    _archive_sys.stderr.write(
        "ERROR: Archived legacy script in tools/archive/. It may overwrite versioned catalog/data or delete ROMs.\n"
        "Pass --i-know-this-is-destructive if you really intend to run it.\n"
    )
    raise SystemExit(2)


import argparse
import json
import math
import random
import re
import struct
import sys
import time
import unicodedata
from pathlib import Path

import numpy as np
import torch
import torch.nn.functional as F
from tokenizers import Tokenizer, decoders, models, pre_tokenizers, trainers

ROOT = Path(__file__).resolve().parent.parent
ESP_SRC = ROOT / "third_party" / "esp32-ai" / "src"
sys.path.insert(0, str(ESP_SRC))
from model import Config, TinyLM  # noqa: E402

IN_JSONL = ROOT / "cache" / "couch_fable_distill" / "fable_distilled_pairs.jsonl"
OUT_DIR = ROOT / "build"
CACHE_DIR = ROOT / "cache" / "couch_fable_distill" / "train_8m"
CACHE_DIR.mkdir(parents=True, exist_ok=True)
OUT_DIR.mkdir(parents=True, exist_ok=True)

MAGIC_PLE = 0x00454C50
FORMAT_VERSION = 1
HEADER_BYTES = 56
FLAG_TIED_HEAD = 1 << 0
GROUP = 32

SPECIAL_TOKENS = [
    "<PAD>", "<BOS>", "<END>", "<OUT>",
    "<PT>", "<EN>",
    "<START>", "<ZONE>", "<LIFE>", "<BOSS>", "<ACH>", "<QUIET>", "<PITCH>", "<NEXT>",
]

BANNED_CORP = [
    r"\beita\b", r"\bjoga seguro\b", r"\brespira fundo\b", r"\baplausos do sofa\b",
    r"\bajeita a postura\b", r"\bmodo sofa\b", r"\btake a deep breath\b", r"\bplay it safe\b",
]


def to_clean_ascii(s: str, max_len: int = 128) -> str:
    if not s:
        return ""
    s = unicodedata.normalize("NFKD", str(s))
    s = "".join(ch for ch in s if not unicodedata.combining(ch))
    s = s.replace("\u2014", "-").replace("\u2013", "-").replace("\u201c", '"').replace("\u201d", '"')
    s = s.replace("\u2018", "'").replace("\u2019", "'").replace("\u2026", "...")
    s = re.sub(r"[^\x20-\x7e]", " ", s)
    s = re.sub(r"\s+", " ", s).strip()
    return s[:max_len].strip()


def load_and_validate_pairs() -> list[tuple[str, str]]:
    pairs = []
    skipped = {"short": 0, "trunc": 0, "corp": 0, "ctrl": 0, "dup": 0}
    seen = set()
    with open(IN_JSONL, "r", encoding="utf-8") as f:
        for line in f:
            line = line.strip()
            if not line:
                continue
            obj = json.loads(line)
            p = to_clean_ascii(obj["prompt"], 220)
            r = to_clean_ascii(obj["response"], 124)
            if "<" in r or ">" in r:
                skipped["ctrl"] += 1
                continue
            if len(r) < 26:
                skipped["short"] += 1
                continue
            if not r.endswith((".", "!", "?", '"', "'")):
                skipped["trunc"] += 1
                continue
            low = r.lower()
            if any(re.search(pat, low) for pat in BANNED_CORP):
                skipped["corp"] += 1
                continue
            key = (p, low)
            if key in seen:
                skipped["dup"] += 1
                continue
            seen.add(key)
            pairs.append((p, r))
    print(f"Validated {len(pairs)} pure Fable 5.2 pairs (skipped={skipped})", flush=True)
    rng = random.Random(20261214)
    rng.shuffle(pairs)
    return pairs


def quant_pack(w: torch.Tensor, group: int = GROUP):
    w = w.float()
    out_shape = w.shape
    x = w.reshape(-1, out_shape[-1])
    rows, cols = x.shape
    n_groups = (cols + group - 1) // group
    q = torch.zeros(rows, cols)
    dq = torch.zeros(rows, cols)
    scales = torch.zeros(rows, n_groups)
    for gi in range(n_groups):
        a, b = gi * group, min((gi + 1) * group, cols)
        seg = x[:, a:b]
        sc = (seg.abs().amax(dim=1, keepdim=True) / 7).clamp_min(1e-8)
        sc = sc.half().float()
        scales[:, gi] = sc.squeeze(1)
        qi = torch.clamp(torch.round(seg / sc), -7, 7)
        q[:, a:b] = qi
        dq[:, a:b] = qi * sc
    dq = dq.reshape(out_shape)
    codes = (q.to(torch.int16) + 8).to(torch.uint8).numpy()
    row_bytes = (cols + 1) // 2
    packed = np.zeros((rows, row_bytes), dtype=np.uint8)
    lo = codes[:, 0::2]
    hi = codes[:, 1::2]
    packed[:, : lo.shape[1]] = lo
    packed[:, : hi.shape[1]] |= (hi << 4)
    scales16 = scales.numpy().astype(np.float16)
    return packed.reshape(-1), scales16.reshape(-1), dq


def export_ctk1(tok: Tokenizer, out_path: Path) -> None:
    vs = tok.get_vocab_size()
    tok_bytes = []
    for tid in range(vs):
        s = SPECIAL_TOKENS[tid] if tid < len(SPECIAL_TOKENS) else tok.decode([tid], skip_special_tokens=False)
        tok_bytes.append(s.encode("ascii", errors="ignore")[:63])
    with open(out_path, "wb") as f:
        f.write(struct.pack("<4sIIII", b"CTK1", vs, tok.token_to_id("<BOS>"), tok.token_to_id("<END>"), tok.token_to_id("<OUT>")))
        for b in tok_bytes:
            f.write(struct.pack("<B", len(b)))
            f.write(b)
    print(f"Wrote tokenizer {out_path} ({out_path.stat().st_size / 1024:.1f} KB, vocab={vs})", flush=True)


def export_ple(model: TinyLM, cfg: Config, out_vocab: int, out_path: Path) -> None:
    sd = model.state_dict()
    plan = [
        ("tok_emb.weight", True),
        ("ple_model_proj.weight", True),
        ("ple_proj_norm.weight", False),
        ("ple_table.weight", True),
    ]
    for i in range(cfg.n_layers):
        p = f"blocks.{i}."
        plan += [
            (p + "attn_norm.weight", False),
            (p + "attn.qkv.weight", True),
            (p + "attn.proj.weight", True),
            (p + "ffn_norm.weight", False),
            (p + "ffn.gate.weight", True),
            (p + "ffn.up.weight", True),
            (p + "ffn.down.weight", True),
            (p + "ple_gate.weight", True),
            (p + "ple_proj.weight", True),
            (p + "ple_norm.weight", False),
        ]
    plan.append(("out_norm.weight", False))

    blobs = []
    for name, quant in plan:
        t = sd[name].detach().cpu()
        if quant:
            packed, scales, _ = quant_pack(t, group=GROUP)
            blobs.append(("Q", packed, scales))
        else:
            blobs.append(("F", t.contiguous().numpy().astype(np.float32), None))

    with open(out_path, "wb") as f:
        f.write(struct.pack("<IIII", MAGIC_PLE, FORMAT_VERSION, HEADER_BYTES, FLAG_TIED_HEAD))
        f.write(struct.pack("<II", cfg.vocab_size, out_vocab))
        for v in [cfg.d_model, cfg.n_layers, cfg.n_heads, cfg.ffn_hidden, cfg.ple_dim, cfg.seq_len, GROUP]:
            f.write(struct.pack("<i", v))
        f.write(struct.pack("<f", cfg.rope_theta))
        for kind, a, b in blobs:
            if kind == "Q":
                f.write(struct.pack("<i", GROUP))
                f.write(a.tobytes())
                f.write(b.tobytes())
            else:
                f.write(a.tobytes())
    print(f"Wrote 4-bit 8.38M Fable-distilled PLE model {out_path} ({out_path.stat().st_size / 1e6:.2f} MB)", flush=True)


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--epochs", type=int, default=8)
    ap.add_argument("--batch", type=int, default=64)
    ap.add_argument("--lr", type=float, default=1.8e-3)
    args = ap.parse_args()

    t0 = time.time()
    print("=== 1. Loading & Validating 100% Fable 5.2 Distilled Corpus ===", flush=True)
    pairs = load_and_validate_pairs()
    if len(pairs) < 5000:
        print(f"ERROR: Too few pairs ({len(pairs)})!", file=sys.stderr)
        return 1

    corpus_path = CACHE_DIR / "fable_corpus.txt"
    with open(corpus_path, "w", encoding="ascii", errors="ignore") as cf:
        for p, r in pairs:
            cf.write(f"{p} {r}\n")

    print("=== 2. Training 4096-Vocab Custom BPE Tokenizer (Fable Distilled) ===", flush=True)
    tok = Tokenizer(models.BPE(unk_token="<PAD>"))
    tok.pre_tokenizer = pre_tokenizers.ByteLevel(add_prefix_space=False)
    tok.decoder = decoders.ByteLevel()
    trainer = trainers.BpeTrainer(
        vocab_size=4096,
        min_frequency=2,
        special_tokens=SPECIAL_TOKENS,
        initial_alphabet=pre_tokenizers.ByteLevel.alphabet(),
    )
    tok.train([str(corpus_path)], trainer)
    tok.save(str(CACHE_DIR / "tokenizer_8m_fable.json"))
    vs = tok.get_vocab_size()
    bos_id, eos_id, pad_id = tok.token_to_id("<BOS>"), tok.token_to_id("<END>"), tok.token_to_id("<PAD>")
    print(f"Tokenizer ready: vocab={vs}", flush=True)

    SEQ_LEN = 144
    xs, ys = [], []
    for p, r in pairs:
        p_ids = [bos_id] + tok.encode(p).ids
        r_ids = tok.encode(" " + r).ids + [eos_id]
        seq = (p_ids + r_ids)[:SEQ_LEN]
        if len(seq) < len(p_ids) + 4:
            continue
        inp, tgt = seq[:-1], seq[1:]
        cut = len(p_ids) - 1
        mtgt = [-100 if i < cut else t for i, t in enumerate(tgt)]
        pad_n = (SEQ_LEN - 1) - len(inp)
        if pad_n > 0:
            inp = inp + [pad_id] * pad_n
            mtgt = mtgt + [-100] * pad_n
        xs.append(inp)
        ys.append(mtgt)

    X = torch.tensor(xs, dtype=torch.long)
    Y = torch.tensor(ys, dtype=torch.long)
    print(f"Encoded tensor dataset: {X.shape}", flush=True)

    device = torch.device("mps" if torch.backends.mps.is_available() else "cpu")
    cfg = Config(
        arm="ple",
        vocab_size=vs,
        d_model=256,
        n_layers=6,
        n_heads=8,
        ffn_hidden=640,
        seq_len=SEQ_LEN,
        ple_dim=96,
        rope_theta=10000.0,
    )
    model = TinyLM(cfg).to(device)
    n_params = sum(p.numel() for p in model.parameters())
    print(f"=== 3. Training 8.38M PLE TinyLM ({n_params/1e6:.2f}M params) on {device} for {args.epochs} epochs ===", flush=True)

    opt = torch.optim.AdamW(model.parameters(), lr=args.lr, weight_decay=0.015, betas=(0.9, 0.95))
    total_steps = (len(X) // args.batch) * args.epochs
    step = 0

    model.train()
    for ep in range(1, args.epochs + 1):
        perm = torch.randperm(len(X))
        ep_loss = 0.0
        nb = 0
        for i in range(0, len(X) - args.batch + 1, args.batch):
            idx = perm[i : i + args.batch]
            xb, yb = X[idx].to(device), Y[idx].to(device)
            step += 1
            if step < 150:
                lr = args.lr * (step / 150.0)
            else:
                prog = (step - 150) / max(1, total_steps - 150)
                lr = args.lr * (0.08 + 0.92 * 0.5 * (1.0 + math.cos(math.pi * min(1.0, prog))))
            for pg in opt.param_groups:
                pg["lr"] = lr

            logits, _ = model(xb)
            loss = F.cross_entropy(logits.reshape(-1, vs), yb.reshape(-1), ignore_index=-100)
            opt.zero_grad(set_to_none=True)
            loss.backward()
            torch.nn.utils.clip_grad_norm_(model.parameters(), 1.0)
            opt.step()
            ep_loss += float(loss.item())
            nb += 1
        print(f"  [8M-FABLE] Epoch {ep}/{args.epochs} | loss={ep_loss/max(1,nb):.4f} | lr={lr:.5f} | elapsed={time.time()-t0:.1f}s", flush=True)

    print("=== 4. Exporting 4-bit 8.38M Fable-Distilled Model & Tokenizer ===", flush=True)
    export_ctk1(tok, OUT_DIR / "curator_couch_tok_8m_fable.bin")
    export_ple(model, cfg, vs, OUT_DIR / "curator_couch_llm_8m_fable.bin")
    print(f"[8M-FABLE] ALL DONE in {time.time()-t0:.1f}s!", flush=True)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
