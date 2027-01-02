# 21 — Sprint 1.7 Completion Report (`m08_save_serializer`)

**Sprint:** **1.7 — `m08_save_serializer` (Versioned, Atomic, Crash-Safe Persistence & Deterministic Continuation)**
**Completion Date:** 02 January 2027
**Status:** **COMPLETE & VERIFIED — Stopping cleanly before Sprint 1.8.**
**Scope Check:** **Zero** cloud saves, accounts, online sync, multiplayer networking, UI save/load menus, CLI bridge, `m09_replay_diag`/replay viewer, Unreal Engine integration, compression, or encryption were started.

---

## 1. Pre-Implementation & Baseline Verification

- **Project directory:** `C:\Users\HP\Desktop\play\CricketLegends`
- **Branch:** `main`, matched `origin/main` at Sprint 1.6 commit `2a3fb49f0e73b7f1fa9a3617190726c687e485f4`.
- **Preserved untouched:** `core/m01_core_types/*`, `core/m02_rules_engine/*`, `core/m03_ball_physics/*`, `core/m07_ai_decision_core/*`, `data/*` (schemas, sample JSON, `en_keys.json`), docs `01`–`19`, and both root PDFs.

---

## 2. Implemented Features & Approved Decisions

### 2.1 Minimal Non-Breaking Checkpoint Interfaces (`m06`, `m05`, `m04`)
- **`m06_career_world` (`TeamManager`):** Added `CareerWorldSnapshot`, `export_snapshot()`, and atomic `import_snapshot(...)` (validating teams, players, categories, unique squad ownership, and selection membership before mutating state).
- **`m05_auction_engine` (`AuctionEngine`):** Added `AuctionCheckpointState`, `export_checkpoint()`, and atomic `import_checkpoint(...)` (validating config, participating teams, purses, lots, active indices, passed teams, and unsold/retained references).
- **`m04_match_sim` (`MatchSimEngine`):** Added `MatchTeamCheckpoint`, `MatchActiveInningsCheckpoint`, `MatchCheckpointState`, `export_checkpoint()`, and atomic `import_checkpoint(...)` (rejecting `{0,0,0,0}` RNG state, non-finite pitch/dynamic floats, out-of-range active indices, and mismatched completed event logs via `audit_event_log_against_scorecard`).

### 2.2 `core/m08_save_serializer` (`cl::m08_save_serializer`, `namespace cl::save`)
- **Versioned JSON Envelope (`CL_SAVE_V1`, `kCurrentSaveSchemaVersion = 1`):** Reuses `cl::core::JsonValue`, `parse_json`, and `dump_json` with zero new dependencies.
- **Exact Bit-Preserving Encoding (Zero Changes to `m01/json.cpp`):**
  - All `std::uint64_t` values (`initial_seed`, `rng_state[0..3]`, `digest_hash`, `event_seq`, `saved_seq`, bid counters) encoded as exact **16-character lowercase hex strings**.
  - All critical simulation `float`/`double` values encoded via C++20 `std::bit_cast` (**8-hex `float` / 16-hex `double`**), rejecting `NaN` and `Infinity` bit patterns on decode.
