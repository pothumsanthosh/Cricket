# 13 — Sprint 1.2 Final Completion Report (`m06_career_world` Lite)

**Sprint:** **1.2 — `m06_career_world` Lite (Team Management, Squads, Transfers, Playing XI & Substitutes/Reserves)**
**Completion Date:** 31 December 2026
**Status:** **COMPLETE & VERIFIED — Stopping cleanly before Sprint 1.3.**
**Commit Sequence:** Built atop initial Sprint 1.2 commit `b3aab76` and Global Realism Requirements `191cd88` (both preserved untouched).

---

## 1. Pre-Development Verification

- **Project directory:** `C:\Users\HP\Desktop\play\CricketLegends`
- **Branch:** `main` (clean working tree)
- **Pre-sprint sync:** Local `HEAD` == `origin/main` == `191cd88beee6a1663c82fd4e5514bd9fcc1fc626`
- **Preserved commits:** `91a707a` (Phase 0), `03c00e2` (Phase 1.0 plan/CMake), `7aeab2c` (toolchain report), `acc14a1` (Sprint 1.1 `m01_core_types`), `b3aab76` (Sprint 1.2 initial), `191cd88` (Global Realism Requirements).

---

## 2. Implemented Features (Complete Sprint 1.2 Scope)

- **A. Team management:** Create, batch-register, edit (preserving immutable `TeamId` & squads), remove (releasing players cleanly), unique ID validation, and **`TeamCategory` support (`Franchise`, `National`, `Custom`)** with getter/setter.
- **B. Squad management & transfers:** Player registration reusing `m01_core_types::validate_players`, squad assignment & removal, duplicate-player prevention, FK validation, configurable `max_squad` & `max_overseas_squad`, and **atomic `transfer_player(...)`** (pre-validates target team limits & gender pool *before* removing from source — failed transfers leave both teams untouched!).
- **C. Playing XI selection:** Exactly `xi_size` players (default `11`), rejects fewer/more players (incl. `10` & `12`), duplicate prevention, squad membership check, captain & wicketkeeper eligibility, batting-order permutation check, bowling-priority eligibility, overseas cap, and non-standard ruleset support (e.g., 7-a-side).
- **D. Substitutes & reserves:** Optional `MatchdaySelectionLimits` (`allow_substitutes`, `allow_reserves`, `max_substitutes`, `max_reserves`), cross-list uniqueness across **XI ∪ substitutes ∪ reserves**, and extensibility for competition rules.
- **E. Realism-aligned configurable policy & clear errors:** Added **`SquadRulesPolicy`** (`min_keeper_rating`, `min_bowler_accuracy`, `enforce_gender_pool`, `required_gender_pool`) so thresholds are configurable rather than hardcoded, supporting men's & women's competitions cleanly. Invalid selections never silently auto-correct or overwrite previously valid stored selections.

---

## 3. Files Created & Modified

### Modified in This Completion Pass
- `core/m06_career_world/include/cl/career/team_manager.hpp` — Added `TeamCategory`, `SquadRulesPolicy`, `set_team_category`/`get_team_category`, `transfer_player`, and configurable policy default params.
- `core/m06_career_world/src/team_manager.cpp` — Implemented team categories, atomic transfers, gender-pool enforcement, and configurable keeper/bowler qualification thresholds.
- `tests/unit/test_m06_career_world.cpp` — Expanded from `98` to **`149` assertions** adding coverage for team categories, atomic transfers (incl. rollback on full/overseas cap/wrong owner/self-transfer), strict `SquadRulesPolicy`, men's/women's pool enforcement, 12-player XI rejection, alternate 7-a-side ruleset, disabled reserves, and zero silent mutation.

### Created in This Completion Pass
- `docs/13_SPRINT_1_2_COMPLETION_REPORT.md` — This final Sprint 1.2 report.

*(Core `m01_core_types`, Phase 0 docs, JSON schemas, fictional sample data, localization keys, and both PDFs remain completely untouched.)*

---

## 4. Build, Test, JSON & Portability Verification Results

Built via `vcvars64.bat` (`MSVC 19.44.35230`, `CMake 4.5.2`, `Ninja 1.13.2`), honoring **max 4 parallel jobs**:

| Preset | Compiler Warnings / Errors | `unit_m01_core_types` | `unit_m06_career_world` | Overall CTest |
| :--- | :---: | :---: | :---: | :---: |
| **`win-msvc-debug`** | **0 warnings, 0 errors** | `1172/1172` `[OK]` (`0.07s`) | `149/149` `[OK]` (`0.81s`) | **`2/2` Passed (`0.97s`)** |
| **`win-msvc-release`** | **0 warnings, 0 errors** | `1172/1172` `[OK]` (`0.02s`) | `149/149` `[OK]` (`0.08s`) | **`2/2` Passed (`0.17s`)** |

- **Total unit assertions executed & passed:** **`1,321 / 1,321`** (`1,172` Sprint 1.1 + `149` Sprint 1.2).
- **JSON/schema validation (Node.js):** **7 / 7** files valid.
- **Portability scan (`Get-ChildItem -File -Recurse core/`):** **`PORTABILITY_CLEAN`** — zero `windows.h`, `Engine.h`, `UObject`, `AActor`, `jni.h`, or `iostream` includes.

---

## 5. Architecture & Design Decisions

1. **Non-breaking extension of `m01_core_types`:** Kept `TeamCategory` and `MatchdaySelection` inside `m06_career_world` so `m01_core_types` and `data/schemas/*.json` stayed untouched and backward-compatible.
2. **Atomic mutation guarantee:** Both `transfer_player` and `set_matchday_selection` validate every target constraint *before* mutating state.
3. **Global Realism Compliance (`docs/12`):** Clear error keys/messages (no silent fixes), extensible men's/women's pool enforcement, and zero hardcoded format-only thresholds.

---

## 6. Known Limitations

1. `TeamCategory` is currently stored inside `TeamManager` rather than `data/sample/fictional_teams.json` (defaults to `Franchise` when loading existing JSON files).
2. `MatchdaySelectionLimits` & `SquadRulesPolicy` are configured in C++ until ruleset JSON presets expand in later sprints.
3. Persistence/serialization belongs to Sprint 1.7 (`m08_save_serializer`).
4. Auction engine (`m05`), AI bidders (`m07`), rules/physics (`m02`/`m03`), match sim/Super Over (`m04`), and 2D UI (`proto_2d_ui`) have **not** been started.

---

## 7. GitHub Synchronization

- **Branch:** `main` → `origin/main` (normal push, no force-push or history rewrite).
- **Commit Hash:** Verified via `git rev-parse HEAD` & `git ls-remote origin refs/heads/main` after push (reported in final chat summary).

**STOPPING after Sprint 1.2 — awaiting explicit approval before Sprint 1.3 (`m05_auction_engine`).**
