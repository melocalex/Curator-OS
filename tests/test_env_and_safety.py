"""Phase 0 tests: unified API key loading, zero Desktop/keys leaks, strict KEY=VALUE parsing, unified pricing."""
from __future__ import annotations

import os
import stat
import subprocess
import sys
from pathlib import Path

import pytest

REPO = Path(__file__).resolve().parent.parent
if str(REPO) not in sys.path:
    sys.path.insert(0, str(REPO))

from studio.env_config import (  # noqa: E402
    atomic_write_text,
    calculate_unified_cost_usd,
    load_api_key,
    load_provider_key,
)


def test_zero_desktop_keys_references():
    for folder in ("tools", "studio", "pipeline"):
        res = subprocess.run(
            ["git", "grep", "-n", "Desktop/keys", folder],
            cwd=str(REPO),
            capture_output=True,
            text=True,
        )
        assert res.stdout.strip() == "", f"Found legacy Desktop/keys reference:\n{res.stdout}"


def test_load_api_key_strict_exact_name_only(tmp_path, monkeypatch):
    monkeypatch.delenv("ANTHROPIC_API_KEY", raising=False)
    monkeypatch.delenv("GEMINI_API_KEY", raising=False)
    # Multi-key file with an unlabelled key MUST NOT be guessed across providers
    kf = tmp_path / "keys.txt"
    kf.write_text("GEMINI_API_KEY=AIzaFAKE12345678901234567890\nUNLABELLED_SECRET_12345678901234567890\n", encoding="utf-8")
    assert load_api_key("GEMINI_API_KEY", key_file=kf, repo_root=tmp_path) == "AIzaFAKE12345678901234567890"
    assert load_api_key("ANTHROPIC_API_KEY", key_file=kf, repo_root=tmp_path) is None
    with pytest.raises(RuntimeError, match="ANTHROPIC_API_KEY"):
        load_api_key("ANTHROPIC_API_KEY", key_file=kf, repo_root=tmp_path, required=True)


def test_load_provider_reads_dotenv_for_x_and_ra(tmp_path, monkeypatch):
    monkeypatch.delenv("X_BEARER_TOKEN", raising=False)
    monkeypatch.delenv("RA_API_KEY", raising=False)
    (tmp_path / ".env").write_text(
        'X_BEARER_TOKEN="AAAATESTTOKEN1234567890"\nRA_API_KEY=RAKEY1234567890\n',
        encoding="utf-8",
    )
    assert load_provider_key("x", repo_root=tmp_path) == "AAAATESTTOKEN1234567890"
    assert load_provider_key("ra", repo_root=tmp_path) == "RAKEY1234567890"


def test_atomic_write_text_sets_0600_mode(tmp_path):
    p = tmp_path / "secret.json"
    atomic_write_text(p, '{"ok": true}', mode=0o600)
    assert p.read_text("utf-8") == '{"ok": true}'
    assert stat.S_IMODE(p.stat().st_mode) == 0o600


def test_unified_pricing_batch_is_half_of_standard():
    std = calculate_unified_cost_usd("claude-fable-5-2", 1_000_000, 1_000_000, batch=False)
    bat = calculate_unified_cost_usd("claude-fable-5-2", 1_000_000, 1_000_000, batch=True)
    assert std == pytest.approx(48.0, rel=1e-4)
    assert bat == pytest.approx(24.0, rel=1e-4)
