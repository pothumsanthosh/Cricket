# 12 — Global Realism, Immersion & Player Experience Requirements

**Status:** **PERMANENT, HIGH-PRIORITY MASTER REQUIREMENT** (Applies to every future sprint & module `M1`–`M12`)
**Date Adopted:** 31 December 2026
**Scope Protection:** This document **does NOT expand Sprint 1.2** (completed at `b3aab76`), does **NOT** modify existing Phase 0 documents, PDFs, JSON schemas, or C++ modules, and does **NOT** authorize starting Sprint 1.3 or Unreal Engine 5 implementation without explicit approval.

---

## 1. Master Standard & Guiding Principle

> **North Star:** *Cricket Legends must make players feel like they are participating in a real, high-quality cricket match — not simply clicking buttons to hit and bowl a ball.*

Realism and player experience are **cross-cutting quality standards**, not a late polish pass. Even the smallest **2D Prototype 1** build must demonstrate:
1. **Convincing cricket behaviour** (credible scoring rates, dismissal splits, pitch effects, fatigue/composure, legal MCC 2026 rules, honest AI exits).
2. **Responsive, intuitive controls** (zero sluggish feedback, immediate cause-and-effect).
3. **Enjoyable, broadcast-inspired presentation** (clean pitch radar, legible tension cues, crisp *Why-It-Happened* breakdowns, meaningful audio/text feedback).

### Compatibility With Current Hardware & Architecture
- **Current Machine Reality (`docs/01`):** `i5-1340P (12C/16T)`, `15.65 GB RAM` (`2/2` slots used), **`Intel Iris Xe` integrated GPU**, `192.61 GB` free NVMe SSD.
- **Architectural Guarantee (`docs/04`):** All simulation realism (`M1`–`M9`) runs in **pure, engine-independent C++20** with zero Unreal headers — so realism built in Sprints 1.3–1.8 transfers **100% directly** into future Unreal Engine 5 **Windows PC & Android** builds (`M10`–`M11`) once dedicated GPU/32 GB hardware (or cloud build workstation) is available.
- **Licensing & Safety Reminder:** National anthems, real stadium names/architectures, broadcaster catchphrases/voices, real player likenesses, and official *DLS* tables/branding **require separate permissions** (`docs/02 REQ-STR-04`). Ship original, legally safe compositions, fictional venues, and custom open-math *Resource Target Rules* unless licensed.

---

## 2. The 7-Question Player Experience Evaluation Gate

Every feature proposed or accepted in **Sprints 1.3+ and Stages 2–5** must pass this gate during review:

| # | Gate Question | Pass Signal | Anti-Pattern to Reject |
| :---: | :--- | :--- | :--- |
| **1** | **Is it enjoyable?** | Creates tension, satisfaction, or memorable stories worth replaying. | Tedious chores, slow menu grinding, filler animations. |
| **2** | **Does it feel realistic?** | Outcomes match believable cricket logic & player intuition. | Arcade six-fests, tailender double-tons, illogical AI chases. |
| **3** | **Is it responsive?** | Immediate visual/audio response to every input across frame rates. | Sluggish fielding throws, laggy input queues, dropped taps. |
| **4** | **Is it intuitive?** | Clear within seconds without reading a manual or squinting at text. | Dense spreadsheet walls, hidden rules, colour-only cues. |
| **5** | **Does it create meaningful decisions?** | Choices (field, line, intent, retention, bid) visibly change odds. | Fake sliders that don't affect outcomes; one dominant exploit. |
| **6** | **Does it improve immersion?** | Reinforces match atmosphere, rivalry, pressure, or world memory. | Uncanny faces, robotic crowd loops, jarring repetitive lines. |
| **7** | **Does it work reliably?** | Deterministic, crash-safe, well within target RAM/FPS/battery budget. | Mid-innings crashes, corrupt saves, thermal throttling, unfair lag. |

---

## 3. Master Requirements Organised by Tier (Essential / Advanced / Future)

