# 08 — Phase 1 Implementation Plan (Incremental & Test-Gated)

**Phase 1 Goal:** Build and verify the **engine-independent C++20 core** prioritized around the **Auction System, Team Management, Basic 2D Match & Super Over**, paired with a lightweight local HTML/CSS/JavaScript 2D interface (`Choice 1`).

> **Scope Discipline:** Full game / Unreal Engine 5 / Android packaging / online multiplayer are **explicitly NOT started in Phase 1**. Every Phase 1 module compiles strictly with **MSVC C++20 + CMake + Ninja** (zero UE5 headers, zero extra heavy dependencies).

---

## 1. Selected Toolchain & Decisions

- **Compiler & Build:** **Option A** — `MSVC Build Tools 2022` (minimal `VCTools` C++ CLI workload, NO full Visual Studio IDE) + `CMake` + `Ninja`.
- **UI Adapter:** **Choice 1** — Headless C++20 CLI engine emitting structured JSON + lightweight local HTML/CSS/JS 2D interface opened in Edge/Chrome (zero GUI C++ bloat; minimal RAM).
- **Version Control:** Local Git repo initialized at `CricketLegends/` (`main` branch, Phase 0 baseline committed at `91a707a`).
- **Low-RAM Discipline:** Target Ninja jobs capped at `-j 4` by default inside `CMakePresets.json` so RAM stays comfortable alongside VS Code and browser.

---

## 2. Incremental Sprint Order (Test-Gated — Never Skip Ahead)

| Increment | Modules Touched | Scope Delivered | Mandatory Verification Before Next Step |
| :---: | :--- | :--- | :--- |
| **1.0** | Toolchain + `CMakeLists.txt` | Install minimal MSVC Build Tools + CMake + Ninja; verify C++20 compile & CTest smoke executable. | `cl`, `cmake`, `ninja` pass; smoke test compiles & exits `0`. |
| **1.1** | `m01_core_types` | Stable IDs, enums, `SeededRng`, player/team/ruleset structs, minimal dependency-free JSON loader/writer. | Unit tests: RNG determinism, schema load of all `data/sample/*.json`, zero invalid IDs. |
| **1.2** | `m06_career_world` (Lite) | Team creation/customization, squad & Playing XI validator (min 1 WK, min 5 bowlers, max 4 overseas XI). | Unit tests: reject illegal XIs, accept valid XIs, custom franchise creation. |
| **1.3** | `m05_auction_engine` | Retention/release slabs, increment ladder, `MaxSafeBid` hard safeguard, RTM card check, accelerated unsold round, chronological auction history. | **Unit + Invariant fuzz (1,000 auctions):** never negative purse, never overseas cap breach, never stuck below min squad. |
| **1.4** | `m07_ai_decision_core` (Auction) | 5 explainable AI bidder personas (*Planner, Star Hunter, Value Analyst, Youth Builder, Rival*) using **read-only public snapshots** + *"Why They Stopped"* log (`CL-09`). | **Zero-peeking test** + verify every AI pass/exit emits a non-empty reason code. |
| **1.5** | `m02_rules_engine` + `m03_ball_physics` (2D Lite) | MCC 2026 rules flags, extras (wide/NB/free-hit/bye/leg-bye), dismissals, strike rotation, powerplays, **Super Over rules**, calibrated pitch-zone geometric ball model + `WhyItHappened` struct (`CL-03`). | Exhaustive rule unit tests (all extras, free hit, wicket swap, NRR all-out denominator, Super Over ties). |
| **1.6** | `m04_match_sim` + `m09_replay_diag` | Full T20 / 5-over / 2-over / **Super Over** state machine, captain commands (`CL-04`), scorecard & stats, Value Delivered ROI (`CL-10`), seeded replay hash verification (`E1`). | **Determinism hash test** + **10,000-match T20 balance run** (<15 s on i5-1340P) + 1,000 Super Overs. |
| **1.7** | `m08_save_serializer` | Atomic write-then-rename autosaves (post-lot & per-ball `E3`), 3-slot backup ring, versioned schema header (`SaveSchemaVersion = 1`), corrupt-file fallback. | Simulated crash/corrupt-primary test recovers seamlessly from backup slot. |
| **1.8** | `cli_test_harness` + `proto_2d_ui` | Headless JSON CLI/local bridge (using Node.js already installed) + clean HTML/CSS/JS **2D Auction Room, Team Manager, Pitch Radar Match & Super Over UI** + localization keys (`en_keys.json`). | End-to-end manual walkthrough + 10–15 cricket fan playtest gate. |

---

## 3. Dependency Policy (Zero Bloat)

- **Standard C++20 STL only** inside `core/` (no Boost, no heavy frameworks).
- **Minimal JSON parser:** Write a tiny clean audited header or vendor single-header `nlohmann/json` only if approved — keeping builds sub-second and zero network package-manager drift.
- **No Unreal Engine / Android SDK / Python installs** during Phase 1.

---

## 4. Future UE5 + Android Guardrails Enforced From Day 1

- Compile with `/W4 /permissive-` on MSVC so code remains strictly standard C++20 (portable to Clang on Android ARM64 later).
- Zero `#include <windows.h>` inside `core/`.
- Fixed-width integers (`int32_t`, `int64_t`, `uint64_t`) everywhere — never `long`.
- Every public API returns structured result/error enums + localization keys, never `std::cout` prints or modal UI calls inside `core/`.
