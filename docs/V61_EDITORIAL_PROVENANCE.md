# Curator OS v6.1 — Editorial Provenance & Compliance Report

**Schema Version:** `6.1.0`  
**Repository:** `https://github.com/melocalex/Curator-OS`  
**Golden Rule:** *Curator OS should make you fall in love with a game before you even press Play — without ever fabricating evidence, erasing attribution, or redistributing restricted content.*

---

## 1. Evidence Layers & Strict Separation

Curator OS v6.1 enforces a hard boundary between **historical/editorial facts** and **community player perspectives** across storage, binary indexes, and the `640×480` UI:

| Evidence Type | Source Datasets | Binary Representation | UI Visual Treatment |
| :--- | :--- | :--- | :--- |
| **Manually Curated Dossiers** (`tier = "curated"`) | `curator-data/deep_dossiers.json` (41 flagship entries) | `curator_store.cdb3` (`enrich_tier = 2`) | Protected from overwrite; `Curated Dossier · Sources Cited` badge |
| **Bilingual Research Dossiers** (`tier = "v6_anthropic_bilingual"`) | 6,079 dossiers generated from grounded Wikipedia/Wikidata/editorial metadata (`deep_dossiers.json`) | `curator_store.cdb3` (`6,115 / 6,120` = `99.9%` coverage) | `Sobre`, `História`, `Você Sabia?`, `Editorial Highlights` (`P->accent` bar) |
| **Verified Contemporary Press Reviews** (`kind = 1`) | `curator-data/verified_opinions.json` | `curator_store.cdb3` `Cdb3Opinion` | `Verified review` / `via Wikipedia` badge with publication, year, and original score scale |
| **Verified vs. Reported Secrets** | `curator-data/secrets_legends.json` (281 entries normalized to `VERIFIED_FACT` / `UNCONFIRMED_DEBUNKED`) | `secrets_pack.bin` (CSP1 `kind=1`, lazy on-demand disk reads when `>44 KiB`) | Explicit `Verified Fact` vs. `Reported / Unconfirmed` tag — community posts about cheats/secrets NEVER upgrade to verified fact automatically |
| **Structured Community Insights** | `curator-data/community_insights.json` (4,747 deduplicated insights across 1,922 games from X API v2 EN/PT/JA/ES/FR collection) | `v6_discovery.bin` (CSP1 `kind=6`) | `Why People Love It · Community Perspective` (`P->positive` bar), controlled quality chips (`comm_qual_mask` vs. `edit_qual_mask`), explicit conflicting-opinion indicator |
| **Documented Game Relationships** | `curator-data/relations_v21.json` (14,339 verified local links: sequels, ports, TecToy adaptations) | `curator_store.cdb3` `Cdb3Relation` | Tagged `Documented · Other version / Same franchise / Same developer` |
| **Algorithmic Shared-Quality Matches** | `v6_discovery.bin` `AdjRec[]` (`8,560` local links across `2,540` games) | `v6_discovery.bin` (CSP1 `kind=6`) | Explicitly tagged `If you love this · Algorithmic match` with exact shared quality labels — strictly separated from documented relations |
| **Entity Logos & Creator Portraits** | Wikimedia Commons / Wikipedia (`entity_art_attribution.json`, 90 verified logos & portraits across 48 studios + 48 creators) | `v6_entities.bin` + `/r565_entities/*.r565` | Full Commons filename, license, author, and URL tracked in `curator-data/entity_art_attribution.json` |

---

## 2. Third-Party Social Content Compliance Policy

In accordance with third-party platform terms and copyright obligations:

1. **No bulk verbatim social dumps in GitHub:** Publicly tracked files (`community_insights.json`, `verified_opinions.json`, `voices_v6.json`, `hidden_gems_radar.json`, `brazil_memory_shelf.json`) **do not redistribute raw verbatim third-party social post bodies**.
2. **Compliant derived representation:** Every community insight retains:
   - Exact resolved `game_id` and `platform`
   - Real `source_platform` (`"x"`), `source_post_id`, `source_permalink`, and `created_at`
   - Original language metadata (`original_language`: `en`, `pt`, `ja`, `es`, `fr`, etc.)
   - Structured classification (`sentiment`, `main_topic`, `attributes` from the 14 controlled qualities, `is_recommendation`, `is_personal_memory`, `compares_other_game`, `has_unverified_claim`, `verification_status`)
   - **Original Curator OS bilingual editorial summary** (`summary_pt`, `summary_en`)
3. **Multilingual handling:** Posts collected in `JA`, `ES`, and `FR` were translated cleanly into PT-BR and EN during local ingestion, scrubbed of CJK/emoji glyphs unsupported by the handheld Latin font, and tagged with their preserved `original_language` code.
4. **Zero fabricated opinions:** No LLM is ever permitted to invent player quotes, user reviews, or synthetic social engagement counts.

---

## 3. Protection of Manually Curated Records

- `tools/build_v6_packs.py` checks `cur.get("tier") == "curated"` on all 41 manually authored dossiers in `deep_dossiers.json`.
- Curated prose (`hook_*`, `why_*`, `play_*`, `dev_*`, `launch_*`, `legacy_*`) is **never overwritten**; only empty additive sections (`audio_*`, `world_*`, `versions_*`, `trivia_*`) are optionally enriched.

---

## 4. Public Repository Hygiene & Exclusion Policy

The GitHub distribution is verified to exclude:
- **Zero ROMs** (`roms/`, `*.nes`, `*.sfc`, `*.smc`, `*.md`, `*.gen`, `*.gba`, `*.gb`, `*.gbc`, `*.sms`, `*.gg`, `*.32x`, `*.ngc`)
- **Zero BIOS files**
- **Zero API keys, tokens, or credentials** (`.env`, `*.rtf`, key files strictly gitignored and scanned before push)
- **Zero private caches or raw SQLite social dumps** (`cache/`, `*.sqlite3`, `*.cdb`, `backups/`)
- **Zero unverified or copyrighted binary image dumps** (`*.r565`, `*.cdb3`, `*.idx`, `*.bin` built reproducibly from open metadata via `python3 tools/build_discovery_engine.py && python3 curator_store_v3.py`)

All open knowledge datasets in `curator-data/` are hashed with SHA-256 in [`curator-data/discovery_manifest.json`](../curator-data/discovery_manifest.json) for reproducible offline verification.
