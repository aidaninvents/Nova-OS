Full logo: 
<img width="2048" height="768" alt="Nova OS Futuristic Blue Logo" src="https://github.com/user-attachments/assets/0bd70e3a-745b-4bca-ad0b-4a071ff3e35d" />

Single Letter logo: 
<img width="1254" height="1254" alt="Cosmic N Emblem with Orbital Star" src="https://github.com/user-attachments/assets/f890685e-840d-4da1-a78a-f8a4f663de25" />

# Nova OS (`1.x` & Pre-`1.x` Archive)

**Nova OS `1.x`** (as of **December 24, 2026**) is a 100% bare-metal **64-bit (`x86_64`) & 32-bit (`x86`)** operating system series (Zero Linux) built with custom BIOS/UEFI bootloaders, freestanding NASM/C kernels, BearSSL TLS 1.2 networking, Intel AC'97 hardware audio, and native `.NOSP` applications.

> Looking for **Nova OS 2.00 (`28000` RTM)** or **2.00 Betas**? See the **`2x`** and **`beta-2x`** branches. This **`BETA-and-1x` (`1x`)** branch covers **`1.03.5000.2` LTS**, **`1.00`–`1.03.5000.1`**, and **Pre-`1.x` Betas** while preserving 100% of each release's original architecture and UI.

## What's New
- **New Final .3 & .2 Updates (Dec 18, 2026 — Same 1.x Kernel)**:
  - **.3 Updates**: 1.00.0000.3, 1.01.0000.3, and 1.02.0000.3 (keeps the original kernel, upgrades the updater, Chrome ES2023 & YouTube TV, and extends EEOL to **Feb 18, 2027**).
  - **.2 Updates**: 1.02.1000.2, 1.02.2000.2, 1.02.3000.2, 1.02.4000.2, 1.02.5000.2, and 1.03.4000.2 (same kernel + upgraded Chrome/YouTube + updater; App Shop stays active until EEOL ends).
 (`1.x` • December 18, 2026)
- **Authentic OG `.1` EOL Security Updates (`1.00.0000.1`, `1.01.0000.1`, `1.02.0000.1`–`1.02.5000.1`)**:
  - Patched directly from each release's **original (`OG`) `NovaOS-Installer.iso`** (`tools/patch_og_isos.py` + `tools/og_ext.asm`), preserving 100% of each OG version's real desktop, `nova>` Terminal, icons, apps, and XP-style installer (never changed to 2.00 UI).
  - Adds the live Notifications Center/Bell/Toast (`notify`), CMOS 7-day EOL monitor, Updater UI (`update`), End-of-Support App Shop closing/console revive (`open "appshop.nosp" - revive`), and **`NovaServer.exe` Keep-Alive** (`connect` / `novaserver` in `nova>` Terminal and **`[S] NovaServer`** in the Update modal).
- **Pre-EOL `.2` Prep Releases (`1.00.0000.2`, `1.01.0000.2`, `1.02.0000.2`)**:
  - Extends Regular EOL to **Jan 31, 2027** for legacy `1.00`, `1.01`, and `1.02.0000` installations while keeping their original `1.x` architecture.
- **NovaOS `1.03.5000.2` LTS Bugfix Release**:
  - Freezes `1.03.5000.1` and releases `1.03.5000.2` LTS (bilinear alpha fix + quote-aware HTML parser + upgraded bare-metal `Chrome.NOSP` with QuickJS ES2023, DejaVu TrueType, PNG/JPEG/GIF/SVG, CSS3 Gradients, and full `1.00`+ OTA server support).
- **Nova Aero (Glossy Transparent Glass) & Time/Date Settings (`1.03.5000.x`)**:
  - Toggle **Nova Aero: ON (Glossy Glass)** in **Settings → Personalization** and configure `12h/24h` time, UTC offsets, and RTC adjustments in **Settings → Time & Date** (`C:\SYSTEM\STATE.INI`).
