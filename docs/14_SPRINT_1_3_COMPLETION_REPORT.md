# 14 — Sprint 1.3 Completion Report (`m05_auction_engine`)

**Sprint:** **1.3 — `m05_auction_engine` (Deterministic Franchise Auction Engine)**
**Completion Date:** 31 December 2026
**Status:** **COMPLETE & VERIFIED — Stopping cleanly before Sprint 1.4.**
**Scope Check:** **Zero** AI bidder personalities (`m07_ai_decision_core`), rules/physics (`m02`/`m03`), match simulation/Super Over (`m04`), save serialization (`m08`), UI (`proto_2d_ui`), or Unreal Engine 5 code was started.

---

## 1. Pre-Implementation & Sync Verification

- Branch `main` was clean and matched `origin/main` at Sprint 1.2 commit `c70da422caa8ed2953e86742287d0c50deb06889`.
- All prior commits (`91a707a`, `03c00e2`, `7aeab2c`, `acc14a1`, `b3aab76`, `191cd88`, `c70da42`) remain intact.

---

## 2. Implemented Features

- **Auction Creation & Configurable Ruleset (`AuctionConfig`):** Initializes participating teams from `m06_career_world::TeamManager` (minimum 2 unique registered teams), validates purse, squad bounds, retention slabs, and strictly ascending bid-increment tiers. Supports configurable `allow_rtm`, `allow_accelerated_round`, `max_retained_overseas`, `require_previous_team_for_retention`, and future live-MP timer metadata hooks (`lot_timer_sec`, `anti_snipe_extension_sec`).
- **Retention & Release Window:** Enforces retention count, minimum slab cost (allowing optional higher custom salary), retained overseas cap, purse/reserve safety, and full refund on release with zero double-refund.
- **Deterministic Pool & Ordered Sets:** Excludes retained/assigned players and mismatched gender pools; orders deterministically by Set rank (*Marquee → Batters → Wicketkeepers → Batting All-Rounders → Bowling All-Rounders → Pace Bowlers → Spin Bowlers*) → Base price descending → `PlayerId` ascending.
- **Bidding, Safeguards & Transactions:** Enforces phase check, active lot, non-passed bidder, duplicate/consecutive-bid rejection (`AlreadyHighestBidder`), ascending increment ladder (`<1M: +50k`, `1–<2M: +100k`, `2–<5M: +200k`, `>=5M: +250k`), `max_squad`, `max_overseas_squad`, remaining purse, and **`MaxSafeBid` hard safeguard**. Failed bids never mutate budgets, squads, or high-bidder state.
- **Hammer, RTM, Unsold & Accelerated Rounds:** Zero-bid lots go `Unsold` and collect in `unsold_pool_`. High-bid lots check eligible Right-to-Match team (card remaining + affordability + squad/overseas caps) → `AwaitingRtm` → `exercise_rtm(team, accept)`. Post-primary-set unsold nominations feed a clean accelerated round (rejecting already-sold/retained players).
- **Atomic Award & Complete Audit History:** Assigns winner via `TeamManager::assign_player_to_team` *before* deducting purse and closing lot. Records sequenced `AuctionEvent` log, `bid_history`, `ai_exit_reasons` (`record_ai_exit_reason` ready for `m07`), spend by team, spend by role, highest sale, accepted/rejected bid counts, and unsold list.
- **Read-Only Public Snapshot (`AuctionPublicSnapshot`):** Exposes strictly public state with zero private human shortlists/max bids — cleanly serving future `m07_ai_decision_core` offline bidders, UI shells, and `m12` authoritative multiplayer servers.

---

## 3. Files Created & Modified

### Added
- `core/m05_auction_engine/CMakeLists.txt` — static library `cl_m05_auction_engine` (`cl::m05_auction_engine`), linking `cl::m01_core_types` and `cl::m06_career_world`.
- `core/m05_auction_engine/include/cl/auction/auction_engine.hpp`
- `core/m05_auction_engine/src/auction_engine.cpp`
- `tests/unit/test_m05_auction_engine.cpp` (`94` assertions)
- `tests/invariants/CMakeLists.txt` & `tests/invariants/test_auction_invariants.cpp` (`1,000` randomized stress auctions)
- `docs/14_SPRINT_1_3_COMPLETION_REPORT.md` — this report.