Legend — **Tier:** `ESS` = Essential (Proto 1 / MVG / Early Core) | `ADV` = Advanced (Stage 2–4 / v1.0–v1.5) | `FUT` = Future Enhancement (v2.0+ / Funded Scale).

### 3.1 Realistic Cricket Simulation (`M2`, `M3`, `M4`, `M7`)

| ID | Requirement | Tier | Target Phase | Modules | Dependencies | Acceptance Criteria / Test Method |
| :--- | :--- | :---: | :---: | :---: | :--- | :--- |
| **RL-SIM-01** | **Authentic MCC 2026 Rules & Match State:** Legal deliveries, extras (wide/NB/free-hit/bye/leg-bye), strike rotation, powerplays, bowler caps, Super Over ties, NRR all-out denominator, Size 1/2/3 ball flags. | `ESS` | Sprint 1.5–1.6 | `M2`, `M4` | `M1` | **100% pass** on exhaustive rule unit tests & Super Over tie loops. |
| **RL-SIM-02** | **Believable Outcome Physics (2D → 3D):** Swing (conventional & reverse >140 kph), seam deviation, Magnus drift/dip, spin turn, variable bounce, 4-zone pitch wear & grass/hardness/moisture. | `ESS` (2D Lite) / `ADV` (3D) | Sprint 1.5 → Stage 2 | `M3`, `M4` | `M1`, `M2` | 10,000-match T20 Monte Carlo stays inside realistic avg score (`155–182`), pitch deltas & dismissal splits; `0` ball-tunneling at 120–240 Hz fixed-timestep in Stage 2. |
| **RL-SIM-03** | **Fatigue, Confidence, Form & Pressure:** Settling-in curve (`CL-06`), match fatigue/workload, form streaks, clutch/pressure modifiers in chases & death overs. | `ESS` (Lite) / `ADV` (Full) | Sprint 1.6 → M4 | `M4`, `M6`, `M7` | `M1`, `M3` | Unit tests verify comfort grows with balls faced; fatigued bowlers show measurable accuracy/speed dip. |
| **RL-SIM-04** | **Transparent Outcomes & Setup Psychology:** *Why-It-Happened* breakdown (`CL-03`), batter setup/deception cue (`CL-05`), *Why They Stopped* AI auction log (`CL-09`). | `ESS` | Sprint 1.4–1.6 | `M4`, `M5`, `M7` | `M1`, `M3` | ≥80% playtesters accurately explain why they lost a wicket & why AI passed a bid; zero hidden dice-roll complaints. |
| **RL-SIM-05** | **Adaptive Strategic AI (No Input Reading):** Utility-based tactical bowling/batting, smart field traps, simplified 6-zone Matchup Memory (`CL-01`), 5 explainable auction bidder personas. | `ESS` (Auction/Basic) / `ADV` (Memory) | Sprint 1.4 → M4 | `M7` | `M1`–`M6` (read-only) | Zero-peeking unit test passes; AI changes plans across repeated scoring zones without reading live player inputs. |
| **RL-SIM-06** | **Batting Footwork, Balance & Timing:** 3-layer batting (Intent × Direction/Footwork × Timing) with auto-assist option for casual/mobile and manual crease control for experts. | `ESS` (Intent) / `ADV` (3D) | Sprint 1.6 → Stage 2 | `M3`, `M4`, `M11` | `M3`, `M10` | Input buffer + latency offset slider (`E8`); 30 fps Android & 144 fps PC yield identical legal contact windows. |
| **RL-SIM-07** | **Bowling Run-Ups, Actions & Follow-Through:** Distinct pace/medium/off-spin/wrist-spin rhythm actions, seam/wrist orientation selection, realistic release points & follow-through. | `ADV` | Stage 2–3 | `M10`, `M11` | Dedicated GPU/32 GB | Testers voluntarily replay bowling spells ("one more over"); release height matches trajectory origin. |
| **RL-SIM-08** | **Fielding, Diving Catches, Keeping & Appeals:** Attribute-driven reflex/dive/arm throws, relay boundary throws, backing up, keeper standing up/back, stumpings, run-outs & appeals. | `ADV` | Stage 2–3 | `M3`, `M4`, `M10` | `M3`, `M10` | Zero frozen/wrong-end throws across 100 scripted edge cases; catch probability smoothly tracks reflex & distance. |
| **RL-SIM-09** | **Weather & Environmental Effects:** Wind vector, cloud/humidity swing bias, night dew (spin grip loss + skidding), altitude carry, rain delays via custom open-math *Resource Target Rule*. | `ADV` | Stage 3–4 (v1.2) | `M2`, `M3`, `M10` | `M2`, `M3` | Unit tests verify dew lowers spin turn & rain adjusts targets cleanly (zero DLS trademark use). |
| **RL-SIM-10** | **Umpiring, True-Path DRS & Ball Tracking:** Optional human-like umpire error, limited reviews, hawk-path tracking rendering the *actual simulated path* with visible "umpire's call" band (`CL-17`). | `ADV` | v1.1 (Post-v1.0) | `M2`, `M4`, `M10` | Stage 2 3D core | 100% trajectory match between simulated ball path and DRS visual ribbon; zero fabricated deviations. |
| **RL-SIM-11** | **Full 5-Day Test & Dynamic Multi-Day Wear:** Session pacing, declarations, follow-on, Day-5 cracks/rough footmarks, MCC 2026 final-over completion rule. | `FUT` | v1.2–v1.5 | `M2`, `M3`, `M4`, `M7` | Stable T20 core | 1,000-match headless Test sim produces believable Day 1–5 scoring & 4th-innings spin curves. |

