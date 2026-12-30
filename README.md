# Cricket Legends — Phase 0 Project Preparation

> **Project Status:** **PHASE 0 COMPLETE — AWAITING USER APPROVAL**
> **Implementation Status:** **Not started.** Zero C++ / Unreal Engine / UI gameplay code exists yet.
> **Long-Term Target:** Windows PC & Android | Unreal Engine 5 + C++ (Decoupled Engine-Independent Core)
> **Immediate Constraint:** Optimized for low-RAM workflows (8 GB usable discipline) & Intel Iris Xe integrated GPU.

---

## Companion Strategic Documents (Preserved Unmodified)

Both foundational PDFs reside in the parent workspace folder and must **never** be overwritten:
1. `../Cricket_Legends_Complete_Game_Concept_and_Enhancement_Blueprint.pdf` — Edition 2.0 (20 pages, December 2026)
2. `../Cricket_Legends_Development_Strategy.pdf` — Independent Senior Consultant Review (14 pages, December 2026)

## Phase 0 Documentation Index

| File | Purpose |
| :--- | :--- |
| [docs/01_ENVIRONMENT_AUDIT.md](docs/01_ENVIRONMENT_AUDIT.md) | Real PC hardware, RAM/GPU/storage findings, missing compilers & safe low-RAM workflow |
| [docs/02_APPROVED_REQUIREMENTS.md](docs/02_APPROVED_REQUIREMENTS.md) | Approved requirements extracted & traced to both PDF documents |
| [docs/03_PROTOTYPE_1_SCOPE_AND_RULES.md](docs/03_PROTOTYPE_1_SCOPE_AND_RULES.md) | Locked Prototype 1 scope (Auction + Squad + 2D Match + Super Over + Stats) |
| [docs/04_ARCHITECTURE_AND_MODULES.md](docs/04_ARCHITECTURE_AND_MODULES.md) | Modular engine-independent C++ architecture (`M1`–`M12`) & UE5/Android boundaries |
| [docs/05_DATA_MODELS_AND_INTERFACES.md](docs/05_DATA_MODELS_AND_INTERFACES.md) | Complete entity data models, state machines, module contracts & JSON schema refs |
| [docs/06_TESTING_AND_VERIFICATION_PLAN.md](docs/06_TESTING_AND_VERIFICATION_PLAN.md) | Unit, invariant, determinism, 10,000-match balance & playtest plan *(not yet executed)* |
| [docs/07_PHASE_0_COMPLETION_REPORT.md](docs/07_PHASE_0_COMPLETION_REPORT.md) | Executive Phase 0 summary, tool-install approval requests & next-step gate |

## Folder Structure

- `core/` — Reserved pure C++20 modules (`m01`–`m09`) with **zero Unreal Engine dependencies** *(empty until Phase 1)*.
- `adapters/` — Reserved thin integration layers (`cli_test_harness`, `proto_2d_ui`, `ue5_bridge`, `ui_audio_input`, `online_transport`) *(empty until Phase 1+)*.
- `data/schemas/` — JSON Schema definitions for Players, Teams, and Rulesets.
- `data/sample/` — Original fictional starter teams, 24 sample fictional players, and Prototype 1 ruleset preset.
- `data/localization/` — Localization-ready English string key catalog (`en_keys.json`).
- `tests/` — Reserved automated test suites (`unit`, `invariants`, `determinism`, `balance_sim`) *(no tests implemented or executed yet)*.
- `assets/` — Reserved future `2d/`, `3d/`, and `audio/` assets.
- `saves/` — Runtime local saves directory (excluded from Git).

## Strict Rules Active

- Do **not** begin full game development before Phase 0 sign-off.
- Do **not** install compilers, CMake, Unreal Engine 5, or Android SDK without explicit user permission.
- Do **not** overwrite existing blueprint/strategy PDFs.
- Keep Layers A & B pure C++ (future Windows, Android & UE5 compatibility).
- Never claim tests passed unless actually executed.
