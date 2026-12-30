# 06 — Testing & Verification Plan (Phase 1+ Execution Gate)

> **CRITICAL HONESTY STATUS:** **ZERO gameplay, auction, unit, balance, or determinism tests have been executed yet.** No C++ implementation exists in Phase 0. Every test listed below is marked `⏳ PLANNED` and must only change to `✅ PASS` after actually compiling and running in Phase 1+.

---

## 1. Test Pyramid & Coverage Requirements

| Layer | Suite Folder | Target Tool (Phase 1) | Mandatory Assertions | Phase 0 Status |
| :--- | :--- | :--- | :--- | :---: |
| **Unit Tests** | `tests/unit/` | Lightweight C++ harness (Catch2 / GoogleTest / custom assert runner) | Every `M2` rule edge case, `M5` increment step, `M6` XI validation, `M8` schema read/write. | ⏳ PLANNED |
| **Property / Invariant Tests** | `tests/invariants/` | Automated fuzz / stress loops (1,000+ random auctions) | Never negative purse, never illegal overseas count, never stuck unable to reach min squad, AI never peeks at private fields. | ⏳ PLANNED |
| **Determinism Tests** | `tests/determinism/` | `M9 ReplayDiag` hash verifier | Same `seed + ruleset + commands` produces **bit-for-bit identical** ball log & scorecard hash across repeated runs. | ⏳ PLANNED |
| **Balance Monte Carlo** | `tests/balance_sim/` | Headless CLI (`cli_test_harness`) | **10,000 T20 matches** + **1,000 Super Overs** checked against target cricket envelopes. | ⏳ PLANNED |
| **Save / Crash Recovery** | `tests/unit/` | Simulated kill/corrupt-file tests | Atomic write-then-rename protects save; corrupt primary automatically falls back to backup slot. | ⏳ PLANNED |
| **Human Playtests** | External cohort | 10–15 real cricket fans (Prototype 1) | Auction replay pull, Why-Card clarity, AI exit-log trust, UX friction log. | ⏳ PLANNED |

---

## 2. Mandatory Rule & Edge-Case Test Checklist (`M2 RulesEngine` + `M4 MatchSim`)

- [ ] **Extras handling:** Wide adds 1 run, does **not** increment legal ball count; No-ball adds 1 run, grants **free hit** on next legal ball (cannot be bowled/caught/LBW on free hit; run-out remains valid).
- [ ] **Boundary & Overthrow:** 4/6 scored cleanly; bye/leg-bye never credited to batter runs; overthrow tracked separately from misfield (MCC 2026 alignment).
- [ ] **Strike rotation:** Odd runs swap strike; end of over swaps strike; odd runs on final ball keep striker on strike for next over; wicket swap rules match MCC 2026 Laws.
- [ ] **All-out vs. Target chased:** Innings stops immediately at 10 wickets (or **2 wickets in Super Over**) OR immediately when chasing team exceeds target (`target = first_innings + 1`).
- [ ] **Powerplay & Bowler Over Caps:** Maximum 20% overs per bowler in T20 (`4` overs); no consecutive overs by same bowler; PP field restriction flag active in overs `1–6`.
- [ ] **Super Over Edge Cases:** Tied T20 triggers Super Over; 2 wickets = innings over; tied Super Over #1 triggers Super Over #2; nominated bowler/dismissed batter restrictions enforced properly where squad permits.
- [ ] **NRR Math:** All-out team counted as full `20.0` overs faced for Net Run Rate denominator!

---

## 3. Mandatory Auction Invariant Checklist (`M5 AuctionEngine` + `M7 AI`)

- [ ] **Purse Never Negative:** Zero valid bid sequences allow `remaining_purse < 0`.
- [ ] **Max Safe Bid Block:** Bidding above `MaxSafeBid` is rejected with `BID_ERR_INSUFFICIENT_RESERVE`, guaranteeing every team can still fill `min_squad_size` at `lowest_base_price`.
- [ ] **Increment Ladder Exactness:** Crossing `1M`, `2M`, and `5M` thresholds switches increment seamlessly (`+50k` → `+100k` → `+200k` → `+250k`).
- [ ] **Overseas & Squad Caps:** Overseas player bid blocked if `overseas_count == max_overseas_squad`; any bid blocked if `squad_size == max_squad`.
- [ ] **Retention & RTM:** Retained players deducted at exact slab cost; cannot be re-auctioned; RTM option matches exact winning bid only if card remaining and purse safe.
- [ ] **Zero Peeking Guarantee:** Passing a modified human private shortlist/max-bid produces **zero change** in AI bidder decisions for the same PRNG seed!
- [ ] **Every AI Exit Explained:** Every lot has a non-empty `AIExitReason` code for every AI team that passed or stopped.

---

## 4. Target Balance Envelopes (10,000-Match T20 Calibration)

*(Initial working targets for headless tuning in Phase 1 — verify visually & statistically)*:
- **Average 1st-Innings T20 Score:** `155–182` (varies meaningfully by pitch profile: *Green Seam* ~148–162, *Flat Road* ~178–198, *Spin Turner* ~142–158, *Balanced* ~160–174).
- **Dismissal Type Distribution:** Caught `~60–68%`, Bowled `~15–20%`, LBW `~8–12%`, Run-out `~4–7%`, Stumped `~1–3%`.
- **Extras Share:** `~4–7%` of total runs.
- **Tie Frequency:** `~0.5–1.5%` (rare but exciting — plus standalone Super Over launch button ensures instant testing).
- **Execution Time Target (on i5-1340P):** 10,000 headless T20 simulations complete in **<15 seconds** (confirming zero bloat & mobile efficiency).

---

## 5. JSON Data Validation (Phase 0 Check)

During Phase 0, we only inspect/validate that the JSON schemas and sample data files parse cleanly as valid UTF-8 JSON with consistent IDs/types — **not** gameplay tests.
