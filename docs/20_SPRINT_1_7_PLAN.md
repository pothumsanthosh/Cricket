# 20 — Sprint 1.7 Technical Plan & Readiness Assessment (`m08_save_serializer`)

**Status:** **PLANNING ONLY — Awaiting User Approval (Do NOT implement, modify source files, commit, or push yet)**
**Date:** 02 January 2027
**Baseline Verified:** `main` == `origin/main` == `2a3fb49f0e73b7f1fa9a3617190726c687e485f4` (Sprint 1.6 complete, clean working tree)
**Planned Module:** **`core/m08_save_serializer` (`cl::m08_save_serializer`, `namespace cl::save`)** — Pure C++20 Versioned, Atomic, Crash-Safe Persistence & Deterministic Continuation Engine

---

## 1. Sprint Objective

Deliver reliable, engine-independent, cross-platform (Windows x64 & future Android ARM64 / Linux) local save persistence for **Cricket Legends**, enabling:

1. Saving and loading **Match**, **Auction**, and **Career/Team World** states (plus save metadata and inspection without full load).
2. **Exact bit-for-bit deterministic continuation** — a mid-match or mid-auction save, loaded into a fresh engine instance and resumed, must produce the **exact same remaining event log, final statistics, and 64-bit outcome digest** as an uninterrupted run.
3. **Atomic write-then-rename persistence with a 3-slot backup ring (`E3`)** so interrupted writes or corrupt primaries never destroy a valid save and automatically fall back with clear diagnostic reporting.
4. **Versioned schema envelope (`SaveSchemaVersion = 1`) and migration registry (`E10`)** treating every save file as untrusted input with strict size, syntax, checksum, numeric, FK, invariant, and path-traversal guards.

---

## 2. Existing Persistence-Related Architecture & Exact Gaps Found

### 2.1 Module Audit

| Module | Current Persistence Readiness | Key Observation |
| :--- | :--- | :--- |
| **`m01_core_types`** | Has `JsonValue`, `parse_json`, `parse_json_file`, `dump_json`, `SeededRng::state()` / `set_state()`, `Result<T>`, `ErrorCode`. | **Zero changes required.** Found 3 subtle constraints in `json.cpp` handled cleanly inside `m08` (§3.2). |
| **`m02_rules_engine`** | Pure stateless functions. | **Zero state to serialize.** |
| **`m03_ball_physics`** | `PitchConditionState` & `PitchZoneWear` are plain value structs. | **Zero changes required.** |
| **`m04_match_sim`** | Owns `config_`, `phase_`, `rng_`, `pitch_state_`, `team_a_`, `team_b_`, `active_`, `scorecard_`, `event_log_`, `next_event_seq_`, `digest_hash_`, `super_overs_completed_`, `main_innings_2_batted_a_`, `pending_so_second_nom_`. `DefaultTacticalController` is **stateless**. | **Gap:** Needs minimal `export_checkpoint()` / `import_checkpoint()` (see §4.2). |
| **`m05_auction_engine`** | Owns `config_`, `phase_`, `participating_teams_`, `team_states_`, `retained_costs_`, `lots_`, `unsold_pool_`, `events_`, `current_lot_index_`, `is_accelerated_round_`, `current_high_bidder_id_`, `current_high_bid_`, `rtm_eligible_team_id_`, `passed_teams_`, `next_event_seq_`, bid counters. | **Gap:** Needs minimal `export_checkpoint()` / `import_checkpoint()` (see §4.2). |
| **`m06_career_world`** | Owns `teams_`, `team_categories_`, `players_`, `squads_`, `player_to_team_`, `selections_`. | **Gap:** Needs minimal `export_snapshot()` / `import_snapshot()` (see §4.2). |
| **`m07_ai_decision_core`** | Pure stateless auction AI (`AuctionAIDecisionCore`). | **Zero changes required.** |

