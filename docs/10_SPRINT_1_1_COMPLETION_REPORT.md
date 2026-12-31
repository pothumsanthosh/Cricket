# 10 — Sprint 1.1 Completion Report (`m01_core_types`)

**Sprint:** **1.1 — `m01_core_types` (Foundation Types, Deterministic PRNG, JSON Parser & Data Loader)**
**Completion Date:** 31 December 2026
**Status:** **COMPLETE & VERIFIED — Stopping cleanly before Sprint 1.2.**
**Scope Check:** **Zero** Sprint 1.2+, auction, match-simulation, UI, Unreal Engine 5, or Android implementation code was written.

---

## 1. Files Implemented & Modified

### Added
- `core/m01_core_types/CMakeLists.txt` — Builds static library `cl_m01_core_types` (alias `cl::m01_core_types`, pure C++20, zero external dependencies).
- `core/m01_core_types/include/cl/core/types.hpp` — Portable fixed-width IDs/currency/seed aliases (`Credits = int64_t`, `Seed = uint64_t`), `ErrorCode`, `Error`, lightweight C++20 `Result<T>`, `ValidationIssue`/`ValidationReport`, and canonical localization key constants (`cl::core::loc::*`).
- `core/m01_core_types/include/cl/core/enums.hpp` — Canonical enums + `to_string` / `parse_*` helpers matching JSON schemas verbatim (`GenderPool`, `PrimaryRole`, `BattingHand`, `BowlingStyle`, `CapStatus`, `PitchProfile`, `AIPersonality`, `MatchFormat`, `PitchZone`, `LineZone`, `BatIntent`, `ExtraType`, `DismissalType`, `AuctionLotStatus`, `BidResultCode`, `AIExitReasonCode`).
- `core/m01_core_types/include/cl/core/seeded_rng.hpp` & `src/seeded_rng.cpp` — Cross-platform deterministic PRNG (**SplitMix64 seeding + xoshiro256\*\***) with rejection-sampled `uniform_int`, 53-bit `next_double`, `chance`, and `state`/`set_state` save/restore.
- `core/m01_core_types/include/cl/core/models.hpp` — Canonical entity and DTO structs (`PlayerRatings`, `Player`, `PlayerDynamicState`, `BoundaryDimensions`, `Team`, `TeamAuctionState`, `TeamPlayingXIState`, `MatchPreset`, `SuperOverRules`, `XIRestrictions`, `AuctionPreset`, `IncrementTier`, `BasePriceBands`, `Ruleset`, `WhyItHappenedRecord`, `BallOutcomeEvent`, `BidEntry`, `AIExitReason`, `AuctionLotRecord`).
- `core/m01_core_types/include/cl/core/json.hpp` & `src/json.cpp` — Minimal dependency-free RFC 8259 JSON parser & serializer (UTF-8 BOM handling, `\uXXXX` + surrogate-pair decoding, nesting-depth cap, line/column error reporting, pretty/compact dump).
- `core/m01_core_types/include/cl/core/data_loader.hpp` & `src/data_loader.cpp` — `LocalizationTable` (token substitution) + strict validators and loaders for Teams, Players (with optional `previous_team_id` foreign-key check), Rulesets (MCC 2026 ball size, Super Over rules, ascending increment ladder), and Localization tables.
- `tests/unit/CMakeLists.txt` & `tests/unit/test_m01_core_types.cpp` — Standalone unit test suite (`1,172` assertions, zero external test framework dependencies).
- `docs/10_SPRINT_1_1_COMPLETION_REPORT.md` — This report.

### Modified (Minimal)
- `CMakeLists.txt` — Added `/Zc:__cplusplus` under MSVC, `add_subdirectory(core/m01_core_types)`, and `if(CL_BUILD_TESTS) add_subdirectory(tests/unit) endif()`.

### Preserved Unchanged
- **All Phase 0 documentation, schemas, fictional sample data, localization keys, and both PDFs** remain completely untouched.

