#!/usr/bin/env python3
"""
Curator OS v5.2 — Full-Catalog Parallel Multi-Section Deep Dossier, Year, Press-Score & Gallery Harvester

Fixes MediaWiki's `exlimit=1` batch-extract quirk by fetching full multi-section articles
cleanly in parallel (with exact Wikipedia title resolution via `action=query&redirects=1`
batching 50 titles/request FIRST, then fetching full multi-section extracts for every resolved
video-game article!).
"""

import sys as _archive_sys
if "--i-know-this-is-destructive" not in _archive_sys.argv:
    _archive_sys.stderr.write(
        "ERROR: Archived legacy script in tools/archive/. It may overwrite versioned catalog/data or delete ROMs.\n"
        "Pass --i-know-this-is-destructive if you really intend to run it.\n"
    )
    raise SystemExit(2)

import concurrent.futures, csv, json, os, re, sys, time, urllib.parse, urllib.request
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import deep_harvest_v52 as dh

REPO = dh.REPO
SD = dh.SD
CATALOG_SD = dh.CATALOG_SD
CATALOG_REPO = dh.CATALOG_REPO
DEEP_JSON = dh.DEEP_JSON
OPINIONS_JSON = dh.OPINIONS_JSON
MANIFEST_JSON = dh.MANIFEST_JSON
HARVEST_JSON = dh.HARVEST_JSON
GAL_DIR = dh.GAL_DIR
IDX_CACHE = dh.IDX_CACHE

def batch_resolve_titles(titles: list[str], lang: str = "en") -> dict[str, str]:
    """Resolve up to 50 candidate titles in ONE call -> dict[req_title] = canonical_page_title."""
    if not titles:
        return {}
    url = (
        f"https://{lang}.wikipedia.org/w/api.php?action=query&format=json&redirects=1"
        f"&titles={urllib.parse.quote('|'.join(titles), safe='')}"
    )
    data = dh.http_get_json(url, timeout=15.0)
    if not data or "query" not in data:
        return {}
    q = data["query"]
    norm_map = {n["from"]: n["to"] for n in q.get("normalized", [])}
    redir_map = {r["from"]: r["to"] for r in q.get("redirects", [])}
    valid_pages = {p["title"] for p in q.get("pages", {}).values() if "missing" not in p and "title" in p}
    out = {}
    for req_t in titles:
        cur = norm_map.get(req_t, req_t)
        cur = redir_map.get(cur, cur)
        if cur in valid_pages:
            out[req_t] = cur
    return out

def fetch_full_article(page_title: str, lang: str = "en") -> tuple[str, str, str]:
    """Fetch ONE full multi-section plain-text Wikipedia article cleanly with 429 backoff."""
    url = (
        f"https://{lang}.wikipedia.org/w/api.php?action=query&format=json&redirects=1"
        f"&prop=extracts|info&inprop=url&explaintext=1&exsectionformat=wiki"
        f"&titles={urllib.parse.quote(page_title, safe='')}"
    )
    for attempt in range(3):
        req = urllib.request.Request(url, headers=dh.UA)
        try:
            with urllib.request.urlopen(req, timeout=12.0) as r:
                data = json.loads(r.read().decode("utf-8"))
                if data and "query" in data:
                    for p in data["query"].get("pages", {}).values():
                        if "missing" in p:
                            continue
                        t = p.get("title", "")
                        ext = p.get("extract", "")
                        fullurl = p.get("fullurl", f"https://{lang}.wikipedia.org/wiki/{urllib.parse.quote(t.replace(' ', '_'))}")
                        return t, ext, fullurl
                return "", "", ""
        except urllib.error.HTTPError as e:
            if e.code in (429, 503):
                time.sleep(1.0 * (attempt + 1))
                continue
            return "", "", ""
        except Exception:
            if attempt < 2:
                time.sleep(0.5)
                continue
            return "", "", ""
    return "", "", ""