### 3.2 Advanced Graphics, Effects & Broadcast Visuals (`M10`, `M11`)

| ID | Requirement | Tier | Target Phase | Modules | Dependencies | Acceptance Criteria / Test Method |
| :--- | :--- | :---: | :---: | :---: | :--- | :--- |
| **RL-GFX-01** | **Clean 2D Broadcast Telemetry (Prototype 1/MVG):** Crisp pitch radar, ball trajectory dot, pitch-wear shading, wagon trails, fielder dots, live scoreboard & readable typography. | `ESS` | Sprint 1.8 | `proto_2d_ui` | `M4`, `M5`, `M6` | Readable at 1280×720 & 6" phone aspect; ≥85% tester clarity without verbal explanation. |
| **RL-GFX-02** | **Stylised-Realist Players, Modular Kits & Expressions:** Well-proportioned athletic silhouettes, licence-safe modular heads/bodies/kits, kit dirt/sweat states, basic emotive celebration/dismay cues. | `ADV` | Stage 2–4 | `M10`, `assets/3d` | GPU/32 GB + Art packs | Avoids uncanny "plastic" scanned look; consistent frame budget across Low–Ultra LOD tiers. |
| **RL-GFX-03** | **Dynamic Lighting, Shadows & Floodlights:** Time-of-day presets (Day / Dusk / Night), soft floodlight shafts on PC High/Ultra; baked/pre-computed lighting on Android & Low tier. | `ADV` | Stage 2–3 | `M10`, `M11` | Hero stadium | Stable 60 fps mid-range PC / 30 fps 6 GB Android without thermal throttling at 20 min. |
| **RL-GFX-04** | **Pitch Surface, Dust, Grass & Ball-Impact VFX:** Progressive 4-zone wear decal blending, puff of dust on spin/bounce, flying grass divots, wet sheen under dew/rain, subtle ball-seam trail, **broken stumps & flying bails physics**. | `ADV` | Stage 2–4 | `M10` | `M3` wear events | Particles scaled by graphics preset (`Low` disables excess dust/trails; gameplay readability unchanged). |
| **RL-GFX-05** | **Weather Visuals (Rain, Clouds, Fog, Wind):** Cloud cover shifting swing light, rain streaks/puddles/covers, wind flags/ribbons matching actual `M3` wind vector. | `ADV` | Stage 3–4 | `M10` | `RL-SIM-09` | Visual wind direction always equals simulated wind vector. |
| **RL-GFX-06** | **Replay Cameras, Slow-Mo & Broadcast Package:** Skippable wicket/boundary replays, custom camera angles (Broadcast, Behind-Batter, Behind-Bowler, Pro-Cam), wagon wheels, pitch maps & Hawk-path overlays. | `ADV` | Stage 3–v1.1 | `M9`, `M10`, `M11` | `M9` replay log | Every wicket replay is skippable in 1 tap; replays derive strictly from deterministic `M9` logs. |
| **RL-GFX-07** | **High-End Photo-Real Expressions & Auto-Highlight Video Export (`CL-22`):** Facial blendshape micro-expressions & automated MP4 clip compiler. | `FUT` | v2.0+ (Funded) | `M10`+ | Team / Tools eng | Explicitly held out of solo scope; native OS screen recording serves players meanwhile. |

