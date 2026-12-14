"""Unified environment, API key loading, pricing table, and atomic file I/O for Curator OS.

Security rules:
- Exact variable name lookup ONLY (never guesses keys by line shape or regex).
- Reads exported environment variables first, then `<repo>/.env` (`KEY=VALUE`).
- Optional `--key-file` MUST use strict `NAME=VALUE` format (no shared RTF/Desktop files).
- Atomic writes (`tmp + fsync + os.replace`) with optional strict `0o600` permissions.
"""
from __future__ import annotations

import os
import tempfile
from pathlib import Path
from typing import Any

REPO_ROOT = Path(__file__).resolve().parent.parent

PROVIDER_ENV_VARS: dict[str, str] = {
    "gemini": "GEMINI_API_KEY",
    "anthropic": "ANTHROPIC_API_KEY",
    "openrouter": "OPENROUTER_API_KEY",
    "xai": "XAI_API_KEY",
    "openai": "OPENAI_API_KEY",
    "x": "X_BEARER_TOKEN",
    "retroachievements": "RA_API_KEY",
    "ra": "RA_API_KEY",
}

PLACEHOLDER_PREFIXES = ("your_", "YOUR_", "replace_me", "changeme")

# Single unified reference pricing table (USD per 1M tokens, standard non-batch rates).
# Batch API 50% discount is applied via `batch=True` in `calculate_unified_cost_usd`.
UNIFIED_PRICING_PER_M: dict[str, dict[str, float]] = {
    "claude-fable-5-2": {"input": 8.00, "output": 40.00, "cached_input": 0.20, "cache_write": 10.00, "grounding_per_1k_req": 0.0},
    "claude-haiku-5-5": {"input": 0.80, "output": 4.00, "cached_input": 0.08, "cache_write": 1.00, "grounding_per_1k_req": 0.0},
    "claude-sonnet-5-5": {"input": 2.00, "output": 10.00, "cached_input": 0.20, "cache_write": 2.50, "grounding_per_1k_req": 0.0},
    "claude-opus-5-5": {"input": 4.00, "output": 20.00, "cached_input": 0.20, "cache_write": 5.00, "grounding_per_1k_req": 0.0},
    "claude-haiku-4-5": {"input": 1.00, "output": 5.00, "cached_input": 0.10, "cache_write": 1.25, "grounding_per_1k_req": 0.0},
    "flash": {"input": 0.30, "output": 2.50, "cached_input": 0.075, "grounding_per_1k_req": 35.0},
    "flash-lite": {"input": 0.10, "output": 0.40, "cached_input": 0.025, "grounding_per_1k_req": 35.0},
    "pro": {"input": 1.25, "output": 10.00, "cached_input": 0.3125, "grounding_per_1k_req": 35.0},
    "deepseek-v4-flash": {"input": 0.055, "output": 0.24, "cached_input": 0.02, "grounding_per_1k_req": 0.0},
    "grok-fast": {"input": 0.20, "output": 0.50, "cached_input": 0.02, "grounding_per_1k_req": 0.0},
}


def _is_placeholder(val: str) -> bool:
    v = val.strip()
    return (not v) or any(v.startswith(p) for p in PLACEHOLDER_PREFIXES)


def parse_env_file(path: Path) -> dict[str, str]:
    """Parse strict `NAME=VALUE` lines from a .env or key file (ignores comments/blank lines)."""
    out: dict[str, str] = {}
    if not path.is_file():
        return out
    for raw_line in path.read_text(encoding="utf-8", errors="ignore").splitlines():
        s = raw_line.strip()
        if not s or s.startswith("#"):
            continue
        if s.startswith("export "):
            s = s[7:].strip()
        if "=" not in s:
            continue
        k, v = s.split("=", 1)
        k = k.strip()
        v = v.strip().strip('"').strip("'")
        if k and not _is_placeholder(v):
            out[k] = v
    return out


def load_dotenv(repo_root: str | Path | None = None) -> dict[str, str]:
    """Load `<repo_root>/.env` into `os.environ` without overwriting existing env vars."""
    root = Path(repo_root) if repo_root else REPO_ROOT
    parsed = parse_env_file(root / ".env")
    loaded: dict[str, str] = {}
    for k, v in parsed.items():
        if k not in os.environ:
            os.environ[k] = v
            loaded[k] = v
    return loaded


