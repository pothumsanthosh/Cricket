# 03 — Prototype 1 Scope, Functional Rules & Non-Goals

**Prototype Name:** *Cricket Legends — Prototype 1: Franchise Auction, 2D Match & Super Over*
**Purpose:** Validate the core emotional loop (**build a squad under budget pressure → trust explainable AI bidders → test your squad in a fast 2D match & Super Over → inspect results & stats**) using pure modular C++20 and a lightweight 2D interface on the current PC.
**Target Hardware:** Runs comfortably inside **<500 MB RAM** on current PC (Windows 11, i5-1340P, Intel Iris Xe, no UE5 required).

---

## 1. Locked In-Scope Features (11 User-Approved Pillars)

| # | Feature Pillar | Exact Prototype 1 Scope (Locked) | Linked Modules |
| :--- | :--- | :--- | :--- |
| **1** | **Cricket Franchise Auction** | Full lot-by-lot live/stepped auction cycle: Retention/Release → Marquee & Role Sets → Live Bid/Pass → Sold/Unsold → Accelerated Unsold Round → Final Squad Validation. | `M5`, `M7` |
| **2** | **Team Creation & Management** | Select 1 of 8 fictional franchises **OR** create/customize a franchise (name, short code, city, primary/secondary colours, home pitch type). Set Playing XI, batting order, captain, wicketkeeper & bowling priority. | `M1`, `M6` |
| **3** | **Player Database (Fictional)** | 100% original fictional player pool loaded from JSON (`24` sample records created in Phase 0; expand cleanly to `~160–200` balanced records in Phase 1). Supports roles, nationality tag (Domestic/Overseas), batting/bowling styles, ratings, base price & contract status. | `M1` |
| **4** | **Team Budgets & Bidding** | Fictional credits purse (**100,000,000 Credits** default Mega Auction; configurable). Dynamic bid increment ladder. Live **Maximum Safe Bid** calculator & hard block preventing illegal bids. | `M5` |
| **5** | **Player Retention & Release** | Pre-auction window supporting up to **4 retentions** (configurable slab deductions from purse, max 2 overseas) plus **release** of players back into the auction pool. Optional 1–2 **RTM (Right to Match)** card rule flag. | `M5`, `M6` |
| **6** | **Squad Restrictions** | Enforce minimum/maximum squad size (**18–25** for full mode; configurable **11–15** quick-test preset for fast Prototype 1 runs!), max **8 overseas** in squad (max **4 in Playing XI**), minimum **1 wicketkeeper** and **5 bowling options** in XI. | `M2`, `M5`, `M6` |
| **7** | **AI Auction Bidders** | **5 distinct, explainable AI personalities** (*Planner, Star Hunter, Value Analyst, Youth Builder, Rival*) computing bids strictly from **public read-only snapshots** + role scarcity + remaining purse + backups. Emits plain-English **"Why They Stopped"** reason per team per lot (`CL-09`). | `M7` |
| **8** | **Auction History** | Full chronological & filterable log: lot order, sold/unsold status, winning team, final price, bid progression trail, biggest bargains/overpays, spend by role summary, and post-auction **Why-Stopped** breakdown. | `M5`, `M8` |
| **9** | **Basic 2D Cricket Match** | Selectable **2, 5, or 20 overs** (default 5-over quick test, 20-over full T20) on a clean **2D pitch radar** showing bowler/batter ends, field positions, ball trajectory dot, pitch wear zone, wagon trail, live scorecard, and ball-by-ball text ticker. Player controls **bowler, field preset, line/length plan & batting intent (Defend / Rotate / Attack)** — plus instant **Simulate Over / Match**. Includes **Why-It-Happened Card** (`CL-03`) on wickets. | `M2`, `M3`, `M4` |
| **10** | **Super Over** | Automatic **tie-breaker Super Over** (1 over, 2 wickets max, 3 nominated batters, 1 nominated bowler, chase rules) whenever scores finish level — **plus** a direct standalone **"Play Super Over"** quick-launch button for rapid testing! Supports repeated Super Over if still tied. | `M2`, `M4` |
| **11** | **Match Results & Statistics** | Complete batting card (R, B, 4s, 6s, SR, dismissal), bowling card (O, M, R, W, Econ, wides/no-balls), fall of wickets, partnership list, Player of the Match (formula-based, transparent), team comparison, wagon-wheel/zone summary, and **Auction Value Delivered (`CL-10`)** mini-summary. | `M4`, `M6`, `M9` |