### 3.3 Immersive Stadium Atmosphere & Audio (`M10`, `M11`, `assets/audio`)

| ID | Requirement | Tier | Target Phase | Modules | Dependencies | Acceptance Criteria / Test Method |
| :--- | :--- | :---: | :---: | :---: | :--- | :--- |
| **RL-AUD-01** | **Tactile Match Audio Cues:** Sweet-spot willow crack vs. thin edge vs. pad thud, stump/bail clatter, subtle keeper chatter, auction gavel/paddle tension cues (`E9` priority bus + ducking). | `ESS` (Lite) / `ADV` (3D) | Sprint 1.8 → Stage 2 | `proto_2d_ui` / `M11` | `M4`, `M5` | Separate SFX / Ambience / Commentary / UI sliders; zero audio clipping or Android crackle under simultaneous events. |
| **RL-AUD-02** | **Dynamic Reactive Crowds & Stadium Chants:** Match-state-driven crowd tension (close chases, derby heat `CL-23`, hat-trick balls, boundaries, wickets) using original licence-safe chants. | `ADV` | Stage 3–4 | `M10`, `M11` | Hero stadium | Loudness & cheer intensity correlate smoothly with required-rate pressure & rivalry heat; auto-ducks during speech. |
| **RL-AUD-03** | **Umpire Announcements, Intros & Celebrations:** Original fictional pre-match walkouts, team intros, toss presentation, skippable wicket/milestone celebrations & trophy ceremonies. | `ADV` | Stage 3–v1.0 | `M10`, `M11` | `M4`, `M6` | Every intro/celebration is **instantly skippable** (never traps players in unskippable cutscenes). |
| **RL-AUD-04** | **Commentary & Regional Audio Packs:** Launch with sharp contextual **text ticker + SFX**. Add consented English modular voice pack post-revenue; regional packs (Hindi/Tamil/Telugu/etc.) in v2.0+. | `ESS` (Text) / `ADV` (EN) / `FUT` (Reg.) | Sprint 1.8 → v1.2 → v2.0 | `M1`, `M11` | `E6` loc keys | Zero unauthorized voice cloning or trademarked broadcaster catchphrases; offline fallback always active. |
| **RL-AUD-05** | **Distinct Stadiums & Original Anthems:** 1 polished hero stadium first, then 5–8 biome variants (coastal, arid spin bowl, lush seam oval, high-altitude bowl). Original fictional tournament anthems (no unlicensed national recordings). | `ADV` / `FUT` | Stage 2–4+ | `assets/3d`, `M10` | Hero stadium gate | Each venue visibly reflects its `home_pitch_profile` & `home_boundary_m`. |

### 3.4 Modern Gaming Features (Evaluated for Real Value — Zero Trend-Chasing)

