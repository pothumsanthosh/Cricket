# 01 — Computer & Development Environment Audit

**Audit Date:** 30 December 2026
**Method:** Live PowerShell system inspection (OS, CIM hardware inventory, storage volumes, PATH CLI lookup, common install directories).
**Software Installed During Audit:** **None** (strict read-only inspection).

---

## 1. Hardware Inventory (Measured)

| Component | Measured Specification | Assessment for Cricket Legends |
| :--- | :--- | :--- |
| **Operating System** | Microsoft Windows 11 Home Single Language, 64-bit (`10.0.26300`) | Fully compatible with modern C++, UE5 & Android toolchains. |
| **CPU** | **13th Gen Intel® Core™ i5-1340P** — **12 Cores / 16 Logical Threads** (1.90 GHz base) | **Strong** for compiling modular C++20 quickly & running 10k-match simulations. |
| **Installed RAM** | **15.65 GB usable** (2 × 8 GB Micron DDR4-3200; Slot 1 + Slot 2 occupied) | **Important finding:** Machine actually has **16 GB physical RAM**, not 8 GB! |
| **Free RAM (at audit)** | **4.84 GB free** (~10.8 GB used by OS & background processes) | Explains why the system behaves tightly; keep low-RAM **8 GB discipline** active! |
| **RAM Expansion Note** | 2/2 slots used; SMBIOS reports `MaxCapacity_GB: 16` | **Verify exact HP laptop model spec** before ever purchasing 2 × 16 GB RAM modules (SMBIOS caps can be conservative). |
| **GPU** | **Intel® Iris® Xe Graphics** (integrated GPU; shared system memory; driver `31.0.101.5186`) | **Major constraint:** **No dedicated RTX/RX GPU with 8 GB+ VRAM.** Will struggle severely with UE5 Lumen/Nanite/heavy 3D editors. |
| **Storage (Disk 0)** | **WD PC SN740 NVMe SSD** — 476.94 GB total (**Healthy**) | Fast NVMe SSD — ideal for compilation and asset caching. |
| **Free Space (`C:`)** | **192.61 GB free** / 282.97 GB used | Comfortable for C++ CLI + repo (~2–10 GB). Tight if installing UE5 + Visual Studio + Android SDK (~110–150 GB combined). |

> **Critical Hardware Insight:** Your CPU (12 cores / 16 threads) and NVMe SSD are **more than strong enough** for Phase 1 pure C++ development and fast local iteration. Your real bottleneck for future **Stage 2 Unreal Engine 5 3D** is the **integrated Intel Iris Xe GPU** (and shared 16 GB RAM pool with only ~4.8 GB free under normal load) — **not** your CPU. This strongly validates keeping Phase 1 strictly **engine-independent C++ + lightweight 2D UI**.

---

## 2. Installed Development Tools Status

| Tool / SDK | Status | Measured Version / Path | Role in Cricket Legends |
| :--- | :--- | :--- | :--- |
| **Git** | ✅ Installed | `git version 2.55.0.windows.5` (`C:\Program Files\Git\cmd\git.exe`) | Version control (ready immediately). |
| **VS Code** | ✅ Installed | `1.151.1 x64` (`...\Programs\Microsoft VS Code\bin\code.cmd`) | Lightweight editor (<500 MB RAM). |
| **Node.js / npm** | ✅ Installed | `v26.7.0` (`C:\Program Files\nodejs\node.exe`) | Optional JSON validation / local 2D test UI tooling. |
| **Java (OpenJDK)** | ✅ Installed | `17.0.20.1 LTS` (`C:\Program Files\Microsoft\jdk-17.0.20.101-hotspot`) | Useful later for Android Gradle builds. |
| **Edge / Chrome** | ✅ Installed | Standard `Program Files` paths | Local 2D UI preview & PDF rendering. |
| **.NET** | ⚠️ Runtime only | `dotnet.exe` present, **no .NET SDK installed** | Not required for C++ / UE5 core. |
| **Python** | ❌ Missing | WindowsApps alias only (`No installed Python found`) | Not required for C++ core. |
| **C++ Compiler (`cl`, `g++`, `clang++`)** | ❌ **Missing** | None found in PATH or standard folders | **REQUIRED before Phase 1 C++ implementation.** |
| **Build System (`cmake`, `ninja`, `msbuild`)** | ❌ **Missing** | None found | **REQUIRED before Phase 1 C++ build.** |
| **Visual Studio / `vswhere`** | ❌ Missing | Not installed | Only *MSVC Build Tools* needed for Phase 1 (saves ~20 GB). |
| **Unreal Engine 5 / Epic Games** | ❌ Missing | `C:\Program Files\Epic Games` absent | **Do NOT install until Stage 2** (saves 60–100+ GB SSD). |
| **Android Studio / SDK / NDK / `adb`** | ❌ Missing | Not installed | **Do NOT install until Stage 3** (saves 15–25 GB SSD). |

---

## 3. Recommended Minimal Tooling Approval (For Phase 1 Only — Do NOT Install Yet)

To start Phase 1 **while staying light on disk and respecting the 8 GB usable RAM budget**, choose **one** of these two minimal C++ setups when approving Phase 1:

- **Option A (Recommended for Future UE5 Compatibility):**
  - *Visual Studio 2022/2026 Build Tools* (**Desktop development with C++** CLI workload only — no heavy IDE GUI), **CMake**, and **Ninja**.
  - Matches UE5’s official Windows compiler toolchain (`MSVC`) later. Approx. disk: **6–10 GB**.
- **Option B (Ultra-Light Alternative):**
  - *MSYS2 / MinGW-w64 (`g++`)* or *LLVM (`clang++`)* + **CMake** + **Ninja**.
  - Smaller (~1–2 GB disk) and ultra-fast for pure C++20 CLI/tests; later swap compiler cleanly to MSVC when linking inside UE5.

> **Do NOT install Unreal Engine 5, Android Studio, or full Visual Studio GUI during Phase 1.** Wait until Prototype 1 and MVG are validated.

---

## 4. Low-RAM (8 GB Working Budget) Optimization Protocol

Even with 15.65 GB physical RAM, only **~4.84 GB** was free during inspection. To keep builds fast, cool, and crash-free:
1. Build with **single-purpose CLI tools** (`cmake --build`) + VS Code rather than launching heavy IDE GUIs.
2. Cap Ninja parallel compile jobs safely when multitasking (e.g., `-j 4` or `-j 6` instead of saturating all 16 threads and spiking RAM).
3. Close unnecessary browser tabs and emulator processes during compile/test sessions.
4. Run **one** AI coding agent at a time during Phase 1.
5. Keep all core tests headless CLI executables (target RAM footprint: **<150 MB**).