---

## 2. Locked Prototype 1 Default Numeric Rules (`prototype1_ruleset.json`)

- **League Preset:** 8 teams total (1 human-controlled + 7 AI-controlled).
- **Auction Purse (Full Preset):** `100,000,000` Fictional Credits (Quick-Test Preset: `50,000,000` Credits, squad `12–15` so a full auction finishes in ~10 minutes!).
- **Default Retention Slabs (Mega):** Slot 1: `15,000,000` | Slot 2: `11,000,000` | Slot 3: `8,000,000` | Slot 4: `5,000,000`.
- **Bid Increment Tiers:** `< 1M` → `+50,000` | `1M–<2M` → `+100,000` | `2M–<5M` → `+200,000` | `>= 5M` → `+250,000`.
- **Base-Price Bands:** Uncapped `200,000` | Domestic Regular `500,000` | Capped Star `1,000,000` | Marquee `2,000,000`.
- **Max Safe Bid Formula:**
  `MaxSafeBid = CurrentPurse - ((MinSquadSize - CurrentSquadCount - 1) × LowestEligibleBasePrice)`
  *(When `CurrentSquadCount >= MinSquadSize - 1`, reserve = 0. Bids exceeding `MaxSafeBid` are hard-blocked.)*
- **Super Over Rules:** 6 legal deliveries max, innings ends immediately upon 2 wickets lost. Extras (wides/no-balls) follow standard T20 rules including free hit on no-balls. If tied again, launch subsequent Super Over with restricted re-nomination (dismissed batters & previous bowler locked out where squad permits).
- **MCC 2026 Alignment:** Uses **Size 1 (Men’s) / Size 2 (Women’s-ready)** ball flag, explicit overthrow vs. misfield tracking field, and versioned ruleset header (`"mcc_edition": "2026"`).

---

## 3. Strictly Out of Scope for Prototype 1 (Do NOT Build Yet)

- Unreal Engine 5 3D stadiums, character meshes, camera rigs, or animations.
- Android APK packaging (architecture stays Android-ready; no mobile build yet).
- Online multiplayer, live servers, accounts, chat, or leaderboards.
- ODI, 5-day Test cricket, The Hundred, or multi-league calendar clashes (`CL-14`).
- Player Career mode, Scouting Fog-of-War (`CL-08`), Dressing-Room Morale (`CL-12`), Sponsors (`CL-13`).
- DRS video shader (`CL-17`), Voiced commentary, MP4 highlights (`CL-22`), Gully Mode (`CL-24`).
- Real-world licensed names, teams, logos, or look-alike parody rosters.

---

## 4. Prototype 1 Success Criteria (To Execute After Phase 1 Implementation)

| Criterion | Target | Status in Phase 0 |
| :--- | :--- | :--- |
| Automated unit tests (`M2` rules, `M5` purse safeguard, Super Over ties) | 100% pass | ⏳ Not implemented yet |
| 10,000-match headless T20 simulation balance | Realistic avg score & wicket split | ⏳ Not implemented yet |
| Deterministic replay test (same seed + inputs = exact same scorecard) | 100% identical | ⏳ Not implemented yet |
| External human playtest (10–15 cricket fans) | ≥60% replay unprompted; ≥80% trust AI logs | ⏳ Not executed yet |