| Trend / Feature | Value Verdict | Tier | Rationale & Phase |
| :--- | :---: | :---: | :--- |
| **Analytics: Wagon Wheels, Pitch Maps, Auction ROI (`CL-10`)** | ✅ **High Value** | `ESS` / `ADV` | Directly reinforces *"Cricket intelligence wins"* & *"decisions last"* (Sprint 1.6–1.8 → Stage 3). |
| **Career Progression, Records, Legacy Book (`CL-11`) & Achievements** | ✅ **High Value** | `ADV` | Gives multi-season play emotional permanence (M4/v1.0). |
| **Customisation & Accessibility (Left-hand, Colour-blind, Scale, Subtitles)** | ✅ **Essential** | `ESS` / `ADV` | Expands audience & store compliance; colour-safe markers from Proto 1 UI onward. |
| **Offline-First Fair Pricing + Zero P2W / Zero Ads / Zero Wagering** | ✅ **Essential** | `ESS` | Exploits #1 complaint against mobile rivals (*RC24/WCC3/Dream Cricket*) & complies with India 2026 rules. |
| **Social Rivalry: Share Codes (`CL-19`) → Async Leagues (`CL-20`)** | ✅ **High Value** | `ADV` / `FUT` | Delivers genuine social fun before heavy dedicated live server costs (v1.1–v1.5). |
| **Live Multiplayer Auctions, Ranked Short-Format & Anti-Cheat** | ⏳ **Deferred** | `FUT` | Exciting long-term hook, but requires dedicated server ops, separate PC/Android pools, collusion detection & revenue (v2.0+). |
| **Card-Pack Gacha / Paid Stat Boosts / Energy Timers** | ❌ **REJECTED** | — | Directly violates Design Pillar 5 (*Respect the player*); widely resented in sports gaming. |
| **Live LLM / Generative AI Inside Match Engine** | ❌ **REJECTED** | — | Adds cloud cost, latency, offline breakage & factual errors; keep deterministic game AI inside `core/`. |
| **Auto-MP4 Highlight Compiler (`CL-22`)** | ❌ **HOLD** | — | High codec/OOM cost on Android; players already have native OS screen recording. |

### 3.5 Technical Scalability, Graphics Presets & Performance Requirements

| Graphics Tier | Target Hardware | Lighting & Shadows | Crowd & VFX | Texture / Res Scale | Frame-Rate Target |
| :--- | :--- | :--- | :--- | :--- | :--- |
| **Low** | Entry Android (4–6 GB RAM) / Integrated GPU PC (e.g., Iris Xe) | Baked lighting, simple blob/low cascade shadows | Minimal static/pooled crowd cards, essential ball/stump VFX only | ASTC/ETC2 compressed, 720p–scale 0.75× | **30 fps locked** (Android) / **45–60 fps** (iGPU PC) |
| **Medium** | Mid-range Android (6–8 GB) / Older GTX PC | Baked + single directional shadow, fixed TOD presets | Reduced animated crowd density, moderate dust/rain | Medium textures, 1080p–scale 0.85× | **30–45 fps** (Android) / **60 fps** (PC) |
| **High** | Flagship Android (8–12 GB) / Mid-range RTX PC | Dynamic TOD, soft floodlight shafts, crisp shadows | Full instanced crowd reactions, rain/dew/pitch decals | Full textures, native 1080p–1440p + optional FSR/DLSS | **60 fps** (PC / Flagship) |
| **Ultra** | Enthusiast Windows PC (RTX 40/50+, 32 GB RAM) | High-res dynamic lighting/reflections, volumetric shafts | Maximum crowd variance, rich grass/dust/bail physics | 1440p–4K, native/DLSS/FSR Quality | **60–120 fps** (PC) |

**Mandatory Engineering Rules (Across All Tiers):**
- **Gameplay parity invariant:** Lowering graphics to `Low` must **never** alter ball physics, timing windows, pitch wear logic, or AI difficulty (enforced by decoupled `M1`–`M9` + fixed-timestep `M3`).
- **Thermal & Memory Guard (`E7`):** Monitor frame time & Android thermal state; gracefully step crowd/shadow detail down before OS OOM kills or throttling occur.
- **Fast Loading & Saves:** Target **≤20 s** match load on 6 GB Android phones; **per-ball atomic resume autosave (`E3`)**.
- **Anti-Repetition Check:** Rotate idle stances, camera cuts, crowd chants, celebration pools, and text-commentary templates using weighted non-repeating pickers.