def load_api_key(
    env_var: str,
    *,
    key_file: str | Path | None = None,
    repo_root: str | Path | None = None,
    required: bool = False,
) -> str | None:
    """Load an API key strictly by exact variable name from env, `.env`, or explicit `NAME=VALUE` key_file."""
    load_dotenv(repo_root)
    val = (os.environ.get(env_var) or "").strip()
    if not _is_placeholder(val):
        return val

    if key_file:
        kf = Path(key_file).expanduser()
        if not kf.is_file():
            if required:
                raise RuntimeError(f"Key file not found: {kf}. Set {env_var} in environment or .env.")
            return None
        parsed = parse_env_file(kf)
        kv = parsed.get(env_var, "").strip()
        if not _is_placeholder(kv):
            return kv
        if required:
            raise RuntimeError(
                f"{env_var} not found in {kf} (key files must use exact `NAME=VALUE` format, e.g. `{env_var}=...`)."
            )
        return None

    if required:
        raise RuntimeError(
            f"Missing required API key `{env_var}`. Export it in your shell or add `{env_var}=...` to `.env` (chmod 600)."
        )
    return None


def load_provider_key(
    provider: str,
    *,
    key_file: str | Path | None = None,
    repo_root: str | Path | None = None,
    required: bool = False,
) -> str | None:
    env_var = PROVIDER_ENV_VARS.get(provider.lower())
    if not env_var:
        raise ValueError(f"Unknown API provider: {provider!r}")
    return load_api_key(env_var, key_file=key_file, repo_root=repo_root, required=required)


def resolve_pricing_tier(model_name: str, custom_pricing: dict[str, Any] | None = None) -> dict[str, float]:
    if custom_pricing and model_name in custom_pricing:
        return dict(custom_pricing[model_name])
    low = (model_name or "").lower()
    if "fable" in low:
        return dict(UNIFIED_PRICING_PER_M["claude-fable-5-2"])
    if "claude-haiku-5" in low:
        return dict(UNIFIED_PRICING_PER_M["claude-haiku-5-5"])
    if "claude-sonnet-5" in low or "claude-sonnet-4" in low:
        return dict(UNIFIED_PRICING_PER_M["claude-sonnet-5-5"])
    if "claude-opus" in low:
        return dict(UNIFIED_PRICING_PER_M["claude-opus-5-5"])
    if "claude-haiku-4" in low:
        return dict(UNIFIED_PRICING_PER_M["claude-haiku-4-5"])
    if "deepseek" in low and ("flash" in low or "lite" in low or "v4" in low):
        return dict(UNIFIED_PRICING_PER_M["deepseek-v4-flash"])
    if "grok" in low and ("fast" in low or "mini" in low):
        return dict(UNIFIED_PRICING_PER_M["grok-fast"])
    if "lite" in low:
        return dict(UNIFIED_PRICING_PER_M["flash-lite"])
    if "pro" in low:
        return dict(UNIFIED_PRICING_PER_M["pro"])
    return dict(UNIFIED_PRICING_PER_M["flash"])


def calculate_unified_cost_usd(
    model_name: str,
    tokens_in: int,
    tokens_out: int,
    *,
    cached_tokens_in: int = 0,
    cache_write_tokens: int = 0,
    batch: bool = False,
    grounded_requests: int = 0,
    custom_pricing: dict[str, Any] | None = None,
) -> float:
    tier = resolve_pricing_tier(model_name, custom_pricing)
    mult = 0.5 if batch else 1.0
    uncached_in = max(0, int(tokens_in) - int(cached_tokens_in) - int(cache_write_tokens))
    in_cost = (uncached_in / 1_000_000.0) * tier["input"] * mult
    cached_cost = (max(0, int(cached_tokens_in)) / 1_000_000.0) * tier.get("cached_input", tier["input"] * 0.1) * mult
    write_cost = (max(0, int(cache_write_tokens)) / 1_000_000.0) * tier.get("cache_write", tier["input"] * 1.25) * mult
    out_cost = (max(0, int(tokens_out)) / 1_000_000.0) * tier["output"] * mult
    g_cost = (max(0, int(grounded_requests)) / 1000.0) * tier.get("grounding_per_1k_req", 0.0)
    return round(in_cost + cached_cost + write_cost + out_cost + g_cost, 6)