---

## 2. Build, Warning & Test Verification Results

Built via `vcvars64.bat` (`MSVC 19.44.35230`, `CMake 4.5.2`, `Ninja 1.13.2`), honoring the **maximum 4 parallel jobs** cap in `CMakePresets.json`:

| Preset | Configure | Build Warnings / Errors | CTest Result | Runtime |
| :--- | :---: | :---: | :---: | :---: |
| **`win-msvc-debug`** | `0.5s` | **0 warnings, 0 errors** (`/W4 /permissive- /utf-8 /EHsc /Zc:__cplusplus`) | **`1/1` Passed (`1172/1172` checks `[OK]`)** | `0.22s` |
| **`win-msvc-release`** | `0.1s` | **0 warnings, 0 errors** | **`1/1` Passed (`1172/1172` checks `[OK]`)** | `0.07s` |

**Test Coverage Executed:**
1. Fixed-width types (`sizeof(Credits) == 8`, `sizeof(Seed) == 8`), `__cplusplus == 202002L`, enum round-trips & invalid enum rejection, `Result<T>` ok/error paths.
2. `SeededRng` exact cross-run determinism, divergent seeds, state save/restore, `[0, 1)` doubles, unbiased `[1, 6]` integer bounds, `chance(0.0)`/`chance(1.0)`.
3. JSON parsing (strings, escapes, `\uXXXX`, ints, floats, bools, null, arrays, UTF-8 BOM), pretty dump round-trip, and malformed-input error rejection.
4. Real loading & validation of all existing repo JSON assets (`8` teams, `24` players with valid FK refs, `prototype1_ruleset.json` MCC 2026 / Super Over / auction presets, `en_keys.json` lookup + `{token}` formatting, missing-file error path).
5. Negative validation tests (bad ID patterns, duplicate Team IDs, invalid hex colours, out-of-range ratings/speeds/age/base price, broken `previous_team_id` FK, invalid ruleset ball size / Super Over / non-ascending increment tiers).

**JSON Schema & Sample Data Validation (Node.js):**
- All **7 / 7** JSON files under `data/` parsed cleanly as valid JSON.

---

## 3. Portability & Unreal Engine 5 Guardrails Check

- Verified zero Unreal Engine (`Engine.h`, `UObject`, `AActor`), Windows (`windows.h`), Android (`jni.h`), or console I/O (`iostream`) includes anywhere in `core/m01_core_types/`.
- Uses standard C++20 STL + `<cstdint>` fixed-width integers exclusively.

---

## 4. Known Limitations (Honest Scope Notes)

1. **No JSON Schema Runtime Interpreter:** C++ validators enforce the exact rules of `data/schemas/*.json` explicitly in code rather than evaluating arbitrary draft-2020-12 JSON Schema keywords dynamically.
2. **Sandbox PDB IPC (`C1902`):** Builds continue to run cleanly outside the restricted sandbox via `vcvars64.bat`; `/Z7` embedded debug info was not forced so normal MSVC PDB debugging works seamlessly in standard Developer Command Prompts.
3. **No Gameplay Modules Yet:** Auction engine (`m05`), team/XI manager (`m06`), AI bidders (`m07`), rules/physics (`m02`/`m03`), match simulator & Super Over (`m04`), save serializer (`m08`), replay (`m09`), and 2D UI (`proto_2d_ui`) belong to **Sprints 1.2–1.8** and have **not** been implemented.
4. **Unicode Path Handling on Windows:** `std::ifstream` takes UTF-8 `std::string` paths; non-ASCII Windows user-profile paths will be handled via `std::filesystem::u8path` / `path` wrapper inside `M8` when needed.

---

**Sprint 1.1 is verified, clean, and ready for Sprint 1.2 (`m06_career_world` Lite — Team Creation & Squad/XI Validation) upon user approval.**