---

## 4. Technically Expensive Features & Optimised Alternatives

| Expensive Feature | Why Expensive / Risky | Optimised Realistic Alternative (Same Player Feel) |
| :--- | :--- | :--- |
| **Uncanny Photoreal Scanned Faces** | Needs expensive 3D scans, artists & licensing; often looks "plastic". | **Stylised realism:** crisp athletic proportions, strong lighting, modular heads/hair/beards & great animation blending. |
| **Full Skeletal Crowd (30k–80k Fans)** | Destroys GPU/CPU on Android & integrated GPUs. | **Instanced / VAT (Vertex Animation Texture) crowd tiers** + pooled billboard distant rings reacting via shader state. |
| **Lumen + Nanite on Android Phones** | Heavy GPU cost, overheating & battery drain. | **Pre-computed / baked lighting** + fixed Day/Dusk/Night presets + clean LODs + ASTC/ETC2 compression. |
| **650+ Motion-Captured Batting Shots** | Huge mocap studio & cleanup cost; prone to clunky blends. | **30–40 ultra-responsive, seamlessly blended core shots** driven by shot-angle & timing physics. |
| **10+ Bespoke Stadiums at Launch** | Months of environment art before gameplay is proven. | **1 hero stadium polished to perfection first**, then modular stand/roof/sky/pitch biome swaps. |
| **Multi-Language Studio Commentary** | Expensive talent/studios + hundreds of MB downloads. | **Sharp contextual text ticker + rich SFX** at launch → modular DLC voice packs post-revenue. |
| **Real-Time Live 3D Multiplayer Day 1** | Servers, anti-cheat, lag compensation, ops cost & legal risk. | Offline-first → share codes → **Async Franchise Leagues** → authoritative live auctions & short ranked matches later. |
| **In-Engine MP4 Highlight Encoder** | Cross-platform codec licensing & Android OOM spikes. | Built-in instant **in-game deterministic replay viewer** + rely on OS native screen recording. |

---

## 5. Verification Matrix Across Development Phases

| Development Phase | Realism & UX Verification Method |
| :--- | :--- |
| **Phase 1 (Sprints 1.3–1.8 — Pure C++ + 2D UI)** | Automated rule/auction invariant suites; zero-peeking AI test; 10,000-match T20 balance run (pitch profiles & dismissal splits); deterministic replay hash; **10–15 fan playtest** checking fun, clarity, responsiveness & AI trust. |
| **Stage 2 (UE5 3D Match Slice — Post-Hardware)** | Fixed-timestep 120–240 Hz zero-tunneling test; input latency offset check; *"One Great Over"* blind replay test; 60 fps PC profile & visual read-clarity review. |
| **Stage 3 (Early Access + Android Beta)** | Real 6 GB Android 20-minute thermal/OOM soak test; Low/Med/High/Ultra visual-parity audit; accessibility checklist; Google Play **12-tester / 14-day** closed test; crash-free **≥99.5%**. |
| **Stage 4–5 (v1.0 & Multiplayer)** | Dedicated authoritative server hidden-ball-lock & lag simulation tests; separate PC/Android ranked pool check; save migration across versions; final rights/audio/IP audit. |

---

## 6. Impact on Current Sprint Status

- **Sprint 1.2 (`m06_career_world` Lite):** **UNCHANGED & COMPLETE** (`b3aab768d3232f8f74aeaddd69a3d5a7256a182f`).
- **Next Approved Step:** **Sprint 1.3 (`m05_auction_engine`)** — first module governed directly by this master requirement (e.g., believable purse economics, transparent auction history, crisp error localization keys, zero unfair peeking, and deterministic repeatability).
- **Nothing implemented ahead of approval.**
