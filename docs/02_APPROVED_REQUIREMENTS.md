# 02 — Approved Development Requirements (Extracted From Both PDFs)

**Source Documents (Read-Only, Unmodified):**
- **[BP]** `Cricket_Legends_Complete_Game_Concept_and_Enhancement_Blueprint.pdf` (20 pp., Edition 2.0, Dec 2026)
- **[DS]** `Cricket_Legends_Development_Strategy.pdf` (14 pp., Independent Review, Dec 2026)

---

## 1. Strategic Identity & Non-Negotiable Product Pillars

| Requirement ID | Approved Requirement | Source |
| :--- | :--- | :--- |
| **REQ-STR-01** | **Core identity:** *"Every player has a price, a role, and a memory."* Auction decisions, squad composition, and match consequences must interconnect. | [BP §02], [DS §00] |
| **REQ-STR-02** | **Five pillars:** (1) Cricket intelligence wins; (2) Fair, transparent & readable; (3) Living, persistent world; (4) Play your way; (5) Respect the player. | [BP §03.2] |
| **REQ-STR-03** | **Monetization & legality:** Offline-first, zero pay-to-win stats, zero forced ads, zero loot boxes, zero wagering/staking/cash-out (aligned with India Online Gaming Act 2025 / Rules 2026, effective 1 May 2026). | [BP §02, §08.3], [DS §11.2] |
| **REQ-STR-04** | **Licensing & Title Safety:** Launch with a **100% original fictional universe** (zero real player likenesses, zero IPL/ICC/BCCI logos, zero parody names). Flag & resolve *Cricket Legends* Nice Class 9 trademark/SEO overlap before marketing. | [BP §09.1], [DS §11.1] |
| **REQ-STR-05** | **Women’s Cricket Parity (v1.0):** First-class calibrated ratings, boundaries, Size 2 ball spec & WPL-style economics in v1.0 (not a reskin). Schema hooks added in Phase 0; playable Women’s league enters in M4/v1.0. | [BP §04.2, §09.3], [DS §05] |

---

## 2. Architectural & Technical Requirements

| Requirement ID | Approved Requirement | Source |
| :--- | :--- | :--- |
| **REQ-ARC-01** | **Engine-Independent C++ Core:** Pure C++20 modules (`M1`–`M9`) with **zero Unreal Engine headers** (`UObject`/`AActor`). UE5 serves strictly as a presentation adapter (`M10`–`M11`). | [BP §14.1 Fig. 7], [DS §07] |
| **REQ-ARC-02** | **Strict Unidirectional Dependencies:** Layer C (UE5 / 2D UI / Online) → Layer B (Domain Engines) → Layer A (CoreTypes / Rules / Physics). | [DS §07 Fig. 5] |
| **REQ-ARC-03** | **Future Windows PC & Android Parity:** Data, simulation, rules, and timing logic must stay platform-neutral (64-bit clean, no Windows-only APIs inside `core/`). Separate native UI/controls later. | [BP §12.3, §14.2], [DS §06] |
| **REQ-ARC-04** | **Deterministic PRNG Seed & Replay Log (`E1`):** Fixed seeded PRNG + input sequence enables bit-for-bit match reproduction for debugging. | [DS §03 E1] |
| **REQ-ARC-05** | **Fixed-Timestep Physics Readiness (`E2`):** `M3` interface designed for fixed 120–240 Hz stepping later so 30 fps Android and 144 fps PC stay identical. | [DS §03 E2, §11.2] |
| **REQ-ARC-06** | **Crash-Safe Atomic Autosave (`E3`):** Per-ball / post-lot atomic writes + backup ring + versioned schema (`SaveSchemaVersion`) so mobile OS kills never corrupt saves. | [BP §17 R12], [DS §03 E3, E10] |
| **REQ-ARC-07** | **Localization-Ready String Keys (`E6`):** All visible labels keyed via external JSON string table from Day 1 (English first; Hindi/Tamil/Telugu/etc. later). | [DS §03 E6] |
| **REQ-ARC-08** | **Read-Only AI Snapshots:** `M7 (AIDecisionCore)` receives public read-only snapshots only — structurally unable to inspect human private max bids, shortlists, or live shot inputs. | [BP §10.2, §11.1], [DS §07] |
| **REQ-ARC-09** | **MCC Laws 2026 Compliance:** Store match rules as versioned JSON presets reflecting relevant **MCC Laws 2026 Edition** updates (effective 1 Oct 2026: ball Size 1/2/3, laminated bats, boundary single airborne touch, multi-day close, overthrow distinction). Use custom open-math *Resource Target Rule* later instead of proprietary DLS tables/trademarks. | [BP §07.3, §09.1], [DS §07] |

---

## 3. Approved Feature Decisions (Consolidated From Strategy Audit)

- **MVG / Early Core (`KEEP` — Build Early):** `CL-03` Why-It-Happened Card, `CL-04` Captain/Tactician Mode, `CL-06` Settling-In Curve, `CL-09` Auction *"Why They Stopped"* Log, `CL-10` Value Delivered ROI Report, `CL-18` 2D Lightweight Match View.
- **v1.0 Core (`KEEP` / `SIMPLIFY`):** `CL-01` Matchup Memory (simplified 6-zone style table), `CL-02` Key Moments (over-boundary entry only), `CL-05` Batter Setup Bonus (visible cue), `CL-07` Rule-Set Presets (4–6 tested safe toggles), `CL-08` Scouting Uncertainty (post-MVG), `CL-11` Legacy Book, `CL-15` Vice-Captain Advisor, `CL-16` Diagnostic Coach (text/chart first), `CL-19` Curated Scenarios (15–25 handcrafted before user Forge), `CL-23` Rivalry Heat.
- **Explicitly Deferred (`NOT IN PROTOTYPE 1 OR v1.0`):** `CL-12` Dressing-Room Morale, `CL-13` Fan/Sponsor Economy, `CL-14` Multi-League Calendar Clashes, `CL-17` True-Path DRS 3D Shaders, `CL-20` Async Leagues, `CL-21` War Room Co-Op, Live Authoritative Servers, Ranked PvP, Playable 3D Test Matches, Voiced Commentary, Real-World Licences.
- **Dropped / Indefinite Hold:** `CL-22` Broadcast Director MP4 Exporter, `CL-24` Gully & Tennis-Ball Mode.

---

## 4. Development Stage Gates & Missing Production Essentials

- **Sequential Gates:** M0 (Paper & Charter) → M1 (C++ Core & Prototype 1) → M2 (Shippable 2D MVG) → M3 (UE5 3D Match Slice *after GPU/RAM upgrade*) → M4 (PC Early Access + Android Beta, passing Google Play 12-tester/14-day rule) → M5 (v1.0 Launch).
- **10 Missing Production Essentials (`E1`–`E10`):** Seeded replay, fixed-timestep physics, per-ball autosave, opt-in crash diagnostic export, first-5-min onboarding, localization keys, Android thermal/memory throttling, input/audio latency offset calibration, audio bus ducking/pooling, automated build & schema migration pipeline.