- **1-Week Regular EOL Alert & EEOL Final Security Update & Shutdown Policy**:
  - Built-in CMOS RTC calendar check (`state_days_to_eol`) and `notifications.json` alert users **within 7 days** before Regular End of Life with **`Update Now?`**.
  - When **EEOL** expires, all official servers & internet access are shut off (only **Update** stays active to upgrade to a newer version), unless bridged to your own self-hosted **`NovaServer.exe`**.

---

## Build From Source (`1.x` & OG Patcher)

Requires Ubuntu / WSL with `nasm`, `gcc`, `ld`, `xorriso`, `mtools`, and `python3`:

```bash
# Build authentic OG-ISO .1 EOL & .2 Prep ISOs directly from OG release assets (keeps 100% OG UI):
python3 tools/patch_og_isos.py --targets 1.00.0000.1 1.00.0000.2 1.01.0000.1 1.01.0000.2 1.02.0000.1 1.02.3000.1 1.03.5000

# Build 1.03.5000.2 LTS & full .NOSP catalog / updates.json / notifications.json:
cd novaos_scratch
bash tools/build_multi_kernels.sh
python3 tools/build_nosp27500_repo.py /tmp/nosp_repo_27500
```

---

## Version History (`Pre-1x` & `1x`)

**BETA PRE 1X:**
- Nova OS 1 Beta 1 Build `1267` through Beta 16 Build `5167`

**1X:**
- Nova OS `1.00.0000` Build `0000` → **`1.00.0000.1`** *(Final EOL)* & **`1.00.0000.2`** *(Prep)*
- Nova OS `1.01.0000` Build `0000` → **`1.01.0000.1`** *(Final EOL)* & **`1.01.0000.2`** *(Prep)*
- Nova OS `1.02.0000` .. `1.02.5000` LTS → **`1.02.0000.1`**–**`1.02.5000.1`** *(Final EOL + `NovaServer.exe` Keep-Alive)* & **`1.02.0000.2`** *(Prep)*
- Nova OS `1.03.0000` Build `0000` .. Nova OS `1.03.5000` LTS Build `5000`
- **Nova OS `1.03.5000.1` LTS** *(Frozen Dec 2026 Security LTS — classic `1.03` UI + Nova Aero)*
- **Nova OS `1.03.5000.2` LTS** *(Dec 6, 2026 Bugfix LTS — upgrades `1.03.5000.1` + bare-metal Chrome ES2023/TTF/SVG + bilinear alpha fix)*

---

## Support Lifecycle (End of Life — `2026-12-15`)

> Nova OS displays a support warning notification (`Update Now?`) automatically when a version reaches **1 week (<= 7 days)** before its **Regular End of Life** date. When EOL ends, a final `.1` security update is released (preserving original `1.x` architecture) and App Shop closes (revive via Console: `open "appshop.nosp" - revive`).

> **Lifecycle Policy:** **EOL** = **End of Life** (**1 month** for regular builds, **1 year** for LTS builds). **EEOL** = **Extended End of Life** (always **1 month** ahead of EOL). At the end of **EEOL**, **1 final security update** is released and official servers/internet shut off (use `NovaServer.exe` on supported `1.00.0000`–`1.02.5000.1` builds to stay connected).

