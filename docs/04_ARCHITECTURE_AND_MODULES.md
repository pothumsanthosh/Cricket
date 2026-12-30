# 04 — Modular Engine-Independent C++ Architecture

**Design Standard:** Clean layered architecture using **C++20 standard library only** inside `core/`. Zero `#include` of Unreal Engine (`Engine.h`, `UObject`, `AActor`, `FString`), Windows (`windows.h`), or Android (`jni.h`) headers is permitted anywhere inside Layers A or B.

---

## 1. Three-Layer Unidirectional Dependency Graph

```text
+-------------------------------------------------------------------------+
|  LAYER C — ADAPTERS / PRESENTATION SHELLS (Swappable, Platform-Bound)   |
|  [cli_test_harness]  [proto_2d_ui]  [ue5_bridge M10]  [ui_audio M11]    |
|  [online_transport M12 — Deferred P4/P5]                                |
+------------------------------------+------------------------------------+
                                     |  (Calls public commands; reads immutable snapshots)
                                     v
+-------------------------------------------------------------------------+
|  LAYER B — PURE C++20 DOMAIN ENGINES (Zero UE5 / Zero OS APIs)          |
|  [M4 MatchSimEngine]   [M5 AuctionEngine]   [M6 CareerWorld]            |
|  [M7 AIDecisionCore]   [M8 SaveSerializer]  [M9 ReplayDiag]             |
+------------------------------------+------------------------------------+
                                     |
                                     v
+-------------------------------------------------------------------------+
|  LAYER A — FOUNDATION KERNEL (Minimal Change, Versioned Contracts)      |
|  [M1 CoreTypes & DataSchema]  [M2 RulesEngine]  [M3 BallPhysicsKernel]  |
+-------------------------------------------------------------------------+
```

**Hard Architectural Rules:**
1. **Downward-only imports:** A lower layer never includes headers from a higher layer.
2. **No circular module dependencies:** If `M5` and `M7` need shared structs, those structs live in `M1 CoreTypes`.
3. **Read-only AI boundary:** `M7 (AIDecisionCore)` accepts `const AuctionPublicSnapshot&` or `const MatchPublicSnapshot&` only — **never** a mutable engine reference or private human data struct.
4. **String-keyed UI:** Core modules emit structured event codes & localization keys (e.g., `EVT_WICKET_BOWLED`, `AI_STOP_ROLE_FILLED`), never hardcoded formatted English sentences coupled to widgets.
5. **Fixed-width portable types:** Use `int32_t`, `uint64_t`, `double`/`float`, `std::string` (UTF-8), and `std::filesystem` wrappers inside `M8` only — guaranteeing identical 64-bit behavior on Windows PC (`x64`), Android (`ARM64`), and Linux servers (`x64`/`ARM64`).

---

## 2. Module Responsibilities Matrix (`M1`–`M12`)