- **64-bit FNV-1a Payload Checksum:** Computed over canonical compact `dump_json(payload, false)`; any tampered or truncated payload fails cleanly.
- **Compact Default Saves:** `include_trajectory_samples = false` by default, with explicit opt-in support (`true` verified larger than compact save).
- **Versioning & Migration Registry:** `register_migration` (strict `+1` monotonic hops), `apply_migrations`, future-version rejection (`SAVE_ERR_UNSUPPORTED_FUTURE_VERSION`), missing-hop rejection (`SAVE_ERR_UNSUPPORTED_OLD_VERSION`), and safe handling of unknown top-level envelope keys (recorded in `warning_keys`).
- **Untrusted Input Hardening:** Bounded regular-file reader (rejects empty files, symlinks, non-regular files, and files exceeding `max_file_bytes = 16 MiB`), strict slot-name allowlist `[a-zA-Z0-9_-]{1,48}` blocking traversal (`/`, `\`, `..`) and reserved Windows device names (`CON`, `PRN`, `AUX`, `NUL`, `COM1`–`COM9`, `LPT1`–`LPT9`), zero `std::stoi` exception traps on malformed keys.
- **Windows-Safe Atomic Save & 3-Slot Backup Ring (`E3`):**
  - Writes `<slot>.json.tmp`, flushes/closes, verifies written byte count, invokes optional `DurabilityFlushFn` adapter hook (keeping `core/` free of `<windows.h>` / POSIX headers).
  - Rotates existing backups (`.bak1 → .bak2`, `primary → .bak1`, preserving oldest backup in `.bak_keep` until final replacement succeeds) and rolls back the entire ring if final replacement fails.
  - `load_validated_file` attempts primary → `.bak1` → `.bak2`, reporting `used_backup_index` and skipped slot reasons cleanly.
- **Metadata & Inspection:** `inspect_metadata`, `inspect_slot_metadata`, and `list_save_slots`.

---

## 3. Files Created & Modified

### Created
- `core/m08_save_serializer/CMakeLists.txt`
- `core/m08_save_serializer/include/cl/save/save_types.hpp`
- `core/m08_save_serializer/include/cl/save/save_serializer.hpp`
- `core/m08_save_serializer/src/save_codec.cpp`
- `core/m08_save_serializer/src/save_storage.cpp`
- `tests/unit/test_m08_save_serializer.cpp` (`69` assertions covering bit-exact helpers, path safety, untrusted inputs, career/auction/match round-trips, migrations, Windows atomic saves, fault injection, and 3-slot backup recovery)
- `tests/invariants/test_save_resume_determinism.cpp` (`50` T20 + `50` Super Over + `20` mid-auction reload comparisons)
- `docs/20_SPRINT_1_7_PLAN.md` (included in Sprint 1.7 commit)
- `docs/21_SPRINT_1_7_COMPLETION_REPORT.md` — this report.

### Modified (Minimal & Non-Breaking)
- `core/m06_career_world/include/cl/career/team_manager.hpp` & `src/team_manager.cpp`
- `core/m05_auction_engine/include/cl/auction/auction_engine.hpp` & `src/auction_engine.cpp`
- `core/m04_match_sim/include/cl/match/match_sim.hpp` & `src/match_sim.cpp`
- `CMakeLists.txt`, `tests/unit/CMakeLists.txt`, `tests/invariants/CMakeLists.txt`

---

## 4. Build, Test, Determinism & Windows Recovery Results

Built via `vcvars64.bat` (`MSVC 19.44.35230`, VS 2022 Build Tools `17.14.47`, Win SDK `10.0.26100.0`, `CMake 4.5.2`, `Ninja 1.13.2`), strictly honoring **`jobs: 4`**.

- **Debug build:** **0 warnings, 0 errors**.
- **Release build:** **0 warnings, 0 errors**.
- **Portability scan (`core/`):** Clean — zero `#include`/usage of `<windows.h>`, `<Engine.h>`, `UObject`, `AActor`, `<jni.h>`, `<iostream>`, or `<random>`/`std::mt19937` (only hit is the explanatory comment in `core/m01_core_types/include/cl/core/seeded_rng.hpp:12`).
- **JSON validation (Node.js):** **`7/7` valid**.

### Full CTest Results (`14/14` Passed in Both Debug & Release)

| Test Target | Debug Result | Debug Time | Release Result | Release Time |
|---|---|---:|---|---:|
| `unit_m01_core_types` | `1172/1172 [OK]` | `0.15 s` | `1172/1172 [OK]` | `0.06 s` |
| `unit_m06_career_world` | `149/149 [OK]` | `0.17 s` | `149/149 [OK]` | `0.07 s` |
| `unit_m05_auction_engine` | `94/94 [OK]` | `0.20 s` | `94/94 [OK]` | `0.08 s` |
| `unit_m07_ai_decision_core` | `79/79 [OK]` | `0.19 s` | `79/79 [OK]` | `0.08 s` |
| `unit_m02_rules_engine` | `125/125 [OK]` | `0.08 s` | `125/125 [OK]` | `0.06 s` |
| `unit_m03_ball_physics` | `113/113 [OK]` | `0.16 s` | `113/113 [OK]` | `0.10 s` |
| `unit_m04_match_sim` | `178/178 [OK]` | `0.89 s` | `178/178 [OK]` | `0.13 s` |
| `unit_m08_save_serializer` | `69/69 [OK]` | `0.49 s` | `69/69 [OK]` | `0.19 s` |
| `invariant_m05_auction_fuzz` | `1000 auctions, 0 violations [OK]` | `2.76 s` | `1000 auctions, 0 violations [OK]` | `0.26 s` |
| `invariant_m07_ai_auction_sim` | `200 auctions, 34800 exit logs, 0 violations [OK]` | `76.37 s` | `200 auctions, 34800 exit logs, 0 violations [OK]` | `3.88 s` |
| `invariant_m02_m03_delivery_sanity` | `rpo=9.1599, extras=6.13822%, blocked=7, violations=0 [OK]` | `0.20 s` | `rpo=9.1599, extras=6.13822%, blocked=7, violations=0 [OK]` | `0.05 s` |
| `invariant_m04_match_audit` | `200 T20 + 500 SO, 45771 events, digest=4377785028355152512, violations=0 [OK]` | `7.85 s` | `200 T20 + 500 SO, 45771 events, digest=4377785028355152512, violations=0 [OK]` | `0.46 s` |
| `invariant_m08_save_resume_determinism` | `50 T20 + 50 SO + 20 auctions, digest=15842434316890276660, violations=0 [OK]` | `30.49 s` | `50 T20 + 50 SO + 20 auctions, digest=15842434316890276660, violations=0 [OK]` | `2.34 s` |
| `balance_m04_t20_10k` | `10k T20, mean=169.08, rpo=8.40, extras=4.47%, violations=0 [OK]` | `201.68 s` | `10k T20, mean=169.08, rpo=8.40, extras=4.47%, violations=0 [OK]` | `23.96 s` |
| **Total** | **`14/14` Passed (100%)** | **`322.38 s`** | **`14/14` Passed (100%)** | **`32.21 s`** |

- **Exact Bit-for-Bit Debug/Release Parity:** Identical `m08` determinism digest (`15842434316890276660`), identical `m04` audit digest (`4377785028355152512`), identical `10,000`-match distributions, and `0` violations across every suite.
- **Verified Windows Backup & Fault-Injection Scenarios:** Save over existing primary, save over full `.bak1`/`.bak2` ring, injected temp-write failure, injected final-replace failure (full ring rollback confirmed), durability-flush hook failure rollback, corrupt primary → `.bak1` recovery (`used_backup_index == 1`), corrupt primary + `.bak1` → `.bak2` recovery (`used_backup_index == 2`), and corrupt-all clean failure.

---

## 5. Known Limitations

- **OS-Level Power-Loss Sync:** Pure C++20 `std::ofstream` omits OS-specific `FlushFileBuffers()` / `fsync()` inside `core/` to stay platform-neutral; Stage 2/3 adapters should inject a concrete `SaveOptions::durability_flush` callback.
- **Windows Antivirus Handle Note:** While the backup/rollback sequence handles transient rename errors safely without losing existing saves, concurrent external file locks held across multiple consecutive saves can still cause a save call to return `SAVE_REPLACE_FAILED`.
- **Uncompressed JSON & No Encryption:** Chosen intentionally for Phase 1 debuggability and zero dependencies (`include_trajectory_samples = false` keeps match saves compact).
- **External Stateful Controllers:** `DefaultTacticalController` is stateless; future custom stateful tactical controllers must persist their own state externally if introduced.
- **Deferred Work:** `m09_replay_diag`, `cli_test_harness`, `proto_2d_ui` (Sprint 1.8), cloud saves, accounts, and UE5/Android packaging remain untouched.

---

## 6. Next Steps (Awaiting Approval)

- **STOP after Sprint 1.7.**
- Do **not** begin Sprint 1.8 (`cli_test_harness` + `proto_2d_ui` or `m09_replay_diag`) without explicit user approval.