### 2.2 Critical Findings From Inspecting `core/m01_core_types/src/json.cpp`
1. **`std::uint64_t` precision loss risk:** `JsonValue` stores integers as signed `std::int64_t` only. Values `> INT64_MAX` (common in `SeededRng::State[4]`, `initial_seed`, and FNV-1a `digest_hash_`) fall back to IEEE-754 `double` (53-bit mantissa), **silently truncating the bottom 11 bits** and breaking deterministic resume!
2. **`double` / `float` rounding drift:** `dump_json` formats doubles using `std::setprecision(15)` rather than full IEEE-754 round-trip precision (`17` digits), which can introduce 1-ULP drift in `fatigue`, `comfort_vs_pace`, `wear_01`, `rough_01`, `crack_01`, or `physics_dt_sec` across repeated save/load cycles.
3. **Unbounded file read:** `parse_json_file()` streams an entire file (`oss << ifs.rdbuf();`) without checking file size first. Untrusted save paths must **never** bypass size verification.

---

## 3. Save Format Recommendation

### 3.1 JSON vs. Compact Binary Evaluation

| Criterion | Versioned Structured JSON (Recommended) | Custom Compact Binary |
| :--- | :--- | :--- |
| **Phase 1 dependency cost** | **Zero** — reuses existing `cl::core::JsonValue` / `parse_json` / `dump_json`. | Requires custom reader/writer, endianness handling, bounds fuzzing. |
| **Cross-platform parity (Win64 / Android ARM64 / Linux)** | **Excellent** — UTF-8 text, zero struct-padding or alignment hazards. | Requires strict manual packing & byte-order serialization. |
| **Debuggability & playtest diagnostics** | **High** — human-readable, diffable, inspectable with any editor. | Opaque; requires dedicated decoder tool. |
| **Forward schema migration & unknown fields** | **Simple** — optional/unknown keys safely ignored with explicit schema version. | Fragile unless wrapped in TLV/protobuf framing. |
| **Typical Phase 1 file size** | Career/teams: `~5–40 KB`; Auction: `~20–120 KB`; Full T20 match: `~150–400 KB` (no trajectory samples) or `~1–2 MB` (with samples). | ~3–5× smaller, unnecessary overhead today. |
| **Compression / encryption** | **Deferred** — zero demonstrated need in offline Phase 1. | Deferred. |

**Recommendation:** Adopt **Versioned Envelope + RFC 8259 JSON (`SaveSchemaVersion = 1`)** for Sprint 1.7, storing:
- **Envelope header:** `schema_id` (`"CL_SAVE_V1"`), `schema_version` (`1`), `save_kind` (`"match"|"auction"|"career"`), `app_version` (`"0.1.0"`), `mcc_edition` (`"2026"`), `ruleset_id`, `saved_timestamp_seq` (or ISO-8601 UTC string when supplied by caller — no OS clock coupling inside `core/`!), `summary_label` (display-safe metadata), `checksum_algo` (`"fnv1a64"`), `payload_checksum` (16-hex string), and `payload` object.
- **Unknown fields:** Safely ignored when `schema_version` is supported (logged as informational warning in metadata if helpful), allowing minor forward-compatible metadata additions.
- **Future optional evolution:** If mobile save sizes ever exceed comfort thresholds in Stage 3, a gzip/binary envelope wrapper can be introduced as `SaveSchemaVersion = 2` without altering inner domain DTO contracts.

### 3.2 Exact Bit-Preserving Encoding Inside `m08` (Zero Edits to `m01`)
- **All `std::uint64_t` fields** (`initial_seed`, `rng_state[0..3]`, `digest_hash`, `event_seq`, `timestamp_seq`) are encoded as **exact 16-char lowercase hex strings** (e.g., `"0f1e2d3c4b5a6978"`).
- **All deterministic simulation `float`/`double` fields** (`fatigue`, `current_form`, `comfort_vs_pace`, `comfort_vs_spin`, `hardness`, `grass_cover`, `moisture`, `wear_01`, `rough_01`, `crack_01`, `physics_dt_sec`, `effort_level`) are encoded with **exact IEEE-754 bit patterns** via C++20 `std::bit_cast<std::uint32_t>` / `std::bit_cast<std::uint64_t>` hex strings (with readable numeric mirror optional or concise single representation where appropriate) — guaranteeing **zero 1-ULP drift** across save/load/resume!