| Module | Folder | Layer | Active In | Core Responsibility |
| :--- | :--- | :---: | :---: | :--- |
| **M1 CoreTypes** | `core/m01_core_types` | A | Proto 1 | Stable IDs (`PlayerId`, `TeamId`, `MatchId`), enums, `SeededRng` (e.g., deterministic PCG/SplitMix64), rating/pitch structs, JSON load/validation interfaces, localization key constants. |
| **M2 RulesEngine** | `core/m02_rules_engine` | A | Proto 1 | MCC 2026 ruleset interpreter, legal delivery tracking, extras (wide/NB/bye/leg-bye/free-hit), dismissal validation, powerplay checks, tie detection, **Super Over rules**, NRR calculation, custom rain-rule math (later). |
| **M3 BallPhysicsKernel** | `core/m03_ball_physics` | A | Proto 1 (2D Lite) → Stage 2 (Full 3D) | Fixed-timestep (`120–240 Hz` capable) trajectory & contact solver interface. In Proto 1 uses calibrated **probabilistic-geometric ball/pitch/timing model** outputting consistent pitch zone, ball coordinates, swing/turn & Why-Card telemetry. Swaps seamlessly to full 3D aerodynamics later without changing `M4`. |
| **M4 MatchSimEngine** | `core/m04_match_sim` | B | Proto 1 | Match state machine (Toss → Innings 1 → Break → Innings 2 → Super Over loop → Completed), batter/bowler rotation, fatigue/settling-in curve (`CL-06`), ball-by-ball resolution, captain command intake (`CL-04`), scorecard & stats aggregator, `WhyItHappened` event emitter (`CL-03`). |
| **M5 AuctionEngine** | `core/m05_auction_engine` | B | Proto 1 | Auction state machine (Retention/Release → Pool/Sets → Live Lot Bid/Pass/RTM → Hammer → Accelerated Unsold → Validation), purse accounting, increment ladder, **Max Safe Bid hard safeguard**, chronological auction history & post-lot analytics. |
| **M6 CareerWorld** | `core/m06_career_world` | B | Proto 1 (Lite) → MVG/v1.0 | Team creation/management, Playing XI validator, fixture/standings shell, season archive, **Value Delivered ROI (`CL-10`)**, Legacy Book (`CL-11`, later), ageing/form progression (MVG+). |
| **M7 AIDecisionCore** | `core/m07_ai_decision_core` | B | Proto 1 | **5 Auction Bidder Personas** (*Planner, Star Hunter, Value Analyst, Youth Builder, Rival*) generating deterministic valuation + *"Why They Stopped"* explanation (`CL-09`); match tactical AI (bowler selection, field presets, batter intent); Matchup Memory hook (`CL-01`, v1.0+). |
| **M8 SaveSerializer** | `core/m08_save_serializer` | B | Proto 1 | Versioned JSON serialization (`SaveSchemaVersion = 1`), atomic write-then-rename pattern, 3-slot backup ring, checksum guard, **per-ball & post-lot autosave (`E3`)**, forward schema migration hooks (`E10`). |
| **M9 ReplayDiag** | `core/m09_replay_diag` | B | Proto 1 | Records initial `Seed + RulesetHash + CommandLog` (`E1`), replays matches identically to verify determinism, writes local diagnostic crash/bug bundle (`E4`, no PII). |
| **M10 UE5 Bridge** | `adapters/ue5_bridge` | C | Stage 2 (3D) | Thin Unreal Engine 5 C++ plugin wrapping `core/` static library: translates `BallOutcomeEvent` & `MatchSnapshot` into UE5 actor animations, camera triggers, ball spline, VFX & pitch decals. Zero cricket rules in Blueprints. |
| **M11 UI / Audio / Input** | `adapters/ui_audio_input` | C | Stage 2–3 | Platform-specific CommonUI layouts (PC mouse/controller vs. Android touch/left-hand), MetaSounds priority bus (`E9`), latency offset slider (`E8`), thermal scaler (`E7`). |
| **M12 OnlineTransport** | `adapters/online_transport` | C | P4–P5 (Later) | Future lobby, auth, async league sync & authoritative dedicated auction/match server wrapper reusing `M4`/`M5` directly on the server. |

---

## 3. Unreal Engine 5 Integration Strategy (Future Stage 2)

- **Build Packaging:** In Phase 1, `core/` compiles via **CMake** into a standalone static library (`cricket_legends_core.lib`) consumed by `cli_test_harness` and `proto_2d_ui`.
- **Stage 2 Drop-In:** Inside Unreal Engine 5, place `core/` as a **Third-Party / Engine-Independent Module** (`Plugins/CricketCore/`) wrapped by `M10 (ue5_bridge)`. Because `core/` carries zero UE5 headers, it compiles cleanly on **both Win64 and Android ARM64 targets** using UnrealBuildTool (UBT).
- **Thread Safety:** Run `M4`/`M5`/`M7` simulation ticks cleanly as deterministic pure-state transitions on a worker task or game-thread step, delivering immutable snapshot structs to the UI/render layer — zero race conditions with UE5's render thread!

---

## 4. Android & Cross-Platform Compatibility Checklist

- No `#include <windows.h>`, Win32 paths, or backslash-hardcoded strings inside `core/`.
- Always use UTF-8 paths and forward slashes `/` inside JSON manifests and save metadata.
- Avoid `long` (varies 32-bit vs 64-bit across LLP64 Windows vs LP64 Android); strictly use `<cstdint>` (`int32_t`, `int64_t`, `uint64_t`).
- Keep total Prototype 1 runtime memory under **<150 MB** (core + JSON + logs) so future Android mid-range phones (4–6 GB RAM) have massive headroom.
- Avoid heavy runtime heap allocations inside the inner ball/physics loop (pre-allocated event buffers for mobile GC/cache friendliness).
