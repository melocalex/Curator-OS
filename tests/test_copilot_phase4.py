"""Phase 4 tests: Co-Pilot pack language/entity filters, RichPresence lookup extraction & atomic pair-stamp promote."""
from __future__ import annotations

import json
import struct
import sys
from pathlib import Path

import pytest

REPO = Path(__file__).resolve().parent.parent
if str(REPO) not in sys.path:
    sys.path.insert(0, str(REPO))

from tools.build_fable_pack import check_entity_reference, check_language_match  # noqa: E402
from tools.copilot_promote import promote_copilot_pair, read_pair_stamp  # noqa: E402
from tools.distill_couch_fable import load_rich_presence_lookups  # noqa: E402


def test_fable_pack_language_and_entity_filters():
    assert check_language_match("Caralho, essa fase e muito boa mano!", "PT") is True
    assert check_language_match("Holy shit dude, this boss level is clean and retro!", "PT") is False
    assert check_language_match("Dude, this game and boss fight is clean as hell!", "EN") is True
    assert check_language_match("Mano, esse jogo e essa fase aqui sao muito boas para voce!", "EN") is False

    # Cross-franchise hallucination rejected unless explicit comparison
    assert check_entity_reference("Super Metroid is awesome in this room!", "Top Gear") is False
    assert check_entity_reference("Has a vibe like Super Metroid in this cavern!", "Top Gear") is True
    assert check_entity_reference("Top Gear on SNES has that classic speed!", "Top Gear") is True


def test_rich_presence_lookup_extraction(tmp_path):
    (tmp_path / "1.json").write_text(
        json.dumps(
            {
                "Success": True,
                "PatchData": {
                    "Title": "Sonic the Hedgehog",
                    "RichPresencePatch": (
                        "Lookup:Level\n"
                        "0x0000=Green Hill Act 1\n"
                        "0x0100=Labyrinth Act 1\n"
                        "Lookup:Boss\n"
                        "0x01=Dr. Robotnik Wrecking Ball\n"
                        "Display:\n@Level(0x10)\n"
                    ),
                },
            }
        ),
        encoding="utf-8",
    )
    rp = load_rich_presence_lookups(tmp_path)
    assert "sonicthehedgehog" in rp
    assert "Green Hill Act 1" in rp["sonicthehedgehog"]["zones"]
    assert "Dr. Robotnik Wrecking Ball" in rp["sonicthehedgehog"]["bosses"]


def test_copilot_promote_blocks_mismatched_stamps_and_deploys_matching_pair(tmp_path):
    m_path = tmp_path / "cand_llm.bin"
    t_path = tmp_path / "cand_tok.bin"
    b_dir = tmp_path / "build"
    sd_dir = tmp_path / "sd"
    sd_dir.mkdir()

    stamp_ok = 0x1234ABCD
    stamp_bad = 0xDEADBEEF

    m_path.write_bytes(b"PLE_PAYLOAD" + b"CPST" + struct.pack("<I", stamp_ok))
    t_path.write_bytes(b"CTK1" + b"\x00" * 16 + b"CPST" + struct.pack("<I", stamp_bad))
    assert read_pair_stamp(m_path) == stamp_ok
    assert read_pair_stamp(t_path) == stamp_bad

    # Mismatched pair MUST be refused!
    with pytest.raises(ValueError, match="mismatch"):
        promote_copilot_pair(m_path, t_path, build_dir=b_dir, sd_root=sd_dir)
    assert not (b_dir / "curator_couch_llm.bin").exists()

    # Matching pair deploys BOTH atomically to build/ and SD!
    t_path.write_bytes(b"CTK1" + b"\x00" * 16 + b"CPST" + struct.pack("<I", stamp_ok))
    res = promote_copilot_pair(m_path, t_path, build_dir=b_dir, sd_root=sd_dir)
    assert res["ok"] is True
    assert res["pair_stamp"] == "0x1234abcd"
    assert (b_dir / "curator_couch_llm.bin").is_file()
    assert (b_dir / "curator_couch_tok.bin").is_file()
    assert (sd_dir / "frogui" / "curator" / "curator_couch_llm.bin").is_file()
    assert (sd_dir / "frogui" / "curator" / "curator_couch_tok.bin").is_file()