---

## 4. Module Architecture, Dependency Graph & Proposed Public API

### 4.1 Dependency Graph (Strict Unidirectional — Zero Cycles)
```text
Layer B (S1.7):   m08_save_serializer
                   ├──► m04_match_sim       (MatchCheckpointState export/import)
                   ├──► m05_auction_engine  (AuctionCheckpointState export/import)
                   ├──► m06_career_world    (CareerWorldSnapshot export/import)
                   ├──► m03_ball_physics    (PitchConditionState POD)
                   ├──► m02_rules_engine    (InningsBallState, MatchOutcomeResult)
                   └──► m01_core_types      (JsonValue, parse_json, dump_json, SeededRng, Result<T>)
```
*(No dependency on `m07_ai_decision_core` — `m07` is completely stateless!)*

### 4.2 Required Minimal Interface Additions (Explained)
Sprint 1.7 keeps all completed logic **unchanged** and adds only pure snapshot/checkpoint accessors so engines can persist & resume internal state cleanly without breaking encapsulation:

1. **`core/m06_career_world` (`TeamManager`):**
   - `CareerWorldSnapshot export_snapshot() const;`
   - `cl::core::Result<bool> import_snapshot(const CareerWorldSnapshot& snapshot);` *(validates all team/player IDs, categories, squad memberships, FK refs, and matchday selections **atomically before** mutating internal maps)*.
2. **`core/m05_auction_engine` (`AuctionEngine`):**
   - `AuctionCheckpointState export_checkpoint() const;`
   - `cl::core::Result<bool> import_checkpoint(const AuctionCheckpointState& checkpoint);` *(validates phase consistency, participating teams exist in `team_manager_`, lot indices in bounds, non-negative purses, no duplicate awards, then restores atomically)*.
3. **`core/m04_match_sim` (`MatchSimEngine`):**
   - `MatchCheckpointState export_checkpoint() const;`
   - `cl::core::Result<bool> import_checkpoint(const MatchCheckpointState& checkpoint);` *(validates phase, RNG non-zero state, striker/non-striker/bowler indices in bounds, finite pitch/dynamic floats, event-log vs. scorecard consistency via existing `audit_event_log_against_scorecard` when events are present, then restores atomically)*.

*(Note: Zero changes to `m01_core_types`, `m02_rules_engine`, `m03_ball_physics`, `m07_ai_decision_core`, `data/schemas/*`, `data/sample/*`, or `en_keys.json`.)*

### 4.3 Planned Files for `core/m08_save_serializer/`
- `CMakeLists.txt` — static library `cl_m08_save_serializer` (`cl::m08_save_serializer`), `cxx_std_20`.
- `include/cl/save/save_types.hpp` — `kCurrentSaveSchemaVersion = 1`, `kSaveSchemaId = "CL_SAVE_V1"`, `SaveKind` (`Career`, `Auction`, `Match`), `SaveOptions` (`max_file_bytes`, `backup_count = 2`, `pretty_print = false`, `include_trajectory_samples = false`), `SaveMetadata`, `SaveWriteResult`, `LoadResult<T>` (includes `used_backup_index`, `migrated_from_version`, `warning_keys`), `IMigrationStep`.
- `include/cl/save/save_serializer.hpp` — `SaveSerializer` public API:
  - **Safe path helper:** `resolve_slot_path(save_dir, slot_name)` → `Result<std::string>` (blocks traversal, illegal chars, reserved Windows device names).
  - **In-memory encode/decode (cross-platform pure strings — testable without disk I/O!):**
    - `serialize_career(snapshot, metadata, options)` → `Result<std::string>`
    - `deserialize_career(json_text, options)` → `Result<LoadResult<cl::career::CareerWorldSnapshot>>`
    - `serialize_auction(checkpoint, metadata, options)` → `Result<std::string>`
    - `deserialize_auction(json_text, options)` → `Result<LoadResult<cl::auction::AuctionCheckpointState>>`
    - `serialize_match(checkpoint, metadata, options)` → `Result<std::string>`
    - `deserialize_match(json_text, options)` → `Result<LoadResult<cl::match::MatchCheckpointState>>`
    - `inspect_metadata(json_text, options)` → `Result<SaveMetadata>`
  - **Atomic disk I/O with backup ring & recovery:**
    - `save_atomic_file(save_dir, slot_name, serialized_json, options)` → `Result<SaveWriteResult>`
    - `load_validated_file<T>(save_dir, slot_name, decode_fn, options)` → `Result<LoadResult<T>>` *(primary → `.bak1` → `.bak2` fallback!)*
    - `inspect_slot_metadata(save_dir, slot_name, options)` → `Result<SaveMetadata>`
    - `list_save_slots(save_dir)` → `Result<std::vector<SaveMetadata>>`
  - **Migration registry:**
    - `register_migration(from_version, to_version, fn)`
    - `apply_migrations(envelope_obj, from_version, target_version)` → `Result<cl::core::JsonValue>`
