# Curator OS v6.1 — Phase 1 Data-Flow & Compliance Audit

Generated from direct inspection of the live repository, `curator-data/`, `cache/`, compiled binaries, and C99 frontend (`curator-os/`).

## 1. Actual Source-to-Frontend Data-Flow Map (Pre-v6.1 Baseline)

```mermaid
flowchart LR
    subgraph SRC["Local Ingestion Caches (gitignored)"]
        CAT["catalog.tsv (6,120)"]
        ANTH["dossiers_v1/*.json (6,115 bilingual)"]
        XDB["x_production_2200.sqlite3\n(7,165 raw / 4,758 clean translated)"]
        WIKI["multi_source_harvest.json (6,120)\n+ Wikimedia entity art (76 .r565)"]
    end

    subgraph JSON["Open Datasets in curator-data/ (GitHub)"]
        DD["deep_dossiers.json (6,120 · 38 MB)"]
        OPS["verified_opinions.json (2,468 games · 4,816 items)"]
        RELS["relations_v21.json (4,219 games · 14,339 edges)"]
        SECS["secrets_legends.json (277 games · 326 items)"]
        JRNS["curator_journeys.json (9 journeys · 51 stops)"]
        ENTS["entities_v6.json (96 entities)"]
        VOIC["voices_v6.json (720 cards)"]
        GAL["gallery_manifest.json (1,358 games)"]
    end

    subgraph BIN["Compiled Offline Binaries (gitignored, reproducible)"]
        CDB3["curator_store.cdb3 (49.1 MB / 850 KiB index)"]
        CSX["curator_search.idx (729.5 KiB · 13,910 terms)"]
        CSP3["secrets/journeys/hardware_pack.bin (49.6 KiB)"]
        V6E["v6_entities.bin (42.1 KiB)"]
        V6V["v6_voices.bin (246.8 KiB)"]
    end

    subgraph UI["C99 640x480 Frontend"]
        DET["Details: Sobre / História / Galeria / Opiniões / Relacionados"]
        HUB["SCR_VOICES + SCR_ENTITIES + SCR_ENTITY_DETAIL"]
        MUS["Museum: Acervo / Timeline / Percursos / Magazine"]
    end

    CAT & ANTH & WIKI --> DD --> CDB3 --> DET & MUS
    XDB --> OPS --> CDB3 --> DET
    ANTH --> RELS --> CDB3 --> DET
    ANTH & WIKI --> ENTS --> V6E --> HUB & DET
    XDB & ANTH --> VOIC --> V6V --> HUB
    SECS -. "Only 39/277 compiled (tag mismatch!)" .-> CSP3 --> DET
    JRNS --> CSP3 --> MUS
    GAL --> CDB3 --> DET
```

## 2. Concrete Gaps Identified Before Building v6.1

1. **No Structured Community Insights or Controlled Qualities:** `x_post_translations` (`4,758` clean bilingual posts across `1,922` games; `1,064` with ≥2 voices, `712` with ≥3 voices, `94` with ≥2 Portuguese voices) were previously flattened into plain quote strings with no sentiment/topic/quality extraction, no obscurity separation, and no anti-viral dominance cap.
2. **Third-Party Redistribution Compliance Risk on GitHub:** `curator-data/verified_opinions.json` (`4,463` X items) and `curator-data/voices_v6.json` (`720` items) previously stored translated third-party X post text directly inside public GitHub JSONs. Under v6.1, public GitHub packs store **compliant derived structured insights, controlled quality tags, original editorial summaries, and real source post IDs/permalinks**, while raw local X text remains strictly inside the gitignored local cache for personal handheld compilation.
3. **`secrets_legends.json` Tag Case Mismatch:** `281` of `326` secrets used lowercase `verified`/`reported` instead of uppercase `VERIFIED_FACT` / `UNCONFIRMED_DEBUNKED`, leaving `238` games' secrets JSON-only instead of compiled into `secrets_pack.bin`.
4. **No Dedicated Discovery Experiences:** Missing Hidden Gems Radar (`Why should I play this?`), Game Details *Why People Love It* quality breakdown separated from historical text, algorithmic *"If You Love This, Try..."* adjacent recommendations separated from documented relations, gated *Brazilian Memory Shelf*, and *Mystery Cartridge — Hidden Gem Edition*.
5. **Curated Data Protection Verified:** All `41` manually curated dossiers (`tier == "curated"`) are protected in `build_v6_packs.py` (never overwritten by AI prose) with pre-v6 backups intact in `backups/curator_data_pre_v6/`.
6. **6,120 Representation Verified:** `catalog.tsv` (`6,120`) == `deep_dossiers.json` (`6,120`) == `curator_store.cdb3` (`6,120`), with `invariant_library_minus_museum == 0` and `invariant_library_minus_timeline_all == 0`.