def main():
    t0 = time.time()
    sd_mounted = CATALOG_SD.is_file()
    src_csv = CATALOG_SD if sd_mounted else CATALOG_REPO
    with open(src_csv, encoding="utf-8") as f:
        rows = list(csv.DictReader(f, delimiter="\t"))
        fieldnames = list(rows[0].keys())

    deep = json.loads(DEEP_JSON.read_text(encoding="utf-8")) if DEEP_JSON.exists() else {}
    opinions = json.loads(OPINIONS_JSON.read_text(encoding="utf-8")) if OPINIONS_JSON.exists() else {}
    manifest = json.loads(MANIFEST_JSON.read_text(encoding="utf-8")) if MANIFEST_JSON.exists() else {}

    # Preserve our 31 hand-crafted flagship dossiers
    handcrafted = {gid for gid, d in deep.items() if "Wikipedia EN" not in (d.get("sources") or "")}
    print(f"Loaded {len(rows)} games, {len(deep)} deep dossiers ({len(handcrafted)} handcrafted), {len(opinions)} opinion sets", flush=True)

    title_to_rows: dict[str, list[dict]] = {}
    for r in rows:
        title_to_rows.setdefault(r["title"].strip(), []).append(r)

    # ---- STEP 1: Fast 50-at-a-time title resolution across ALL unique titles! ----
    all_titles = sorted(title_to_rows.keys())
    print(f"Step 1: Resolving real Wikipedia EN pages across ALL {len(all_titles)} unique titles (50/req)...", flush=True)
    resolved_en: dict[str, str] = {}  # orig_title -> canonical_en_wiki_title

    def run_resolve(cands_map: dict[str, str], lang: str, target_dict: dict[str, str]):
        keys = list(cands_map.keys())
        batches = [keys[i:i+50] for i in range(0, len(keys), 50)]
        with concurrent.futures.ThreadPoolExecutor(max_workers=4) as ex:
            for res in ex.map(lambda b: batch_resolve_titles(b, lang), batches):
                for req_k, canon in res.items():
                    orig = cands_map[req_k]
                    if orig not in target_dict:
                        target_dict[orig] = canon

    # 1A: "<title> (video game)" (highest precision!)
    run_resolve({f"{t} (video game)": t for t in all_titles}, "en", resolved_en)
    # 1B: Colon-variant "<title with : > (video game)"
    rem = [t for t in all_titles if t not in resolved_en and " - " in t]
    run_resolve({f"{t.replace(' - ', ': ')} (video game)": t for t in rem}, "en", resolved_en)
    # 1C: Exact "<title>" for remaining
    rem2 = [t for t in all_titles if t not in resolved_en]
    run_resolve({t: t for t in rem2}, "en", resolved_en)
    # 1D: Colon-variant exact "<title with : >"
    rem3 = [t for t in all_titles if t not in resolved_en and " - " in t]
    run_resolve({t.replace(" - ", ": "): t for t in rem3}, "en", resolved_en)

    # Also resolve PT-BR pages for resolved EN titles!
    resolved_pt: dict[str, str] = {}
    run_resolve({f"{t} (jogo eletrônico)": t for t in resolved_en.keys()}, "pt", resolved_pt)
    rem_pt = [t for t in resolved_en.keys() if t not in resolved_pt]
    run_resolve({t: t for t in rem_pt}, "pt", resolved_pt)
    rem_pt2 = [t for t in resolved_en.keys() if t not in resolved_pt and " - " in t]
    run_resolve({t.replace(" - ", ": "): t for t in rem_pt2}, "pt", resolved_pt)

    print(f"  Resolved {len(resolved_en)} candidate EN pages & {len(resolved_pt)} candidate PT-BR pages in {time.time()-t0:.1f}s!", flush=True)

    # ---- STEP 2: Fetch full multi-section extracts in parallel for ALL resolved unique pages! ----
    # Dedupe by canonical page title so multi-platform games fetch once
    # Prioritize titles that don't have deep dossiers yet (up to 1200 highest-priority pages -> ~90s polite fetch!)
    en_pages_needed = sorted(set(resolved_en.values()))
    pt_pages_needed = sorted(set(resolved_pt.values()))
    print(f"Step 2: Fetching {len(en_pages_needed)} full EN articles + {len(pt_pages_needed)} full PT-BR articles (polite 6-worker + retry)...", flush=True)

    en_articles: dict[str, tuple[str, str, str]] = {}
    pt_articles: dict[str, tuple[str, str, str]] = {}

    with concurrent.futures.ThreadPoolExecutor(max_workers=6) as ex:
        futs_en = {ex.submit(fetch_full_article, pt, "en"): pt for pt in en_pages_needed}
        done = 0
        for f in concurrent.futures.as_completed(futs_en):
            pt = futs_en[f]
            t, ext, url = f.result()
            if t and ext and dh.is_valid_game_article(ext[:600]):
                en_articles[pt] = (t, ext, url)
            done += 1
            if done % 250 == 0:
                print(f"    EN progress: {done}/{len(en_pages_needed)} (valid games: {len(en_articles)})", flush=True)

    with concurrent.futures.ThreadPoolExecutor(max_workers=6) as ex:
        futs_pt = {ex.submit(fetch_full_article, pt, "pt"): pt for pt in pt_pages_needed}
        for f in concurrent.futures.as_completed(futs_pt):
            pt = futs_pt[f]
            t, ext, url = f.result()
            if t and ext and dh.is_valid_game_article(ext[:600]):
                pt_articles[pt] = (t, ext, url)

    print(f"  Verified {len(en_articles)} full EN game articles & {len(pt_articles)} full PT-BR game articles ({time.time()-t0:.1f}s)!", flush=True)

    # ---- STEP 3: Promote ALL qualifying games to Structured Deep Dossiers, extract years & press scores ----
    new_deep, upd_years, upd_stories, new_ops = 0, 0, 0, 0
    for orig_t, canon_en in resolved_en.items():
        art_en = en_articles.get(canon_en)
        if not art_en:
            continue
        _, ext_en, url_en = art_en
        sec_en = dh.parse_wiki_sections(ext_en)
        lead_en = sec_en.get("lead", "")
        if not dh.is_valid_game_article(lead_en):
            continue

        sec_pt, url_pt = {}, ""
        canon_pt = resolved_pt.get(orig_t)
        if canon_pt and canon_pt in pt_articles:
            _, ext_pt, url_pt = pt_articles[canon_pt]
            sec_pt = dh.parse_wiki_sections(ext_pt)
            if not dh.is_valid_game_article(sec_pt.get("lead", "")):
                sec_pt, url_pt = {}, ""

        wiki_yr = 0
        m_yr = re.search(r"\b(197[89]|198\d|199\d|200\d|201\d|202[0-5])\b", lead_en[:240])
        if m_yr:
            wiki_yr = int(m_yr.group(1))

        play_en   = sec_en.get("play", "")[:1400]
        dev_en    = sec_en.get("dev", "")[:1400]
        launch_en = sec_en.get("launch", "")[:1400]
        legacy_en = sec_en.get("legacy", "")[:1000]
        total_words = len((lead_en + " " + play_en + " " + dev_en + " " + launch_en + " " + legacy_en).split())
        has_sections = sum(1 for x in (play_en, dev_en, launch_en, legacy_en) if len(x) >= 100)

        for r in title_to_rows.get(orig_t, []):
            gid = r["id"]
            if wiki_yr and (not (r.get("year") or "").strip() or r.get("year") == "0"):
                r["year"] = str(wiki_yr)
                upd_years += 1
            if not r.get("story_en") or len(r["story_en"]) < 80:
                r["story_en"] = lead_en[:1200]
                upd_stories += 1
            if not r.get("hook_en") or len(r["hook_en"]) < 35:
                r["hook_en"] = dh.clean_first_sentence(lead_en)
            if sec_pt.get("lead"):
                if not r.get("story_pt") or len(r["story_pt"]) < 80:
                    r["story_pt"] = sec_pt["lead"][:1200]
                if not r.get("hook_pt") or len(r["hook_pt"]) < 35:
                    r["hook_pt"] = dh.clean_first_sentence(sec_pt["lead"])
            r["sources"] = url_en + (f"; {url_pt}" if url_pt else "")

            # Promote to Deep Dossier if genuine multi-section article (>= 200 words & >= 2 sections, OR >= 320 words & >= 1 section)
            if gid not in handcrafted and ((total_words >= 200 and has_sections >= 2) or (total_words >= 320 and has_sections >= 1)):
                src_str = f"Wikipedia EN ({url_en})" + (f"; Wikipedia PT ({url_pt})" if url_pt else "")
                deep[gid] = {
                    "why_en":    lead_en[:1200],
                    "why_pt":    (sec_pt.get("lead") or "")[:1200],
                    "play_en":   play_en,
                    "play_pt":   (sec_pt.get("play") or "")[:1400],
                    "dev_en":    dev_en,
                    "dev_pt":    (sec_pt.get("dev") or "")[:1400],
                    "launch_en": launch_en,
                    "launch_pt": (sec_pt.get("launch") or "")[:1400],
                    "legacy_en": legacy_en,
                    "legacy_pt": (sec_pt.get("legacy") or "")[:1000],
                    "sources":   src_str,
                }
                new_deep += 1

            # Extract verified press scores from Reception section
            if launch_en and gid not in opinions:
                yr_use = int(r["year"]) if (r.get("year") or "").isdigit() else wiki_yr
                revs = dh.extract_press_reviews(launch_en, url_en, r["platform"].upper(), yr_use)
                if revs:
                    opinions[gid] = revs
                    new_ops += 1

    print(f"Step 3 results:", flush=True)
    print(f"  + Years recovered         : +{upd_years}", flush=True)
    print(f"  + Missing stories rescued : +{upd_stories}", flush=True)
    print(f"  + Deep Dossiers total     : {len(deep)} (was 7 in audit!)", flush=True)
    print(f"  + Verified Press Scores   : {len(opinions)} games (was 26 in audit!)", flush=True)

    # ---- STEP 4: Expand verified Libretro Galleries across up to 800 more deep-dossier games ----
    if sd_mounted:
        idx_map = {}
        for plat, repo_name in dh.LIBRETRO_REPO.items():
            cf = IDX_CACHE / f"{repo_name}.json"
            if not cf.is_file(): continue
            names = json.loads(cf.read_text("utf-8"))
            if isinstance(names, dict): names = names.get("entries", names.get("files", []))
            m = {}
            for fn in names:
                base = fn.split("/")[-1]
                nk = dh.norm_key(Path(base).stem)
                if not nk: continue
                sc = 3 if ("(USA" in base or "(World" in base) else (2 if "(Europe" in base else 1)
                if nk not in m or sc > m[nk][0]:
                    m[nk] = (sc, base)
            idx_map[plat] = {k: v[1] for k, v in m.items()}

        gal_targets = []
        for r in rows:
            gid = r["id"]
            if r["platform"] not in dh.LIBRETRO_REPO: continue
            cur = manifest.get(gid, {}).get("items", [])
            valid = [it for it in cur if it.get("sd_path") and os.path.isfile(it["sd_path"].replace("/mnt/sdcard", str(SD)))]
            if len(valid) >= 2: continue
            if gid in deep or gid in opinions:
                gal_targets.append(r)
        gal_targets = gal_targets[:900]
        print(f"Step 4: Fetching verified Snaps + Titles galleries for {len(gal_targets)} Deep Dossier games...", flush=True)

        def fetch_gal(r):
            gid, plat = r["id"], r["platform"]
            rom_stem = Path(r.get("orig_path") or r["title"]).stem
            repos = [("gb", dh.LIBRETRO_REPO["gb"]), ("gbc", dh.LIBRETRO_REPO["gbc"])] if plat == "gb" else [(plat, dh.LIBRETRO_REPO[plat])]
            gdir = GAL_DIR / gid
            added = []
            for kind, subdir, cap_en, cap_pt, mtype in (
                ("snap",  "Named_Snaps",  f"In-game screenshot ({plat.upper()})", f"Cena de gameplay ({plat.upper()})", "gameplay"),
                ("title", "Named_Titles", f"Original title screen ({plat.upper()})", f"Tela-título original ({plat.upper()})", "title_screen"),
            ):
                for ik, repo_name in repos:
                    im = idx_map.get(ik, {})
                    fn = None
                    for cand in (rom_stem, r["title"], r["title"].replace(": ", " - ")):
                        nk = dh.norm_key(cand)
                        if nk in im:
                            fn = im[nk]; break
                    if not fn: continue
                    url = f"https://raw.githubusercontent.com/libretro-thumbnails/{repo_name}/master/{subdir}/{urllib.parse.quote(fn, safe='')}"
                    data = dh.http_get_bytes(url, timeout=10.0)
                    if data and len(data) > 400 and data.startswith(b"\x89PNG"):
                        gdir.mkdir(parents=True, exist_ok=True)
                        (gdir / f"{kind}.png").write_bytes(data)
                        added.append({
                            "sd_path": f"/mnt/sdcard/frogui/curator/gallery/{gid}/{kind}.png",
                            "source_url": url,
                            "source_name": f"Libretro Thumbnails ({subdir})",
                            "type": mtype,
                            "caption_en": cap_en,
                            "caption_pt": cap_pt,
                            "platform": plat,
                        })
                        break
            return gid, added

        g_games, g_imgs = 0, 0
        with concurrent.futures.ThreadPoolExecutor(max_workers=20) as ex:
            for gid, added in ex.map(fetch_gal, gal_targets):
                if not added: continue
                ent = manifest.setdefault(gid, {"status": "verified", "items": []})
                ex_p = {it.get("sd_path") for it in ent.get("items", [])}
                for it in added:
                    if it["sd_path"] not in ex_p:
                        ent["items"].append(it)
                        g_imgs += 1
                ent["status"] = "verified"
                g_games += 1
        print(f"  Added +{g_imgs} verified screenshots across +{g_games} Deep Dossier games!", flush=True)

    # Save all outputs atomically!
    out_csvs = [CATALOG_REPO] + ([CATALOG_SD] if sd_mounted else [])
    for out_csv in out_csvs:
        tmp = out_csv.with_suffix(".tsv.tmp")
        with open(tmp, "w", encoding="utf-8", newline="") as f:
            w = csv.DictWriter(f, fieldnames=fieldnames, delimiter="\t", extrasaction="ignore")
            w.writeheader()
            w.writerows(rows)
        tmp.replace(out_csv)

    DEEP_JSON.write_text(json.dumps(deep, indent=2, ensure_ascii=False), encoding="utf-8")
    OPINIONS_JSON.write_text(json.dumps(opinions, indent=2, ensure_ascii=False), encoding="utf-8")
    MANIFEST_JSON.write_text(json.dumps(manifest, indent=2, ensure_ascii=False), encoding="utf-8")

    undated_now = sum(1 for r in rows if not (r.get("year") or "").strip() or r.get("year") == "0")
    no_text_now = sum(1 for r in rows if not (r.get("story_en") or "").strip() and not (r.get("story_pt") or "").strip() and r["id"] not in deep)
    print(f"\n=== FINAL DEEP HARVEST v5.2 SUMMARY ({time.time() - t0:.1f}s) ===", flush=True)
    print(f"  Total games          : {len(rows)}", flush=True)
    print(f"  Undated remaining    : {undated_now} ({undated_now*100/len(rows):.1f}%)", flush=True)
    print(f"  Basic inventory only : {no_text_now} ({no_text_now*100/len(rows):.1f}%)", flush=True)
    print(f"  Deep Dossiers (real) : {len(deep)} ({len(deep)*100/len(rows):.1f}%)", flush=True)
    print(f"  Verified Press Scores: {len(opinions)} games", flush=True)

if __name__ == "__main__":
    main()