- `src/save_codec.cpp` — strict JSON encoding/decoding, hex `uint64_t` & IEEE-754 bit helpers, FNV-1a 64-bit checksum, deep structural & semantic validation.
- `src/save_storage.cpp` — path validation, bounded reads, temp-file write + verify + backup rotation + atomic rename + fallback recovery (using portable `std::filesystem` + `std::fstream` ONLY — zero `<windows.h>`!).
- `tests/unit/test_m08_save_serializer.cpp`
- `tests/invariants/test_save_resume_determinism.cpp`

---

## 5. Serialization & Deserialization Design

1. **Canonical checksum:** Compute 64-bit FNV-1a over the exact compact serialized JSON string of `payload` (`dump_json(payload_val, false)`). Store in header as `payload_checksum` (16-hex string). On load, recompute over the parsed `payload` compact dump and require exact equality before trusting any field!
   - *Subtle note:* `JsonValue::Object` is a sorted `std::map<std::string, JsonValue, std::less<>>`, so `dump_json(payload, false)` produces deterministic sorted key ordering across runs! **Caveat:** If an older save contains unknown future fields inside `payload`, verify whether checksum should hash the raw `payload` JSON substring or parsed object — hashing `dump_json(parsed_payload, false)` handles whitespace/pretty-printing changes cleanly AND detects any tampering or truncation!
2. **Envelope structure:**
   ```text
   {
     "schema_id": "CL_SAVE_V1",
     "schema_version": 1,
     "save_kind": "match" | "auction" | "career",
     "app_version": "0.1.0",
     "mcc_edition": "2026",
     "ruleset_id": "...",
     "saved_seq": "0000000000000001",
     "summary_label": "...",
     "checksum_algo": "fnv1a64",
     "payload_checksum": "<16-hex>",
     "payload": { ... }
   }
   ```
3. **Optional trajectory trimming:** `SaveOptions::include_trajectory_samples` defaults to `false` for compact fast per-ball autosaves (`~150–400 KB` max), while allowing `true` for diagnostic captures.
4. **Strict parse-then-validate-then-commit:** Never mutate the caller's live `TeamManager`, `AuctionEngine`, or `MatchSimEngine` until parsing, checksum, migration, schema validation, and domain invariant checks **all** succeed.

---

## 6. Deterministic Continuation Strategy

To guarantee **exact resume** (not just identical final score):