<!-- EOL-STATUS-DATE -->*Support status auto-updated daily (`2026-12-24` UTC): ![Supported](https://img.shields.io/badge/EOL-Supported-16a34a) Supported &nbsp;|&nbsp; ![End of Support](https://img.shields.io/badge/EOL-End%20of%20Support-dc2626) End of Support &nbsp;|&nbsp; ![EEOL Active](https://img.shields.io/badge/EEOL-Active-0284c7) EEOL Active &nbsp;|&nbsp; ![EEOL Ended](https://img.shields.io/badge/EEOL-Ended-dc2626) EEOL Ended*

![Nova OS 1x Release Cycle](assets/novaos-release-cycle-1x.svg)

[See every version individually (all .1+ updates)](assets/novaos-release-cycle-all.svg)

| Version | Name | Codename | Release Date | End of Life (EOL) | EOL Status | Extended End of Life (EEOL) | EEOL Status |
| --- | --- | --- | --- | --- | --- | --- | --- |
| 0.1.1267 | Nova OS Beta 1 | Stardust | Sep 26, 2026 | Oct 26, 2026 | ![End of Support](https://img.shields.io/badge/EOL-End%20of%20Support-dc2626) (Ended) | Nov 26, 2026 | ![EEOL Ended](https://img.shields.io/badge/EEOL-Ended-dc2626) |
| 0.1.9739 | Nova OS Beta 2 | Orion | Oct 1, 2026 | Nov 1, 2026 | ![End of Support](https://img.shields.io/badge/EOL-End%20of%20Support-dc2626) (Ended) | Dec 1, 2026 | ![EEOL Ended](https://img.shields.io/badge/EEOL-Ended-dc2626) |
| 0.2.1254 | Nova OS Beta 3 | Nebula | Oct 3, 2026 | Nov 3, 2026 | ![End of Support](https://img.shields.io/badge/EOL-End%20of%20Support-dc2626) (Ended) | Dec 3, 2026 | ![EEOL Ended](https://img.shields.io/badge/EEOL-Ended-dc2626) |
| 0.2.9457 | Nova OS Beta 4 | Eclipse | Oct 5, 2026 | Nov 5, 2026 | ![End of Support](https://img.shields.io/badge/EOL-End%20of%20Support-dc2626) (Ended) | Dec 5, 2026 | ![EEOL Ended](https://img.shields.io/badge/EEOL-Ended-dc2626) |
| 0.3.1342 | Nova OS Beta 5 | Andromeda | Oct 7, 2026 | Nov 7, 2026 | ![End of Support](https://img.shields.io/badge/EOL-End%20of%20Support-dc2626) (Ended) | Dec 7, 2026 | ![EEOL Ended](https://img.shields.io/badge/EEOL-Ended-dc2626) |
| 0.3.9653 | Nova OS Beta 6 | Hyperion | Oct 9, 2026 | Nov 9, 2026 | ![End of Support](https://img.shields.io/badge/EOL-End%20of%20Support-dc2626) (Ended) | Dec 9, 2026 | ![EEOL Ended](https://img.shields.io/badge/EEOL-Ended-dc2626) |
| 0.4.1842 | Nova OS Beta 7 | Zenith | Oct 11, 2026 | Nov 11, 2026 | ![End of Support](https://img.shields.io/badge/EOL-End%20of%20Support-dc2626) (Ended) | Dec 11, 2026 | ![EEOL Ended](https://img.shields.io/badge/EEOL-Ended-dc2626) |
| 0.4.9274 | Nova OS Beta 8 | Pulsar | Oct 13, 2026 | Nov 13, 2026 | ![End of Support](https://img.shields.io/badge/EOL-End%20of%20Support-dc2626) (Ended) | Dec 13, 2026 | ![EEOL Ended](https://img.shields.io/badge/EEOL-Ended-dc2626) |
| 0.5.1568 | Nova OS Beta 9 | Singularity | Oct 16, 2026 | Nov 16, 2026 | ![End of Support](https://img.shields.io/badge/EOL-End%20of%20Support-dc2626) (Ended) | Dec 16, 2026 | ![EEOL Ended](https://img.shields.io/badge/EEOL-Ended-dc2626) |
| 0.5.9831 | Nova OS Beta 10 | Darkstar | Oct 19, 2026 | Nov 19, 2026 | ![End of Support](https://img.shields.io/badge/EOL-End%20of%20Support-dc2626) (Ended) | Dec 19, 2026 | ![EEOL Ended](https://img.shields.io/badge/EEOL-Ended-dc2626) |
| 0.6.1746 | Nova OS Beta 11 | Genesis | Oct 21, 2026 | Nov 21, 2026 | ![End of Support](https://img.shields.io/badge/EOL-End%20of%20Support-dc2626) (Ended) | Dec 21, 2026 | ![EEOL Ended](https://img.shields.io/badge/EEOL-Ended-dc2626) |
| 0.6.9612 | Nova OS Beta 12 | Astra | Oct 24, 2026 | Nov 24, 2026 | ![End of Support](https://img.shields.io/badge/EOL-End%20of%20Support-dc2626) (Ended) | Dec 24, 2026 | ![EEOL Active](https://img.shields.io/badge/EEOL-Active-0284c7) (0d left) |
| 0.7.1385 | Nova OS Beta 13 | Infinity | Oct 27, 2026 | Nov 27, 2026 | ![End of Support](https://img.shields.io/badge/EOL-End%20of%20Support-dc2626) (Ended) | Dec 27, 2026 | ![EEOL Active](https://img.shields.io/badge/EEOL-Active-0284c7) (3d left) |
| 0.7.9749 | Nova OS Beta 14 | Quasar | Oct 30, 2026 | Nov 30, 2026 | ![End of Support](https://img.shields.io/badge/EOL-End%20of%20Support-dc2626) (Ended) | Dec 30, 2026 | ![EEOL Active](https://img.shields.io/badge/EEOL-Active-0284c7) (6d left) |
| 0.8.5648 | Nova OS Beta 15 | Nebulon | Nov 7, 2026 | Dec 7, 2026 | ![End of Support](https://img.shields.io/badge/EOL-End%20of%20Support-dc2626) (Ended) | Jan 7, 2027 | ![EEOL Active](https://img.shields.io/badge/EEOL-Active-0284c7) (14d left) |
| 0.9.5167 | Nova OS Beta 16 | Vortex | Nov 7, 2026 | Dec 7, 2026 | ![End of Support](https://img.shields.io/badge/EOL-End%20of%20Support-dc2626) (Ended) | Jan 7, 2027 | ![EEOL Active](https://img.shields.io/badge/EEOL-Active-0284c7) (14d left) |
| 1.00.0000 | Nova OS 1.00.0000 | Supernova 1 | Nov 7, 2026 | Dec 7, 2026 | ![End of Support](https://img.shields.io/badge/EOL-End%20of%20Support-dc2626) (Ended) | Jan 7, 2027 | ![EEOL Active](https://img.shields.io/badge/EEOL-Active-0284c7) (14d left) |
| 1.00.0000.1 | Nova OS 1.00.0000.1 (Final .1) | Supernova 1.1 | Dec 7, 2026 | Jan 7, 2027 | ![Supported](https://img.shields.io/badge/EOL-Supported-16a34a) (14d left) | Feb 7, 2027 | ![EEOL Active](https://img.shields.io/badge/EEOL-Active-0284c7) (45d left) |
| 1.00.0000.2 | Nova OS 1.00.0000.2 (Prep) | Supernova 1.2 | Dec 6, 2026 | Jan 6, 2027 | ![Supported](https://img.shields.io/badge/EOL-Supported-16a34a) (13d left) | Feb 6, 2027 | ![EEOL Active](https://img.shields.io/badge/EEOL-Active-0284c7) (44d left) |
| 1.01.0000 | Nova OS 1.01.0000 | Supernova 2 | Nov 10, 2026 | Dec 10, 2026 | ![End of Support](https://img.shields.io/badge/EOL-End%20of%20Support-dc2626) (Ended) | Jan 10, 2027 | ![EEOL Active](https://img.shields.io/badge/EEOL-Active-0284c7) (17d left) |
| 1.01.0000.1 | Nova OS 1.01.0000.1 (Final .1) | Supernova 2.1 | Dec 10, 2026 | Jan 10, 2027 | ![Supported](https://img.shields.io/badge/EOL-Supported-16a34a) (17d left) | Feb 10, 2027 | ![EEOL Active](https://img.shields.io/badge/EEOL-Active-0284c7) (48d left) |
| 1.01.0000.2 | Nova OS 1.01.0000.2 (Prep) | Supernova 2.2 | Dec 6, 2026 | Jan 6, 2027 | ![Supported](https://img.shields.io/badge/EOL-Supported-16a34a) (13d left) | Feb 6, 2027 | ![EEOL Active](https://img.shields.io/badge/EEOL-Active-0284c7) (44d left) |
| 1.02.0000 | Nova OS 1.02.0000 | Supernova 3 | Nov 10, 2026 | Dec 10, 2026 | ![End of Support](https://img.shields.io/badge/EOL-End%20of%20Support-dc2626) (Ended) | Jan 10, 2027 | ![EEOL Active](https://img.shields.io/badge/EEOL-Active-0284c7) (17d left) |
| 1.02.0000.1 | Nova OS 1.02.0000.1 (Final .1) | Supernova 3.1 | Dec 10, 2026 | Jan 10, 2027 | ![Supported](https://img.shields.io/badge/EOL-Supported-16a34a) (17d left) | Feb 10, 2027 | ![EEOL Active](https://img.shields.io/badge/EEOL-Active-0284c7) (48d left) |
| 1.02.0000.2 | Nova OS 1.02.0000.2 (Prep) | Supernova 3.2 | Dec 13, 2026 | Jan 13, 2027 | ![Supported](https://img.shields.io/badge/EOL-Supported-16a34a) (20d left) | Feb 13, 2027 | ![EEOL Active](https://img.shields.io/badge/EEOL-Active-0284c7) (51d left) |
| 1.02.1000 | Nova OS 1.02.1000 | Supernova 4 | Nov 14, 2026 | Dec 14, 2026 | ![End of Support](https://img.shields.io/badge/EOL-End%20of%20Support-dc2626) (Ended) | Jan 14, 2027 | ![EEOL Active](https://img.shields.io/badge/EEOL-Active-0284c7) (21d left) |
| 1.02.1000.1 | Nova OS 1.02.1000.1 (Final .1) | Supernova 4.1 | Dec 14, 2026 | Jan 14, 2027 | ![Supported](https://img.shields.io/badge/EOL-Supported-16a34a) (21d left) | Feb 14, 2027 | ![EEOL Active](https://img.shields.io/badge/EEOL-Active-0284c7) (52d left) |
| 1.02.2000 | Nova OS 1.02.2000 | Supernova 5 | Nov 14, 2026 | Dec 14, 2026 | ![End of Support](https://img.shields.io/badge/EOL-End%20of%20Support-dc2626) (Ended) | Jan 14, 2027 | ![EEOL Active](https://img.shields.io/badge/EEOL-Active-0284c7) (21d left) |
| 1.02.2000.1 | Nova OS 1.02.2000.1 (Final .1) | Supernova 5.1 | Dec 14, 2026 | Jan 14, 2027 | ![Supported](https://img.shields.io/badge/EOL-Supported-16a34a) (21d left) | Feb 14, 2027 | ![EEOL Active](https://img.shields.io/badge/EEOL-Active-0284c7) (52d left) |
| 1.02.3000 | Nova OS 1.02.3000 | Supernova 6 | Nov 15, 2026 | Dec 15, 2026 | ![End of Support](https://img.shields.io/badge/EOL-End%20of%20Support-dc2626) (Ended) | Jan 15, 2027 | ![EEOL Active](https://img.shields.io/badge/EEOL-Active-0284c7) (22d left) |
| 1.02.3000.1 | Nova OS 1.02.3000.1 (Final .1) | Supernova 6.1 | Dec 15, 2026 | Jan 15, 2027 | ![Supported](https://img.shields.io/badge/EOL-Supported-16a34a) (22d left) | Feb 15, 2027 | ![EEOL Active](https://img.shields.io/badge/EEOL-Active-0284c7) (53d left) |
| 1.02.4000 | Nova OS 1.02.4000 | Supernova 7 | Nov 15, 2026 | Dec 15, 2026 | ![End of Support](https://img.shields.io/badge/EOL-End%20of%20Support-dc2626) (Ended) | Jan 15, 2027 | ![EEOL Active](https://img.shields.io/badge/EEOL-Active-0284c7) (22d left) |
| 1.02.4000.1 | Nova OS 1.02.4000.1 (Final .1) | Supernova 7.1 | Dec 15, 2026 | Jan 15, 2027 | ![Supported](https://img.shields.io/badge/EOL-Supported-16a34a) (22d left) | Feb 15, 2027 | ![EEOL Active](https://img.shields.io/badge/EEOL-Active-0284c7) (53d left) |
| 1.02.5000 | Nova OS 1.02.5000 LTS | Supernova 8 (LTS) | Nov 20, 2026 | Nov 20, 2027 | ![Supported](https://img.shields.io/badge/EOL-Supported-16a34a) (331d left) | Dec 20, 2027 | ![EEOL Active](https://img.shields.io/badge/EEOL-Active-0284c7) (361d left) |
| 1.02.5000.1 | Nova OS 1.02.5000.1 LTS | Supernova 8.1 (LTS) | Dec 13, 2026 | Dec 13, 2027 | ![Supported](https://img.shields.io/badge/EOL-Supported-16a34a) (354d left) | Jan 13, 2028 | ![EEOL Active](https://img.shields.io/badge/EEOL-Active-0284c7) (385d left) |
| 1.03.0000 | Nova OS 1.03.0000 | Hypernova 1 | Nov 20, 2026 | Dec 20, 2026 | ![End of Support](https://img.shields.io/badge/EOL-End%20of%20Support-dc2626) (Ended) | Jan 20, 2027 | ![EEOL Active](https://img.shields.io/badge/EEOL-Active-0284c7) (27d left) |
| 1.03.1000 | Nova OS 1.03.1000 | Hypernova 2 | Nov 21, 2026 | Dec 21, 2026 | ![End of Support](https://img.shields.io/badge/EOL-End%20of%20Support-dc2626) (Ended) | Jan 21, 2027 | ![EEOL Active](https://img.shields.io/badge/EEOL-Active-0284c7) (28d left) |
| 1.03.2000 | Nova OS 1.03.2000 | Hypernova 3 | Nov 21, 2026 | Dec 21, 2026 | ![End of Support](https://img.shields.io/badge/EOL-End%20of%20Support-dc2626) (Ended) | Jan 21, 2027 | ![EEOL Active](https://img.shields.io/badge/EEOL-Active-0284c7) (28d left) |
| 1.03.3000 | Nova OS 1.03.3000 | Hypernova 4 | Nov 21, 2026 | Dec 21, 2026 | ![End of Support](https://img.shields.io/badge/EOL-End%20of%20Support-dc2626) (Ended) | Jan 21, 2027 | ![EEOL Active](https://img.shields.io/badge/EEOL-Active-0284c7) (28d left) |
| 1.03.4000 | Nova OS 1.03.4000 | Hypernova 5 | Nov 21, 2026 | Dec 21, 2026 | ![End of Support](https://img.shields.io/badge/EOL-End%20of%20Support-dc2626) (Ended) | Jan 21, 2027 | ![EEOL Active](https://img.shields.io/badge/EEOL-Active-0284c7) (28d left) |
| 1.03.5000 | Nova OS 1.03.5000 LTS | Hypernova 6 (LTS) | Nov 21, 2026 | Nov 21, 2027 | ![Supported](https://img.shields.io/badge/EOL-Supported-16a34a) (332d left) | Dec 21, 2027 | ![EEOL Active](https://img.shields.io/badge/EEOL-Active-0284c7) (362d left) |
| 1.03.5000.1 | Nova OS 1.03.5000.1 LTS | Hypernova 6.1 (Frozen LTS) | Dec 5, 2026 | Dec 5, 2027 | ![Supported](https://img.shields.io/badge/EOL-Supported-16a34a) (346d left) | Jan 5, 2028 | ![EEOL Active](https://img.shields.io/badge/EEOL-Active-0284c7) (377d left) |
| **1.03.5000.2** | **Nova OS 1.03.5000.2 LTS** | **Hypernova 6.2 (Bugfix LTS)** | **Dec 6, 2026** | **Dec 6, 2027** | ![Supported](https://img.shields.io/badge/EOL-Supported-16a34a) (347d left) | **Jan 6, 2028** | ![EEOL Active](https://img.shields.io/badge/EEOL-Active-0284c7) (378d left) |
| **1.00.0000.3** | **Nova OS 1.00.0000.3** | **Supernova 1.3** | **Dec 18, 2026** | **Jan 18, 2027** | ![Supported](https://img.shields.io/badge/EOL-Supported-16a34a) (25d left) | **Feb 18, 2027** | ![EEOL Active](https://img.shields.io/badge/EEOL-Active-0284c7) (56d left) |
| **1.01.0000.3** | **Nova OS 1.01.0000.3** | **Supernova 2.3** | **Dec 18, 2026** | **Jan 18, 2027** | ![Supported](https://img.shields.io/badge/EOL-Supported-16a34a) (25d left) | **Feb 18, 2027** | ![EEOL Active](https://img.shields.io/badge/EEOL-Active-0284c7) (56d left) |
| **1.02.0000.3** | **Nova OS 1.02.0000.3** | **Supernova 3.3** | **Dec 18, 2026** | **Jan 18, 2027** | ![Supported](https://img.shields.io/badge/EOL-Supported-16a34a) (25d left) | **Feb 18, 2027** | ![EEOL Active](https://img.shields.io/badge/EEOL-Active-0284c7) (56d left) |
| **1.02.1000.2** | **Nova OS 1.02.1000.2** | **Supernova 4.2** | **Dec 18, 2026** | **Jan 18, 2027** | ![Supported](https://img.shields.io/badge/EOL-Supported-16a34a) (25d left) | **Feb 18, 2027** | ![EEOL Active](https://img.shields.io/badge/EEOL-Active-0284c7) (56d left) |
| **1.02.2000.2** | **Nova OS 1.02.2000.2** | **Supernova 5.2** | **Dec 18, 2026** | **Jan 18, 2027** | ![Supported](https://img.shields.io/badge/EOL-Supported-16a34a) (25d left) | **Feb 18, 2027** | ![EEOL Active](https://img.shields.io/badge/EEOL-Active-0284c7) (56d left) |
| **1.02.3000.2** | **Nova OS 1.02.3000.2** | **Supernova 6.2** | **Dec 18, 2026** | **Jan 18, 2027** | ![Supported](https://img.shields.io/badge/EOL-Supported-16a34a) (25d left) | **Feb 18, 2027** | ![EEOL Active](https://img.shields.io/badge/EEOL-Active-0284c7) (56d left) |
| **1.02.4000.2** | **Nova OS 1.02.4000.2** | **Supernova 7.2** | **Dec 18, 2026** | **Jan 18, 2027** | ![Supported](https://img.shields.io/badge/EOL-Supported-16a34a) (25d left) | **Feb 18, 2027** | ![EEOL Active](https://img.shields.io/badge/EEOL-Active-0284c7) (56d left) |
| **1.02.5000.2** | **Nova OS 1.02.5000.2** | **Supernova 8.2** | **Dec 18, 2026** | **Dec 18, 2027** | ![Supported](https://img.shields.io/badge/EOL-Supported-16a34a) (359d left) | **Jan 18, 2028** | ![EEOL Active](https://img.shields.io/badge/EEOL-Active-0284c7) (390d left) |
| **1.03.4000.2** | **Nova OS 1.03.4000.2** | **Hypernova 5.2** | **Dec 18, 2026** | **Jan 18, 2027** | ![Supported](https://img.shields.io/badge/EOL-Supported-16a34a) (25d left) | **Feb 18, 2027** | ![EEOL Active](https://img.shields.io/badge/EEOL-Active-0284c7) (56d left) |
| **1.03.0000.2** | **Nova OS 1.03.0000.2** | **Hypernova 1.2** | **Dec 18, 2026** | **Jan 18, 2027** | ![Supported](https://img.shields.io/badge/EOL-Supported-16a34a) (25d left) | **Feb 18, 2027** | ![EEOL Active](https://img.shields.io/badge/EEOL-Active-0284c7) (56d left) |
| **1.03.1000.2** | **Nova OS 1.03.1000.2** | **Hypernova 2.2** | **Dec 18, 2026** | **Jan 18, 2027** | ![Supported](https://img.shields.io/badge/EOL-Supported-16a34a) (25d left) | **Feb 18, 2027** | ![EEOL Active](https://img.shields.io/badge/EEOL-Active-0284c7) (56d left) |
| **1.03.2000.2** | **Nova OS 1.03.2000.2** | **Hypernova 3.2** | **Dec 18, 2026** | **Jan 18, 2027** | ![Supported](https://img.shields.io/badge/EOL-Supported-16a34a) (25d left) | **Feb 18, 2027** | ![EEOL Active](https://img.shields.io/badge/EEOL-Active-0284c7) (56d left) |
| **1.03.3000.2** | **Nova OS 1.03.3000.2** | **Hypernova 4.2** | **Dec 18, 2026** | **Jan 18, 2027** | ![Supported](https://img.shields.io/badge/EOL-Supported-16a34a) (25d left) | **Feb 18, 2027** | ![EEOL Active](https://img.shields.io/badge/EEOL-Active-0284c7) (56d left) |

---

## Tutorials

### 1. Keep EEOL `1.x` Alive with `NovaServer.exe`
> **Supported Versions (Right Now):** `1.00.0000`, `1.00.0000.1`, `1.00.0000.2`, `1.01.0000`, `1.01.0000.1`, `1.01.0000.2`, `1.02.0000`, `1.02.0000.1`, `1.02.0000.2`, `1.02.1000`–`1.02.5000`, and `1.02.1000.1`–`1.02.5000.1`.

1. Download **`NovaServer.exe`** (and `NovaServer_EEOL_Tutorial.mp4`) from [NovaOS_2.00_28000_Release](https://github.com/aidaninvents/Nova-OS/releases/tag/NovaOS_2.00_28000_Release).
2. Run it on Windows with any genuine Nova OS `.iso` (Volume ID `NOVA*`):
   ```powershell
   .\NovaServer.exe "C:\path\to\NovaOS-2.00-28000-x64-EN.iso" 8099
   ```
3. Inside your OG `1.0x` Nova OS VM/PC:
   - Open `nova>` Terminal and type `connect` (or `novaserver`), **OR**
   - Type `update` / click **Update Now** and press **`S`** (**`[S] NovaServer`**).

### 2. Revive App Shop & Check EOL Status (`1.x`)
- Check your build's EOL status in Terminal: `eol` (or `eol -status`).
- Re-enable App Shop after a `1.x` build reaches EOL:
  ```text
  open "appshop.nosp" - revive
  ```

### 3. Booting `1.x` in VirtualBox or QEMU
- Attach any `1.x` ISO (`NovaOS-1.02.3000.1.iso` / `NovaOS-1.03.5000.2-x64.iso`), set Network Adapter 1 to **NAT**, and boot.
- Press `Enter` through the 5-step XP-style Setup Wizard (type `1` for `/dev/sda` and `YES` to write dual BIOS + UEFI), eject the ISO, and boot from disk.
