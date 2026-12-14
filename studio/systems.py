"""Complete console/system registry for TreeFrogUI (R36HD / R36SX / SF3000 / GB350)."""
from __future__ import annotations

from dataclasses import dataclass, field


@dataclass(frozen=True)
class SystemDef:
    id: str
    name: str
    short: str
    folders: tuple[str, ...]
    extensions: tuple[str, ...]
    thumbnail_repos: tuple[str, ...]
    romhacking_platform: str = ""
    snes_header_aware: bool = False
    nes_header_aware: bool = False
    archive_only: bool = False
    color: str = "#6366f1"


SYSTEMS: list[SystemDef] = [
    SystemDef(
        id="gba",
        name="Game Boy Advance",
        short="GBA",
        folders=("gba", "GBA", "mgba", "gbaf", "gbav", "gbac"),
        extensions=(".gba", ".zip"),
        thumbnail_repos=("Nintendo_-_Game_Boy_Advance",),
        romhacking_platform="10",
        color="#7c3aed",
    ),
    SystemDef(
        id="snes",
        name="Super Nintendo",
        short="SNES",
        folders=("snes", "SFC", "snes02", "snesz"),
        extensions=(".sfc", ".smc", ".fig", ".swc", ".zip"),
        thumbnail_repos=("Nintendo_-_Super_Nintendo_Entertainment_System",),
        romhacking_platform="9",
        snes_header_aware=True,
        color="#8b5cf6",
    ),
    SystemDef(
        id="ps1",
        name="PlayStation",
        short="PS1",
        folders=("ps1", "PS", "psx", "ps1r", "qpsx"),
        extensions=(".chd", ".pbp", ".cue", ".bin", ".iso", ".img", ".m3u"),
        thumbnail_repos=("Sony_-_PlayStation",),
        romhacking_platform="17",
        color="#3b82f6",
    ),
    SystemDef(
        id="sega",
        name="Mega Drive / Genesis",
        short="MD",
        folders=("sega", "MD", "gpgx"),
        extensions=(".md", ".gen", ".smd", ".bin", ".zip"),
        thumbnail_repos=("Sega_-_Mega_Drive_-_Genesis",),
        romhacking_platform="11",
        color="#2563eb",
    ),
    SystemDef(
        id="gb",
        name="Game Boy / Color",
        short="GB/C",
        folders=("gb", "GB", "GBC", "gbc", "dblcherrygb", "gbgb", "gbb"),
        extensions=(".gbc", ".gb", ".sgb", ".zip"),
        thumbnail_repos=(
            "Nintendo_-_Game_Boy_Color",
            "Nintendo_-_Game_Boy",
        ),
        romhacking_platform="8",
        color="#10b981",
    ),
    SystemDef(
        id="nes",
        name="Nintendo (NES / FC)",
        short="NES",
        folders=("nes", "NES", "FC", "nesq", "nest"),
        extensions=(".nes", ".unf", ".unif", ".zip"),
        thumbnail_repos=("Nintendo_-_Nintendo_Entertainment_System",),
        romhacking_platform="1",
        nes_header_aware=True,
        color="#ef4444",
    ),
    SystemDef(
        id="sms",
        name="Master System",
        short="SMS",
        folders=("SMS", "sms"),
        extensions=(".sms", ".zip"),
        thumbnail_repos=("Sega_-_Master_System_-_Mark_III",),
        romhacking_platform="6",
        color="#0ea5e9",
    ),
    SystemDef(
        id="gg",
        name="Game Gear",
        short="GG",
        folders=("gg", "GG"),
        extensions=(".gg", ".zip"),
        thumbnail_repos=("Sega_-_Game_Gear",),
        romhacking_platform="7",
        color="#14b8a6",
    ),
    SystemDef(
        id="pce",
        name="PC Engine / TG-16",
        short="PCE",
        folders=("pce", "PCE", "pcesgx"),
        extensions=(".pce", ".sgx", ".chd", ".cue", ".zip"),
        thumbnail_repos=("NEC_-_PC_Engine_-_TurboGrafx_16",),
        romhacking_platform="4",
        color="#f97316",
    ),
    SystemDef(
        id="ngpc",
        name="Neo Geo Pocket Color",
        short="NGPC",
        folders=("ngpc", "NGPC"),
        extensions=(".ngc", ".ngp", ".zip"),
        thumbnail_repos=(
            "SNK_-_Neo_Geo_Pocket_Color",
            "SNK_-_Neo_Geo_Pocket",
        ),
        romhacking_platform="26",
        color="#eab308",
    ),
    SystemDef(
        id="wswan",
        name="WonderSwan / Color",
        short="WS",
        folders=("wswan", "WSC", "wsc"),
        extensions=(".wsc", ".ws", ".zip"),
        thumbnail_repos=(
            "Bandai_-_WonderSwan_Color",
            "Bandai_-_WonderSwan",
        ),
        romhacking_platform="21",
        color="#ec4899",
    ),
    SystemDef(
        id="segacd",
        name="Sega CD",
        short="SCD",
        folders=("segacd",),
        extensions=(".chd", ".cue", ".iso", ".bin", ".m3u"),
        thumbnail_repos=("Sega_-_Mega-CD_-_Sega_CD",),
        romhacking_platform="20",
        color="#1d4ed8",
    ),
    SystemDef(
        id="32x",
        name="Sega 32X",
        short="32X",
        folders=("32x",),
        extensions=(".32x", ".bin", ".zip"),
        thumbnail_repos=("Sega_-_32X",),
        romhacking_platform="19",
        color="#4f46e5",
    ),
    SystemDef(
        id="a26",
        name="Atari 2600",
        short="A2600",
        folders=("a26", "ATARI"),
        extensions=(".a26", ".bin", ".zip"),
        thumbnail_repos=("Atari_-_2600",),
        romhacking_platform="32",
        color="#d97706",
    ),
    SystemDef(
        id="a78",
        name="Atari 7800",
        short="A7800",
        folders=("a78",),
        extensions=(".a78", ".bin", ".zip"),
        thumbnail_repos=("Atari_-_7800",),
        color="#b45309",
    ),
    SystemDef(
        id="lnx",
        name="Atari Lynx",
        short="LYNX",
        folders=("lnx",),
        extensions=(".lnx", ".o", ".zip"),
        thumbnail_repos=("Atari_-_Lynx",),
        color="#ca8a04",
    ),
    SystemDef(
        id="arcade",
        name="Arcade (MAME / NeoGeo / CPS)",
        short="ARC",
        folders=("m2k", "MAME", "neogeo", "cps1", "cps2", "cps3", "geolith"),
        extensions=(".zip",),
        thumbnail_repos=("FBNeo_-_Arcade_Games", "MAME"),
        archive_only=True,
        color="#f43f5e",
    ),
    SystemDef(
        id="fds",
        name="Famicom Disk System",
        short="FDS",
        folders=("fds",),
        extensions=(".fds", ".zip"),
        thumbnail_repos=("Nintendo_-_Family_Computer_Disk_System",),
        color="#dc2626",
    ),
    SystemDef(
        id="vb",
        name="Virtual Boy",
        short="VB",
        folders=("vb",),
        extensions=(".vb", ".vboy", ".zip"),
        thumbnail_repos=("Nintendo_-_Virtual_Boy",),
        color="#991b1b",
    ),
    SystemDef(
        id="pokem",
        name="Pokemon Mini",
        short="PKM",
        folders=("pokem",),
        extensions=(".min", ".zip"),
        thumbnail_repos=("Nintendo_-_Pokemon_Mini",),
        color="#facc15",
    ),
]

FOLDER_TO_SYSTEM: dict[str, SystemDef] = {}
SYSTEM_BY_ID: dict[str, SystemDef] = {}
for _s in SYSTEMS:
    SYSTEM_BY_ID[_s.id] = _s
    for _f in _s.folders:
        FOLDER_TO_SYSTEM[_f] = _s
        FOLDER_TO_SYSTEM[_f.lower()] = _s


def resolve_system(folder_name: str) -> SystemDef | None:
    return FOLDER_TO_SYSTEM.get(folder_name) or FOLDER_TO_SYSTEM.get(folder_name.lower())


def is_rom_file(filename: str, system: SystemDef) -> bool:
    if filename.startswith(".") or filename.startswith("._"):
        return False
    low = filename.lower()
    if low in ("filelist.csv", "desktop.ini", "thumbs.db", "gamelist.xml"):
        return False
    return any(low.endswith(ext) for ext in system.extensions)