- **Match checkpoint captures:**
  - `config` (`match_id`, `ruleset_id`, `preset`, `super_over_rules`, `xi_rules`, `selection_limits`, `squad_policy`, `ball_size`, `pitch_profile`, `boundary_m`, `physics_dt_sec` as exact double bits, `max_super_overs`, `record_ball_events`, `record_trajectory_samples`).
  - `phase`, `super_overs_completed`, `main_innings_2_batted_a`, `pending_so_second_nom`.
  - **`rng`** (`initial_seed` + `state[0..3]` as 5× 16-hex strings; **reject `{0,0,0,0}` degenerate state!**).
  - **`pitch_state`** (profile, ball age, ball size, boundaries, exact bit patterns for `hardness`, `grass_cover`, `moisture`, and all 4 `PitchZoneWear` entries).
  - **`team_a` & `team_b`** (team metadata, `MatchdaySelection`, ordered `xi_players`, `dyn_states` with exact float bit patterns, `legal_balls_bowled`, `overs_completed`, `so_prior_bowlers`, `so_dismissed_batters`, `keeper_idx`).
  - **`active_innings`** (`is_super_over`, `super_over_number`, `innings_index`, `batting_is_a`, `preset`, `rules_state` including **`is_free_hit_active`** and `previous_over_bowler_id`, `card`, `batter_order_indices`, `bat_card_slot`, `bowl_card_slot`, `balls_faced_this_innings`, `striker_order_pos`, `non_striker_order_pos`, `next_batter_order_pos`, `current_bowler_xi_idx`, `need_new_bowler`, `current_over_bowler_runs`, `active_partnership`, `so_allowed_bowler_xi`, `so_max_wickets`, `innings_overs_bowled_by_xi`).
  - `scorecard`, `event_log`, `next_event_seq`, and `digest_hash` (16-hex string).
- **Tactical controller state:** `DefaultTacticalController` is 100% stateless — zero hidden state! (Document clearly that custom external stateful controllers are responsible for their own state if added later.)
- **Auction checkpoint captures:** Complete lot list, bid history, `ai_exit_reasons`, `team_states`, `retained_costs`, `unsold_pool`, `passed_teams`, `current_lot_index`, `current_high_bidder_id`, `current_high_bid`, `rtm_eligible_team_id`, `is_accelerated_round`, `events`, `next_event_seq`, and bid counters — resuming mid-lot or mid-RTM cleanly!
- **Equivalence verification:** Run a continuous T20 match (and auction) from start to finish; simultaneously run a twin that saves mid-innings (e.g., ball 37 on a live free hit, and again mid-Super-Over!), loads into a **brand-new `MatchSimEngine` instance**, and finishes. Assert **100% identical** final `event_log`, `MatchScorecard`, and `compute_state_digest()`!

---

## 7. Atomic Save & 3-Slot Backup Recovery Design

1. **Write path (`save_atomic_file`):**
   - Validate `slot_name` (safe identifier `[a-zA-Z0-9_-]{1,48}`, `.json` extension appended internally — never accept raw user-supplied directory separators or `..`).
   - Enforce `serialized_json.size() <= options.max_file_bytes` (default `16 MiB`).
   - Ensure `save_dir` exists; write complete bytes to `<slot>.json.tmp` and flush/close; verify `ifs.good()` and exact written file size via `std::filesystem::file_size`.
   - **Pre-rotation guard:** Only rotate `<slot>.json` → `<slot>.json.bak1` → `<slot>.json.bak2` if existing `<slot>.json` exists (never delete good backups when `.tmp` write fails!).
   - **Portable replacement:** Move `<slot>.json.tmp` into `<slot>.json`. Because MSVC `std::filesystem::rename` can fail if destination exists on Windows when antivirus holds a brief handle, perform clean rotation (`bak1 → bak2`, `primary → bak1`, `tmp → primary`), and if `tmp → primary` fails, immediately restore `bak1 → primary` and return a clear `SaveError` — **never leaving the slot empty when a valid backup exists!**
   - **Honest OS-durability caveat:** Pure standard C++20 `std::ofstream` does not expose POSIX `fsync()` / Win32 `FlushFileBuffers()` without platform headers. To preserve zero OS headers inside `core/`, document this honestly as a Phase 1 limitation and expose an optional `durability_flush` hook for Stage 2/3 platform adapters (`M10`/`M11`).