### Modified (Minimal)
- `CMakeLists.txt` — added `add_subdirectory(core/m05_auction_engine)` and `add_subdirectory(tests/invariants)`.
- `tests/unit/CMakeLists.txt` — added `test_m05_auction_engine` (`unit_m05_auction_engine`).

### Preserved Unchanged
- `core/m01_core_types/*`, `core/m06_career_world/*`, all Phase 0 docs, JSON schemas, sample data, localization keys, and both PDFs remain untouched.

---

## 4. Build, Test, JSON & Portability Results

First run caught one test-order assumption inside `test_overseas_and_squad_full_caps` (where `build_auction_pool` properly placed Marquee domestic `PL_0001` before WK overseas `PL_0006`). The test was corrected to assert exact sorted lot order (`PL_0001 → PL_0002 → PL_0003 → PL_0006`), and both Debug and Release suites were completely rebuilt and rerun:

Built via `vcvars64.bat` (`MSVC 19.44.35230`, `CMake 4.5.2`, `Ninja 1.13.2`), honoring **max 4 parallel jobs**:

| Preset | Warnings / Errors | `unit_m01_core_types` | `unit_m06_career_world` | `unit_m05_auction_engine` | `invariant_m05_auction_fuzz` | Overall CTest |
| :--- | :---: | :---: | :---: | :---: | :---: | :---: |
| **`win-msvc-debug`** | **0 warnings, 0 errors** | `1172/1172` `[OK]` (`0.04s`) | `149/149` `[OK]` (`0.06s`) | `94/94` `[OK]` (`0.17s`) | `1000 auctions, 0 violations` (`3.96s`) | **`4/4` Passed (`4.32s`)** |
| **`win-msvc-release`** | **0 warnings, 0 errors** | `1172/1172` `[OK]` (`0.03s`) | `149/149` `[OK]` (`0.06s`) | `94/94` `[OK]` (`0.11s`) | `1000 auctions, 0 violations` (`0.30s`) | **`4/4` Passed (`0.66s`)** |

- **Total unit assertions passing:** **`1,415 / 1,415`** + **`1,000 / 1,000` randomized invariant auctions (`0` violations)** verifying:
  - `remaining_purse >= 0`
  - `squad_size <= max_squad`
  - `overseas_count <= max_overseas_squad`
  - `rtm_cards_remaining >= 0`
  - Exact money conservation: `sum(remaining_purse) + sum(total_spend) == sum(starting_purse)`
- **JSON validation (Node.js):** **7 / 7** files valid.
- **Portability scan (`Get-ChildItem -File -Recurse core/`):** **`PORTABILITY_CLEAN`** — zero `<windows.h>`, `<Engine.h>`, `UObject`, `AActor`, `<jni.h>`, or `<iostream>` includes.

---

## 5. Known Limitations

1. **No AI bidder personalities yet:** `record_ai_exit_reason` and `AuctionPublicSnapshot` are ready; actual AI valuation & the 5 bidder personas belong to **Sprint 1.4 (`m07_ai_decision_core`)**.
2. **No live clock / network transport yet:** `lot_timer_sec` & `anti_snipe_extension_sec` are stored in `AuctionConfig` for future authoritative multiplayer (`m12`); Sprint 1.3 operates deterministically on discrete commands.
3. **No persistence/serialization yet:** Saving/resuming mid-auction belongs to **Sprint 1.7 (`m08_save_serializer`)**.
4. **No sealed-bid or snake-draft modes yet:** Current engine focuses cleanly on English ascending-bid Mega/Mini franchise auctions per Prototype 1 scope.

---

**STOPPING after Sprint 1.3 — awaiting explicit approval before Sprint 1.4 (`m07_ai_decision_core`).**