def atomic_write_bytes(path: str | Path, data: bytes, *, mode: int | None = None) -> Path:
    """Crash-safe atomic write (temp file in same directory -> flush + fsync -> os.replace)."""
    dst = Path(path)
    dst.parent.mkdir(parents=True, exist_ok=True)
    fd, tmp_name = tempfile.mkstemp(prefix=f".{dst.name}.", suffix=".tmp", dir=str(dst.parent))
    tmp_path = Path(tmp_name)
    try:
        if mode is not None:
            os.fchmod(fd, mode)
        with os.fdopen(fd, "wb") as f:
            f.write(data)
            f.flush()
            os.fsync(f.fileno())
        os.replace(tmp_path, dst)
        if mode is not None:
            os.chmod(dst, mode)
        return dst
    except Exception:
        try:
            tmp_path.unlink(missing_ok=True)
        except OSError:
            pass
        raise


def atomic_write_text(path: str | Path, text: str, *, mode: int | None = None, encoding: str = "utf-8") -> Path:
    return atomic_write_bytes(path, text.encode(encoding), mode=mode)


def _collection_count(obj: Any) -> int:
    if isinstance(obj, list):
        return len(obj)
    if isinstance(obj, dict):
        for k in ("items", "insights", "games", "entries", "records"):
            if k in obj and isinstance(obj[k], list):
                return len(obj[k])
        return len(obj)
    return 0


def safe_write_json_guarded(
    path: str | Path,
    obj: Any,
    *,
    force: bool = False,
    min_ratio: float = 0.90,
    indent: int | None = 2,
) -> Path:
    """Atomically write JSON, refusing to overwrite existing versioned data with >10% shrinkage unless force=True."""
    import json

    dst = Path(path)
    if dst.is_file() and not force:
        try:
            old_obj = json.loads(dst.read_text(encoding="utf-8"))
            old_n = _collection_count(old_obj)
            new_n = _collection_count(obj)
            if old_n >= 10 and new_n < int(old_n * min_ratio):
                raise RuntimeError(
                    f"Refusing to overwrite {dst.name}: new count ({new_n}) is below "
                    f"{int(min_ratio * 100)}% of existing ({old_n}). Pass --force to override."
                )
        except (ValueError, OSError):
            pass
    text = json.dumps(obj, ensure_ascii=False, indent=indent)
    return atomic_write_text(dst, text)


def compute_catalog_gen(sorted_game_ids: list[str]) -> int:
    """Deterministic non-zero uint32 generation hash over the CDB3-sorted game ID sequence.

    Shared by curator_store_v3.py and every binary pack builder (search, vectors, discovery,
    entities, voices, RA) so the C frontend can refuse misaligned packs cleanly.
    """
    import zlib

    payload = "\n".join(str(g) for g in sorted_game_ids).encode("utf-8")
    h = zlib.crc32(payload) & 0xFFFFFFFF
    return h if h != 0 else 1


def make_stable_collision_id(platform: str, norm_key: str, existing_ids: set[str], *, seed_text: str = "") -> str:
    """Deterministic game ID with platform+CRC32 collision suffix (never scan-order dependent)."""
    import zlib

    base = f"{platform}_{norm_key[:42]}"
    if base not in existing_ids:
        return base
    tag_src = f"{platform}:{norm_key}:{seed_text}".encode("utf-8")
    crc = zlib.crc32(tag_src) & 0xFFFFFFFF
    cand = f"{base}_{crc:08x}"
    attempt = 1
    while cand in existing_ids:
        crc2 = zlib.crc32(tag_src + f":{attempt}".encode("utf-8")) & 0xFFFFFFFF
        cand = f"{base}_{crc2:08x}"
        attempt += 1
    return cand