2. **Read/recovery path (`load_validated_file`):**
   - Try candidate sequence: `[<slot>.json, <slot>.json.bak1, <slot>.json.bak2]`.
   - For each candidate: bounded-size check → read → JSON parse → envelope/version/checksum check → migration (if older supported version) → domain validation + `import_*`.
   - First valid candidate succeeds and reports `used_backup_index` (`0` = primary, `1` = `.bak1`, `2` = `.bak2`) plus exact failure reasons of skipped corrupt slots!
   - If **all** candidates fail or are missing, return structured `Result::fail` with error details (never fabricate empty state and never overwrite existing files).

---

## 8. Versioning & Migration Strategy

- `kCurrentSaveSchemaVersion = 1`.
- **Same version (`v == 1`):** Validate directly.
- **Future version (`v > kCurrentSaveSchemaVersion`):** Reject immediately with `SAVE_ERR_UNSUPPORTED_FUTURE_VERSION` (never silently strip unknown fields from a newer game version!).
- **Older version (`v < kCurrentSaveSchemaVersion`):** Look up explicit step-by-step migration chain in registry (`v → v+1 → ... → current`). If any hop is missing or fails validation, reject with `SAVE_ERR_UNSUPPORTED_OLD_VERSION` / `SAVE_ERR_MIGRATION_FAILED` (never guess unsafe defaults!).
- **Safe optional defaults:** Only non-critical optional metadata fields (e.g., `summary_label`, `trajectory_samples`) default safely when omitted; missing required state fields (`rng_state`, `phase`, `team_a`, `active_innings`, `payload_checksum`) always hard-fail.

---

## 9. Security & Untrusted Input Protections

