# 11 — Sprint 1.2 Completion Report (`m06_career_world` Lite)

**Sprint:** **1.2 — `m06_career_world` Lite (Team Creation, Squad Registration & Playing XI Validation)**
**Completion Date:** 31 December 2026
**Status:** **COMPLETE & VERIFIED — Stopping cleanly before Sprint 1.3.**
**Scope Check:** **Zero** auction engine (`m05`), AI bidder (`m07`), match simulation (`m04`), tournament, Unreal Engine 5, or Android implementation code was started.

---

## 1. Pre-Implementation Verification & Exit Code 1 Investigation

- **Git sync check:** Branch `main` was clean and matched `origin/main` exactly at Sprint 1.1 commit `acc14a11889e2697d8c847ba5cb72adf293eae9f`.
- **Root cause of earlier portability-check exit code `1`:** Confirmed empirically. Passing a wildcard path (`core\m01_core_types\**\*`) directly to `Select-String -Path` in PowerShell 5.1 causes it to attempt reading subdirectories (e.g., `include\cl`), setting `$? = False` (exit code `1`) even with `-ErrorAction SilentlyContinue`. Scanning files explicitly via `Get-ChildItem -File -Recurse | Select-String` confirmed **`PORTABILITY_CLEAN`** with exit code `0` — zero forbidden headers exist anywhere inside `core/`.

---

## 2. Files Implemented & Modified

### Added
- `core/m06_career_world/CMakeLists.txt` — Static library `cl_m06_career_world` (`cl::m06_career_world`), linking `cl::m01_core_types`, C++20 strict.
- `core/m06_career_world/include/cl/career/team_manager.hpp` — `MatchdaySelectionLimits`, `MatchdaySelection`, `SquadSummary`, `is_wicketkeeper_option`, `is_bowling_option`, and `TeamManager`.
- `core/m06_career_world/src/team_manager.cpp` — Implements:
  - Team creation, batch registration, editing (preserves immutable `TeamId` & squad), and removal (releases assigned players cleanly). Reuses `cl::core::validate_teams` with zero duplication.
  - Player registration (reuses `cl::core::validate_players` with FK checks against registered teams).
  - Squad assignment enforcing double-assignment prevention, `max_squad`, and `max_overseas_squad`.
  - Safe unassignment maintaining matchday selection integrity (removes from subs/reserves cleanly; clears saved XI if an XI member is removed).
  - Squad size & role validation (`min/max_squad`, `max_overseas_squad`, minimum keepers & bowling options) and `SquadSummary`.
  - Playing XI, substitute & reserve validation (`xi_size`, duplicates, squad membership, `max_overseas_xi`, `min_wicketkeepers_xi`, `min_bowling_options_xi`, captain/WK checks, batting-order permutation, bowling-priority eligibility, cross-list uniqueness across XI ∪ subs ∪ reserves, and optional ruleset flags disabling substitutes/reserves). Atomic write: rejected selections never overwrite a stored valid selection.
- `tests/unit/test_m06_career_world.cpp` — Unit test suite (`98` assertions covering valid & invalid flows + edge cases).
- `docs/11_SPRINT_1_2_COMPLETION_REPORT.md` — This report.

### Modified (Minimal)
- `CMakeLists.txt` — Added `add_subdirectory(core/m06_career_world)`.
- `tests/unit/CMakeLists.txt` — Added `test_m06_career_world` executable and `unit_m06_career_world` CTest entry.

### Preserved Unchanged
- `core/m01_core_types/*`, all Phase 0 docs, JSON schemas, fictional sample data, localization keys, and both PDFs remain completely untouched.

---

## 3. Build, Test, JSON & Portability Verification Results

Built via `vcvars64.bat` (`MSVC 19.44.35230`, `CMake 4.5.2`, `Ninja 1.13.2`), honoring the **maximum 4 parallel jobs** cap:

| Preset | Warnings / Errors | `unit_m01_core_types` | `unit_m06_career_world` | Overall CTest |
| :--- | :---: | :---: | :---: | :---: |
| **`win-msvc-debug`** | **0 warnings, 0 errors** | `1172/1172` `[OK]` (`0.03s`) | `98/98` `[OK]` (`0.12s`) | **`2/2` Passed (`0.31s`)** |
| **`win-msvc-release`** | **0 warnings, 0 errors** | `1172/1172` `[OK]` (`0.02s`) | `98/98` `[OK]` (`0.10s`) | **`2/2` Passed (`0.20s`)** |

- **JSON validation (Node.js):** **7 / 7** files valid.
- **Portability scan (`Get-ChildItem -File -Recurse core/`):** **`PORTABILITY_CLEAN`** — zero `windows.h`, `Engine.h`, `UObject`, `AActor`, `jni.h`, or `iostream` includes in `core/`.

---

## 4. Known Limitations (Honest Scope Notes)

1. **`is_bowling_option` heuristic:** Currently treats any player with `bowling_style != BowlingStyle::None` as a bowling option (including part-timers like `PL_0002`, who has `bowl_accuracy = 48`). A stricter accuracy/specialist threshold can be added later as ruleset policy if desired.
2. **Substitute/reserve ruleset JSON fields:** `MatchdaySelectionLimits` is exposed cleanly in `m06_career_world` because `prototype1_ruleset.json` does not yet define explicit `max_substitutes`/`max_reserves` keys (defaults to `4` / `10`, both toggleable).
3. **No persistence/serialization yet:** Saving/loading `TeamManager` state belongs to Sprint 1.7 (`m08_save_serializer`).
4. **No auction, AI, rules, match simulation, or 2D UI yet:** Those belong to Sprints 1.3–1.8.

---

**Sprint 1.2 is verified, clean, and ready for Sprint 1.3 (`m05_auction_engine`) upon user approval.**
