# Curator OS v7 — Hidden Gems Discovery Coverage & Funnel Audit

**Catalog Audited:** `6,120` canonical games (`curator-data/catalog.tsv`)  
**Community Evidence Pool:** `4,747` deduplicated bilingual insights across `1,922` games (`0` unmatched game IDs, `1` short post dropped)  
**Previous v6.1 Qualified Radar Count:** `76` games (`62` community-qualified + `14` curated/press fallback)

---

## 1. Exact v6.1 Funnel Breakdown (Why Only 76 Games Qualified)

| Funnel Stage | Games Remaining | Drop-Off | Share of `1,922` Insights Pool |
| :--- | ---: | ---: | ---: |
| **1. Total catalog evaluated** | **6,120** | — | — |
| **2. Games with >=1 clean community insight** | **1,922** | `-4,198` (zero X posts) | `100.0%` |
| **3. Classified as positive under old narrow `POS_RE`** | **628** | **`-1,294`** | `32.7%` |
| **4. Survived blanket `MEGA_FRANCHISE_RE` / `pop > 64` ban** | **405** | **`-223`** | `21.1%` |
| **5. Survived negative-ratio gate (`<= 45%`)** | **402** | `-3` | `20.9%` |
| **6. Survived `gem_conf >= 2` + narrow 14-quality tag gates** | **94** | **`-308`** (`239` 1-voice no tag + `53` 1-voice 1 tag + `16` multi-voice no tag) | `4.9%` |
| **7. Survived `pos_evidence >= 28` + `obscurity >= 45`** | **62** (+ `14` curated/press = **`76`**) | **`-32`** | **`3.2%`** |

---

## 2. Largest Losses & Representative False Negatives

1. **Overly narrow sentiment classifier (`-1,294` games):**
   - Many enthusiastic or descriptive retro player posts (especially translated `JA/ES/FR/PT` posts and factual praise like *"just beat this, still holds up"* or *"arcade-perfect conversion"*) lacked a literal adjective from the old 40-word `POS_RE` list.
   - **False negatives lost here:** *Fantasy Zone II (SMS, 3 posts)*, *Galaxy Force (SMS, 5 posts)*, *Sítio do Picapau Amarelo (SMS, 6 posts)*, *Balloon Kid (GB, 4 posts)*, *Ristar (Mega Drive, 6 posts)*, *Dynamite Headdy (Mega Drive, 7 posts)*, *Little Samson (NES, 8 posts)*, *Drill Dozer (GBA, 4 posts)*.
2. **Single-voice specific recommendations & missed quality tags (`-308` games):**
   - **239 games** had a real positive post (`Ace of Aces` 148 likes, `California Games` 184 likes, `Psycho Fox`, `Fantasy Zone`, `Penguin Land`, `Bomber Raid`, `Black Belt`, `R-Type`) whose praise (*"favorite"*, *"arcade"*, *"beat it"*, *"great port"*) missed the 14 narrow regexes.
   - **53 games** had a **specific positive recommendation WITH a controlled quality tag** (*Mônica no Castelo do Dragão*, *Chapolim x Drácula*, *Wonder Boy in Monster Land*, *Zool*, *Bust-A-Move 4*, *Mario's Picross*, *Tomb Raider GBC*) yet were rejected solely for `conf == 1` instead of being surfaced transparently in a **Community Discoveries** category!
   - **16 games** had **2–3 independent positive voices** (*Fortified Zone*, *Godzilla: Domination!*, *Medabots*, *Demon Sword*, *Maniac Mansion*) that missed the 14 quality regexes.
3. **Blanket franchise exclusions (`-223` games):**
   - `MEGA_FRANCHISE_RE` rejected *every* title containing words like `mario`, `sonic`, `doom`, `shinobi`, `streets of rage`, `street fighter`, `phantasy star`, `metroid`, `donkey kong`, `castlevania`, `mega man` — wiping out genuinely overlooked spin-offs and rare console conversions (*Sonic Chaos SMS*, *Doom 32X*, *Mario's Picross GB*, *Donkey Kong '94 GB*, *Metroid II GB*, *Street Fighter II' TecToy SMS*, *Streets of Rage SMS*).
4. **Zero-post archival curiosities (`4,198` games):**
   - Games with verified unusual mechanics, hardware breakthroughs, regional TecToy/Japanese oddities, or rich curated history had no dedicated **Forgotten & Curious** discovery category.

---

## 3. Architectural Resolution in Curator OS v7

1. **Release-level blockbuster recognition** replaces blanket franchise bans (preserving exact exclusion of household blockbusters like *Super Mario World*, *Chrono Trigger*, *Sonic 2*, *ALTTP*, *SF2 SNES*, *DKC*, *Pokémon Emerald* while evaluating individual handheld/8-bit spin-offs on their own obscurity & evidence!).
2. **16 Controlled Discoverable Qualities** (`uint16_t` bitmask — adding `tight_arcade_feel` and `standout_port` mined directly from the missed-praise corpus).
3. **Three Honest Discovery Categories** inside the rebuilt **Discovery Vault** (`v6_discovery.bin` v2, zero extra top-level tabs):
   - **Certified Hidden Gems** — high-confidence overlooked gems.
   - **Community Discoveries** — specific player recommendations with explicit evidence strength (`1 detailed voice` vs `2+ independent voices`).
   - **Forgotten & Curious** — distinctive titles backed by unusual mechanics, hardware feats, regional curiosities, or verified editorial history.
4. **Zero X API spend:** A ranked, budgeted follow-up research plan for high-leverage borderline games is exported separately to [`docs/V7_X_RESEARCH_OPPORTUNITIES.md`](V7_X_RESEARCH_OPPORTUNITIES.md).