| Threat | Mitigation |
| :--- | :--- |
| **Oversized / DoS file** | Pre-read `std::filesystem::file_size` check + bounded read capped at `max_file_bytes` (`16 MiB` default). |
| **Deeply nested JSON stack overflow** | Already enforced by `JsonParser` (`kMaxJsonDepth = 64`). |
| **Malformed / truncated JSON** | `cl::core::parse_json` returns `ErrorCode::JsonParseError` cleanly; triggers backup fallback. |
| **Corrupted / tampered payload** | 64-bit FNV-1a checksum mismatch rejects file and triggers backup fallback. |
| **NaN / Infinity / corrupt float bits** | Reject JSON non-finite numbers + validate `std::isfinite(...)` after every `std::bit_cast` float/double decode! |
| **Degenerate RNG state** | Reject `SeededRng::State == {0, 0, 0, 0}` (invalid for `xoshiro256**`). |
| **Invalid FK / team / player IDs** | Re-validate references against loaded players/teams/XI before committing state. |
| **Impossible scorecards / negative purse** | Check `runs >= 0`, `wickets <= max_wickets`, `legal_balls <= max_legal_balls`, `remaining_purse >= 0`, valid indices, and run `audit_event_log_against_scorecard` when events exist. |
| **Path traversal / reserved names** | Strict `[a-zA-Z0-9_-]{1,48}` slot-name allowlist; reject `/`, `\`, `..`, null bytes, and Windows reserved names (`CON`, `PRN`, `AUX`, `NUL`, `COM1–9`, `LPT1–9`). |
| **Symlink escapes** | Reject non-regular files (`!std::filesystem::is_regular_file(p)`) / symlinks (`is_symlink(p)`). |

---

## 10. Test Strategy

### 10.1 `unit_m08_save_serializer` (~90–120 checks)
- Career/team/squad/selection round-trip (`TeamCategory`, custom team, atomic transfer state, XI/sub/reserve).
- Auction round-trip mid-retention, mid-live-lot, mid-RTM, and completed (verifies purse, `ai_exit_reasons`, `bid_history`, `unsold_pool`, `next_event_seq`).
- Match round-trip pre-toss, mid-innings 1, mid-free-hit, mid-innings 2, mid-Super-Over, and completed.
- Exact `uint64_t` bit preservation (`> INT64_MAX` seed/RNG/digest) and exact IEEE-754 float/double bit preservation.
- Metadata-only inspection (`inspect_metadata`, `inspect_slot_metadata`, `list_save_slots`).
- Migration framework test (synthetic v0→v1 test hook, unsupported future v99 rejection, missing hop v0→v2 rejection).
- Unknown extra fields safely ignored when checksum valid (within supported version).
- Untrusted input matrix: truncated JSON, malformed JSON, flipped checksum byte, missing required field, `NaN`/`Inf` bit pattern (`0x7FF8000000000000`), degenerate `{0,0,0,0}` RNG state, impossible scorecard (`wickets=12`, `legal_balls=200`), invalid FK player ID, negative purse, oversized file exceeding `max_file_bytes`, path traversal (`../evil`, `a/b`, `CON`).
- Atomic save & backup recovery: write v1 → write v2 (v1 moves to `.bak1`) → write v3 (v2→`.bak1`, v1→`.bak2`) → corrupt primary → load recovers `.bak1` with `used_backup_index == 1` → corrupt `.bak1` → load recovers `.bak2` with `used_backup_index == 2` → corrupt all → structured failure without altering files!
- Failed temp save preserves valid primary & backups intact.

### 10.2 `invariant_m08_save_resume_determinism`
- Runs **50 full T20 matches** + **50 standalone Super Overs** with mid-stream save/load/resume at multiple points (over 1, active free hit, innings break, over 16, Super Over setup) into fresh `MatchSimEngine` instances and compares **every final event record, full `MatchScorecard`, and 64-bit `event_digest_hash`** against continuous twin runs (`0` mismatches!).
- Runs **20 mid-auction save/load/resume cycles** (with `m07` AI bidders continuing after reload) and verifies identical final allocations, purses, and exit logs!
- Verifies bit-for-bit Debug/Release parity.

---

## 11. Measurable Acceptance Criteria

- [ ] `core/m08_save_serializer` builds as pure C++20 static lib (zero `<windows.h>`, `<Engine.h>`, `UObject`, `AActor`, `<jni.h>`, `<iostream>`, `<random>`/`std::mt19937`).
- [ ] Minimal `export_*`/`import_*` additions in `m06`, `m05`, `m04` introduce zero behavioral change to existing APIs (all 12 existing CTests stay 100% green).
- [ ] Continuous vs. save/load/resume determinism achieves **`0` event, scorecard, or digest mismatches** across 50 T20s, 50 Super Overs, and 20 mid-auction reloads.
- [ ] Backup recovery cleanly recovers `.bak1` and `.bak2` when primary/backup is corrupted or truncated; never overwrites a valid save with corrupt data.
- [ ] All untrusted-input security checks (oversized, NaN/Inf bit patterns, zero RNG, checksum tamper, future version, invalid FK, impossible scorecard, traversal/reserved names) fail cleanly with structured keys.
- [ ] **14/14 CTests pass (100%)** in both Debug and Release with **0 compiler warnings and 0 errors** (`jobs: 4`).
- [ ] JSON validation (`7/7`) and `core/` portability scan pass cleanly.
- [ ] Normal commit & push to `origin/main` verified matching local `HEAD` == remote `main` with clean working tree.

---

## 12. Risks & Mitigations

| Risk | Severity | Mitigation |
| :--- | :---: | :--- |
| **`uint64_t` / float precision loss in `m01` JSON** | High | Fixed 16-hex strings for all `uint64_t` and `std::bit_cast` IEEE-754 hex strings for simulation floats/doubles — zero edits to `m01`! |
| **Windows file-rename locking when overwriting existing primary** | Medium | Rotate `bak1→bak2`, `primary→bak1`, `tmp→primary`, rolling back `bak1→primary` if the final rename fails. |
| **Missing `fsync`/`FlushFileBuffers` in pure STL** | Low–Med | Document honestly; provide optional durability-flush callback hook for Stage 2/3 platform adapters. |
| **Save file bloat on full T20 event logs with trajectories** | Low | Default `include_trajectory_samples = false` for compact saves (`~150–400 KB`). |
| **Checkpoint corruption bypassing engine invariants** | High | Validate thoroughly inside `import_checkpoint` *before* mutating internal state (atomic replace on success only). |
| **Debug runtime of `12` existing + `2` new tests** | Low | Existing `balance_m04_t20_10k` takes ~12 min in Debug; new `m08` tests stay fast (`<2 s` Release, `<10 s` Debug). |

---

## 13. Recommended Implementation Sequence (When Approved)

1. Verify `main` == `origin/main` == `2a3fb49f0e73b7f1fa9a3617190726c687e485f4` and clean working tree.
2. Add minimal `export_*`/`import_*` checkpoint structs & methods to `m06_career_world`, `m05_auction_engine`, and `m04_match_sim` (zero change to gameplay/auction/rule logic).
3. Implement `core/m08_save_serializer/{CMakeLists.txt, include/cl/save/save_types.hpp, include/cl/save/save_serializer.hpp, src/save_codec.cpp, src/save_storage.cpp}`.
4. Register `m08_save_serializer` in `CMakeLists.txt` and add `unit_m08_save_serializer` and `invariant_m08_save_resume_determinism`.
5. Run complete Debug + Release builds (`jobs: 4`), verify **0 warnings / 0 errors**, **`14/14` CTests passed**, Debug/Release parity, `core/` portability scan, and `7/7` JSON validation.
6. Write `docs/21_SPRINT_1_7_COMPLETION_REPORT.md`, commit (including `docs/20_SPRINT_1_7_PLAN.md`), push normally to `origin/main`, verify local/remote SHA match, confirm clean tree, and **STOP before Sprint 1.8**.

---

## 14. Explicit Exclusions

- **NO** cloud saves, accounts, authentication, online sync, or multiplayer networking.
- **NO** UI save/load menus, CLI bridge, or HTML/CSS/JS frontend → **Sprint 1.8**.
- **NO** `m09_replay_diag` replay viewer/diagnostics bundle → separate subsequent sprint.
- **NO** Unreal Engine 5 integration, compression, or encryption.
- **NO** tournament progression/brackets (none exist in core yet).
- **NO** modifications to `m01_core_types`, `m02_rules_engine`, `m03_ball_physics`, `m07_ai_decision_core`, JSON schemas/sample data, `en_keys.json`, or root PDFs.

---

## 15. Definition of Done

1. `m08_save_serializer` builds as pure C++20 static library with strict portability & zero forbidden headers.
2. Minimal checkpoint additions in `m04`/`m05`/`m06` keep all 12 prior CTests green.
3. **`14/14` CTests pass** in both Debug and Release with **0 warnings / 0 errors**.
4. Deterministic continuation audit reports **`0` mismatches** across 50 T20s, 50 Super Overs, and 20 mid-auction resumes.
5. Atomic write + backup ring recovery + full untrusted-input matrix pass.
6. `docs/21_SPRINT_1_7_COMPLETION_REPORT.md` created; `docs/20_SPRINT_1_7_PLAN.md` + Sprint 1.7 code committed & pushed normally to `origin/main` with verified matching SHA and clean working tree.
7. **STOP after Sprint 1.7** — await explicit approval before Sprint 1.8.

---

## 16. Unresolved Decisions for User Approval

1. **Minimal `export_*`/`import_*` additions:** Confirm authorizing the non-breaking checkpoint/snapshot methods on `m06_career_world`, `m05_auction_engine`, and `m04_match_sim` (leaving `m01`, `m02`, `m03`, and `m07` completely untouched).
2. **Exact IEEE-754 hex bit encoding:** Confirm storing `uint64_t` values as 16-hex strings and critical deterministic floats/doubles as exact bit-pattern hex strings inside `m08` (so `m01/json.cpp` stays untouched with zero 1-ULP or 53-bit truncation risk).
3. **Trajectory sample default:** Confirm `include_trajectory_samples = false` by default for compact saves (`~150–400 KB`), with opt-in `true` for diagnostics.
4. **Optional `m08` OS-level fsync hook:** Confirm keeping pure C++20 `std::ofstream` (zero `<windows.h>`) in Phase 1 with an optional adapter flush hook documented for future Stage 2/3 platforms.
