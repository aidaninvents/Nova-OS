Full logo: 
<img width="2048" height="768" alt="Nova OS Futuristic Blue Logo" src="https://github.com/user-attachments/assets/0bd70e3a-745b-4bca-ad0b-4a071ff3e35d" />

Single Letter logo: 
<img width="1254" height="1254" alt="Cosmic N Emblem with Orbital Star" src="https://github.com/user-attachments/assets/f890685e-840d-4da1-a78a-f8a4f663de25" />

# Nova OS

**Nova OS** (as of **December 7, 2026**) is a 100% bare-metal **64-bit (`x86_64`) & 32-bit (`x86`)** operating system project (Zero Linux) built with custom Multiboot2/UEFI bootloaders, freestanding C + NASM kernels (`novaos.elf` / `novaos32.elf`), BearSSL TLS 1.2 networking, genuine FAT32 LFN filesystem, Intel AC'97 hardware audio, and native `.NOSP` PIE ELF64/ELF32 applications.

## What's New (December 2026 • Beta 7.2 Build 27600.2 — 64-bit & 32-bit)
- **Build `27600.2` — Simplified Settings, PC Feedback Server, `novaos://system-requirements`, Streaming Downloads, GitHub & 11-Font Chrome**:
  - **Simplified `Settings → Update` + `Settings → Advanced`**:
    - `Update` tab features **`Check for Updates`** as the primary action, live **`Last checked`** timestamp, persistent **`Auto-check on Startup`** toggle (`C:\SYSTEM\STATE.INI` + boot update scan), **`Keep Same OS (.1/.2)`** ON by default across reboots, an inline next-version requirements summary box, and a top-right **`Check PC Requirements`** button launching Chrome to **`novaos://system-requirements`**.
    - **`novaos://system-requirements`** fetches live `next_version`, `min_ram`, `min_cpu`, and `tpm_required` (`None Required`) from `updates.json` (auto-updating with every release) and compares them against real detected hardware specs (`PASS`/`WARN`).
    - `Advanced` tab hosts Beta/Channel/Offline Patch controls plus **`Revert to Older Versions`**, prompting `"Are you sure you want to revert?"` with an optional feedback field (empty OK) that POSTs `User message: <text>` to the PC feedback server (`tools/nova_feedback_server.py` on port `8096`) before showing all still-supported older builds (`1.00.0000.1+`, OG ISOs, Betas, excluding EOL releases).
  - **Streaming Downloads (`C:\Downloads\`), GitHub & 11 TrueType Font Families (`Chrome.NOSP`)**:
    - Implemented cluster-streaming FAT32 file writes (`FatWriteStream`) and `net_http_download_to_vfs` so **any downloadable file** (Archive.org ISOs/archives, GitHub release assets/source ZIPs, `.NOSP`, `.ZIP`, `.EXE`, `.IMG`, `.PDF`) downloads directly into **`C:\Downloads\`** without running out of RAM, in both Live Chromium CDP (`NWDL` + `/dl_stream`) and bare-metal TLS modes.
    - Added native **`github.com`** repo & release asset browsing (`My GitHub` bookmark) and Archive.org `/metadata/<id>` `"files"` download listings.
    - Bundled **11 TrueType font families** (38 TTF faces covering `Arial`/`Helvetica`, `Times New Roman`, `Georgia`/`Cambria`, `Courier New`, `Consolas`, `Segoe UI`/`Calibri`, `Roboto`/`Inter`, `DejaVu Sans/Serif/Mono`, and `Impact`) with CSS `font-family` matching in LiteHTML (`nova_container.cpp`) and `document.fonts.ready` synchronization in Live Chromium Relay.
- **Build `27600.1` — `archive.org` JavaScript Fix, Shadow DOM Relay & Full Version Catalog**:
  - **Fixes `archive.org` "JavaScript is required" error**: Bare-metal `Nova Chrome` strips `<noscript>`/`<template>` warnings when `JS: ON`, adds Web API/ES2023 module shims (`fetch`, `URL`, `customElements`, `MutationObserver`, `localStorage`, `Headers`), and natively queries Internet Archive JSON/Wayback APIs over BearSSL TLS when `<app-root>` SPA shells load. Live Chromium Relay (`Web: Live`) now traverses WebComponent `shadowRoot` trees recursively so all `archive.org` links and textboxes are interactive.
  - **All `.1` / `.2` / OG Versions in `Settings → Update`**: Expanded **"Select version that you would like to install"** to all **34** server builds (`1.00.0000`, `1.00.0000.1`, `1.00.0000.2`, `1.01.0000`, `1.01.0000.1`, `1.01.0000.2`, `1.02.0000..1.02.5000` & `.1`, `1.03.0000..1.03.5000`, `1.03.5000.1`, `1.03.5000.2`, `27000..27600.1`). Base/OG releases install their **authentic original binaries** (`KERNEL.BIN` + `NOVAFS.BIN` from official OG ISOs via ELF64 trampoline), while `.1` and `.2` versions install updated `.1`/`.2` kernels and `Chrome.NOSP`.
- **Dual 64-bit (`x64`) & 32-bit (`x86`) Bare-Metal Editions**:
  - Dedicated 64-bit (`x86_64` `ELF64`) and 32-bit (`i686` `ELF32` protected mode) kernels, unified Stage2 `ELF32`/`ELF64` disk loader (`boot/stage2_elf.c`), and full native PIE `ELF32`/`ELF64` `.NOSP` app suite (including `Chrome.NOSP` with LiteHTML + QuickJS ES2023 + BearSSL on both architectures).
- **Lock Screen on Boot, Aero Classic vs. Aero Blur & Personalization (`Settings → Personalization`)**:
  - Build `27600` **boots straight into the Lock Screen** (with clock/date, quick unlock / PIN prompt, `Ctrl+L` lock shortcut, and toggleable `Lock on Boot` in Personalization).
  - Switch between **Flat Off**, **Aero Classic** (glossy gradient), and **Aero Blur** (live zero-division 2×2 downsampled frosted blur tuned for VirtualBox & QEMU TCG / UTM SE).
  - 7 Theme Presets, 7 accent color swatches, 6 wallpapers (`Scenic`, `Aurora`, `Midnight`, `Sunset`, `Graphite`, `Emerald`), and clickable taskbar Clock Calendar / Quick-Status Flyout + Window Snap Zones + `Ctrl+Tab` Aero Switcher.
- **Server Version Selector (`1.00+` → `27600`) & Zero Early Lockouts (`Settings → Update`)**:
  - Choose **"Select version that you would like to install"** directly from the live update server (`1.00.0000` through `27600`, max installable build `27600` for `1.0`). Versions automatically hide on or after their EOL date (e.g. `1.00` remains available through Dec 6, 2026 and receives `.1` / disappears on Dec 7, 2026). No builds are locked out prior to their actual EOL date.
  - Enroll or **Cancel Beta Testing** / **Keep Current OS (.1/.2)** in **Settings → Update**.
- **Partition Selection Setup, Existing OS Upgrade Detection & In-Explorer `.ISO` Browser (`setup.nosp`)**:
  - Booting any Build `27600` ISO (or launching `setup.nosp` from inside a mounted `.iso` in File Explorer `M:`) scans existing partitions (`1.03.x`, `27500`, `27600`, etc.) and prompts **"Upgrade (Keep Files, Apps & Settings)"** vs. **"Fresh Install"**, with MBR 1-partition / 2-partition split, format, and target partition selection.
- **QEMU TCG / UTM SE Responsiveness & Google.com / YouTube Fixes**:
  - Fixed `O(N^2)` heap walk freeze (`pmm_heap.c` Next-Fit roving cursor `g_rover`), ELF `.tbss` TLS fault (`nosp_pe_loader.c` `IA32_FS_BASE` / 32-bit `%gs` GDT descriptor), `CPUID` `FXSR` check in `entry32.asm`, `cpu_hlt()` yields in `net.c`, and instant non-blocking YouTube Home (eliminating 930 KB / 16-TLS-handshake freeze on Chrome startup).
- **Upgraded Bare-Metal `Chrome.NOSP` (Live Page Elements, Images, Loading Bar, Typable Textboxes & ES2023)**:
  - **Live Page Elements, Images & Animated Loading Bar**: Decodes PNG, JPEG, GIF, BMP, TGA, SVG & `data:` URI images (`stb_image` + `NanoSVG`), loads live HTML5/CSS3 pages, and displays a live animated top **loading progress bar** (`20% -> 72% -> 100%`) across every page navigation.
  - **Interactive Typable Page Textboxes**: Click and type directly inside live `<input>` and `<textarea>` webpage fields (e.g. Google/Wikipedia search boxes and forms) in both Live HTML5 (`Interactive Page Textbox Bar`) and `View: DOM` Elements mode, with cursor blink, Backspace, and `Enter` / `Submit Query` form submission.
  - **QuickJS 0.8.0 (ES2023)** replaces Duktape natively inside bare-metal `Chrome.NOSP` (`3.79 MB` PIE ELF64/ELF32, Zero Linux): `let`/`const`, arrow functions, classes, template literals, `Promise`/microtasks, BigInt (`LibBF`), RegExp, plus `document.getElementById`, `querySelector`, `document.write`, `alert`, `console.log`, `onclick`, and external `<script src>`.
  - **Smooth Anti-Aliased TrueType Typography (`stb_truetype.h` + Embedded `DejaVuSans.ttf` / `Bold`)**: 1024-glyph LRU atlas cache with crisp UTF-8 bullets, italic oblique shear, bold weights, and proportional kerning.
  - **Full Image & Vector Stack + Modern CSS3 Surfaces**: `stb_image.h` (`PNG`, `JPEG`, `GIF`, `BMP`, `TGA`), **NanoSVG** (`SVG` + `data:` URIs) with kernel bilinear alpha preservation, anti-aliased SDF `border-radius` cards & pills (`draw_rect_r` / `draw_border_r`), multi-stop CSS linear/radial gradients, Flexbox, CSS Grid (`1fr` tracks/gaps), tables, and BearSSL TLS 1.2 networking.
  - **NovaOS `1.03.5000.2` LTS Bugfix Release**: Stops updating `1.03.5000.1` and releases `1.03.5000.2` (bilinear alpha fix + quote-aware HTML parser + full `1.00` and above OTA server support).
- **OG ISO Notifications, `.1` EOL Security Updates & `.2` Pre-EOL Prep (`1.00.0000.1`, `1.01.0000.1`, `1.02x`, `1.03x`)**: Patched directly from each release's **original (`OG`) `NovaOS-Installer.iso`** (`tools/patch_og_isos.py` + `tools/og_ext.asm`), preserving 100% of each OG version's real desktop, icons, apps, and installer while adding the live Notifications Center/Bell/Toast (`notify`), CMOS 7-day EOL monitor, Updater UI (`update`), and End-of-Support App Shop closing/console revive (`open "appshop.nosp" - revive`). Includes prepared `.2` pre-EOL releases (`1.00.0000.2`, `1.01.0000.2`) ahead of their Dec 7 / Dec 10 regular EOL dates.
- **Nova Aero (Glossy Transparent Glass)**: Toggle **Nova Aero: ON (Glossy Glass)** in **Settings → Personalization** for translucent frosted windows, specular titlebar glass shine, diagonal reflection streaks, glossy capsule buttons, Aero Start menu, Notification Center, and frosted taskbar on `1.03.5000.x` and `2.00` builds.
- **Time & Date Settings**: Click the taskbar clock or open **Settings → Time & Date** to switch between `24-Hour` and `12-Hour AM/PM` formats, toggle seconds/taskbar date, cycle or fine-tune UTC time zones (`-30m` / `+30m`), adjust clock/calendar offsets (`±1 Day`, `±1 Hr`, `±1 Min`), and persist settings across reboots (`C:\SYSTEM\STATE.INI`).
- **1-Week Regular EOL Alert**: Built-in CMOS RTC calendar check (`state_days_to_eol`) and update server notifications (`notifications.json`) automatically alert users **within 7 days of their build's regular End of Support** with a one-click **`Update Now?`** action.
- **Live Chromium Mode (`Web: Live`)**: Bridges real desktop Blink/V8 viewports via Chromium CDP over [nova_media_relay.py](novaos_scratch/tools/nova_media_relay.py) for heavy web apps (because the bare-metal `.NOSP` kernel omits Linux/POSIX/X11/glibc ABIs required to execute a ~600 MB desktop Chrome binary natively), alongside **`720x405 HD`** (`20 FPS`) / `360p` AC'97 YouTube playback.
- **EOL Security Policy & Console App Shop Revive**:
  - Within **7 days** before a build's Regular End of Support (`27500` Dec 30, `2x` betas Dec 21–25, and `1.03.5000.1` Dec 5 2027 are NOT triggered early), Nova OS alerts the user.
  - Once Regular EOL ends: a **Final Security Update** releases (`1.00–1.02.5000` receive `.1` minimal updates adding **ONLY** the **Update** option & **Notifications**; `1.03–1.03.5000.1` & Betas receive final security updates) and **App Shop closes** for that build.
  - To re-enable App Shop on an EOL build, open **Terminal** and run:
    - `open "appshop.nosp" - revive` *(also `open "appshop.nosp" - status`, `open "appshop.nosp" - lock`, `open "<app>.nosp"`, `eol -status`, `eol -update`)*
- **Multi-Beta Upgrade Path from `1.03.5000.1`**: Enroll in SR Beta Testing inside **Settings → Update** to select, download, and reboot into **Beta 2 (`27100`)** through **Beta 6 (`27500`)** while preserving `1.03.5000.1` security LTS support until **Dec 5, 2027**.
- **Native `.NOSP` & Hardware Drivers**: Double-click or drag-and-drop `.NOSP` apps (`flags=1`) and `2,112` Wi-Fi driver `.NOSP` packages (`flags=2`) across `C:\`, VirtualBox Shared Folders (`S:\`), DVD (`D:\`), USB (`U:\`), and Floppy (`A:\`).

---

## Build From Source (`novaos_scratch`)

Requires Ubuntu / WSL with `gcc`, `nasm`, `ld`, `xorriso`, `grub-mkrescue`, `mtools`, `dosfstools`, and `python3`:

```bash
cd novaos_scratch
# Build all 6 bare-metal kernels (27100..27500 + 1.03.5000.2 bugfix) & hybrid BIOS+UEFI ISOs:
bash tools/build_27500_isos.sh

# Build full .NOSP catalog, 2,112 Wi-Fi driver packages, updates.json & notifications.json:
python3 tools/build_nosp27500_repo.py /tmp/nosp_repo_27500

# Optional: build OG-ISO-based Notifications, .1 EOL & .2 Prep ISOs directly from OG release assets:
python3 tools/patch_og_isos.py --targets 1.00.0000.1 1.00.0000.2 1.01.0000.1 1.01.0000.2 1.02.0000.1 1.03.5000

# Optional host relay on port 8095 (enables full-length 720x405 HD YouTube + Chromium CDP live web layout):
python3 tools/nova_media_relay.py
```

Outputs are written to `release_27500/` (hybrid ISOs, `Chrome.NOSP`, patches, and USB/Floppy/DVD driver media images).

---

## Version History

**BETA PRE 1X:**
- Nova OS 1 Beta 1 Build 1267 through Beta 16 Build 5167

**1X:**
- Nova OS 1.00.0000 Build 0000
- Nova OS 1.01.0000 Build 0000
- Nova OS 1.02.0000 Build 0000 .. Nova OS 1.02.5000 LTS Build 5000
- Nova OS 1.03.0000 Build 0000 .. Nova OS 1.03.5000 LTS Build 5000
- **Nova OS 1.03.5000.1 LTS** *(Frozen Dec 2026 Security LTS — classic 1.03 UI + old spinner + Nova Aero + multi-Beta upgrade support)*
- **Nova OS 1.03.5000.2 LTS** *(Dec 6, 2026 Bugfix LTS — upgrades `1.03.5000.1` + upgraded bare-metal Chrome ES2023/TTF/SVG + bilinear alpha fix)*

**2X:**
- Nova OS 2.00 Beta 1 Build 27000
- Nova OS 2.00 Beta 2 Build 27100
- Nova OS 2.00 Beta 3 Build 27200
- Nova OS 2.00 Beta 4 Build 27300
- Nova OS 2.00 Beta 5 Build 27400
- **Nova OS 2.00 Beta 6 Build 27500** *(Polaris 6 — MultiLang/EN/ES/IT)*
- **Nova OS 2.00 Beta 7 Build 27600** *(x64 64-bit & x86 32-bit — MultiLang/EN/ES/IT: Lock Screen, Aero Blur, Partition Setup, ISO Explorer + `setup.nosp`, Google HTML5 fix)*
- **Nova OS 2.00 Beta 7.1 Build 27600.1** *(Fixes `archive.org` JS/Shadow DOM rendering + full OTA version selector with authentic OG vs `.1`/`.2` installs)*
- **Nova OS 2.00 Beta 7.2 Build 27600.2** *(x64 & x86-32bit — Simplified Settings + Advanced Revert w/ PC Feedback Server `8096`, `novaos://system-requirements`, streaming `C:\Downloads\`, GitHub release support & 11-family TTF Web Font suite)*

---

## Support Lifecycle (End of Support)

> Nova OS displays a support warning notification (`Update Now?`) automatically when a version reaches **1 week (<= 7 days)** before its **Regular End of Support** date. When EOL ends, a final security update is released (`1.00–1.02.5000` receive minimal `.1` Update+Notifications builds) and App Shop closes (revive via Console: `open "appshop.nosp" - revive`).

<!-- EOL-STATUS-DATE -->*Support status auto-updated daily (`2026-12-08` UTC): ![Supported](https://img.shields.io/badge/EOL-Supported-16a34a) Supported &nbsp;|&nbsp; ![End of Support](https://img.shields.io/badge/EOL-End%20of%20Support-dc2626) End of Support &nbsp;|&nbsp; ![EEOL Active](https://img.shields.io/badge/EEOL-Active-0284c7) EEOL Active &nbsp;|&nbsp; ![EEOL Ended](https://img.shields.io/badge/EEOL-Ended-dc2626) EEOL Ended*

| Version | Name | Codename | Release Date | End of Support (EOL) | EOL Status | Extended EOS (EEOL) | EEOL Status |
| --- | --- | --- | --- | --- | --- | --- | --- |
| 0.1.1267 | Nova OS Beta 1 | Stardust | Sep 26, 2026 | Oct 5, 2026 | ![End of Support](https://img.shields.io/badge/EOL-End%20of%20Support-dc2626) (Ended) | Oct 31, 2026 | ![EEOL Ended](https://img.shields.io/badge/EEOL-Ended-dc2626) |
| 0.1.9739 | Nova OS Beta 2 | Orion | Oct 1, 2026 | Nov 1, 2026 | ![End of Support](https://img.shields.io/badge/EOL-End%20of%20Support-dc2626) (Ended) | Nov 30, 2026 | ![EEOL Ended](https://img.shields.io/badge/EEOL-Ended-dc2626) |
| 0.2.1254 | Nova OS Beta 3 | Nebula | Oct 3, 2026 | Nov 3, 2026 | ![End of Support](https://img.shields.io/badge/EOL-End%20of%20Support-dc2626) (Ended) | Nov 30, 2026 | ![EEOL Ended](https://img.shields.io/badge/EEOL-Ended-dc2626) |
| 0.2.9457 | Nova OS Beta 4 | Eclipse | Oct 5, 2026 | Nov 5, 2026 | ![End of Support](https://img.shields.io/badge/EOL-End%20of%20Support-dc2626) (Ended) | Nov 30, 2026 | ![EEOL Ended](https://img.shields.io/badge/EEOL-Ended-dc2626) |
| 0.3.1342 | Nova OS Beta 5 | Andromeda | Oct 7, 2026 | Nov 7, 2026 | ![End of Support](https://img.shields.io/badge/EOL-End%20of%20Support-dc2626) (Ended) | Nov 30, 2026 | ![EEOL Ended](https://img.shields.io/badge/EEOL-Ended-dc2626) |
| 0.3.9653 | Nova OS Beta 6 | Hyperion | Oct 9, 2026 | Nov 9, 2026 | ![End of Support](https://img.shields.io/badge/EOL-End%20of%20Support-dc2626) (Ended) | Nov 30, 2026 | ![EEOL Ended](https://img.shields.io/badge/EEOL-Ended-dc2626) |
| 0.4.1842 | Nova OS Beta 7 | Zenith | Oct 11, 2026 | Nov 11, 2026 | ![End of Support](https://img.shields.io/badge/EOL-End%20of%20Support-dc2626) (Ended) | Nov 30, 2026 | ![EEOL Ended](https://img.shields.io/badge/EEOL-Ended-dc2626) |
| 0.4.9274 | Nova OS Beta 8 | Pulsar | Oct 13, 2026 | Nov 13, 2026 | ![End of Support](https://img.shields.io/badge/EOL-End%20of%20Support-dc2626) (Ended) | Nov 30, 2026 | ![EEOL Ended](https://img.shields.io/badge/EEOL-Ended-dc2626) |
| 0.5.1568 | Nova OS Beta 9 | Singularity | Oct 16, 2026 | Nov 16, 2026 | ![End of Support](https://img.shields.io/badge/EOL-End%20of%20Support-dc2626) (Ended) | Nov 30, 2026 | ![EEOL Ended](https://img.shields.io/badge/EEOL-Ended-dc2626) |
| 0.5.9831 | Nova OS Beta 10 | Darkstar | Oct 19, 2026 | Nov 19, 2026 | ![End of Support](https://img.shields.io/badge/EOL-End%20of%20Support-dc2626) (Ended) | Dec 31, 2026 | ![EEOL Active](https://img.shields.io/badge/EEOL-Active-0284c7) (23d left) |
| 0.6.1746 | Nova OS Beta 11 | Genesis | Oct 21, 2026 | Nov 21, 2026 | ![End of Support](https://img.shields.io/badge/EOL-End%20of%20Support-dc2626) (Ended) | Dec 31, 2026 | ![EEOL Active](https://img.shields.io/badge/EEOL-Active-0284c7) (23d left) |
| 0.6.9612 | Nova OS Beta 12 | Astra | Oct 24, 2026 | Nov 24, 2026 | ![End of Support](https://img.shields.io/badge/EOL-End%20of%20Support-dc2626) (Ended) | Dec 31, 2026 | ![EEOL Active](https://img.shields.io/badge/EEOL-Active-0284c7) (23d left) |
| 0.7.1385 | Nova OS Beta 13 | Infinity | Oct 27, 2026 | Nov 27, 2026 | ![End of Support](https://img.shields.io/badge/EOL-End%20of%20Support-dc2626) (Ended) | Dec 31, 2026 | ![EEOL Active](https://img.shields.io/badge/EEOL-Active-0284c7) (23d left) |
| 0.7.9749 | Nova OS Beta 14 | Quasar | Oct 30, 2026 | Nov 30, 2026 | ![End of Support](https://img.shields.io/badge/EOL-End%20of%20Support-dc2626) (Ended) | Dec 31, 2026 | ![EEOL Active](https://img.shields.io/badge/EEOL-Active-0284c7) (23d left) |
| 0.8.5648 | Nova OS Beta 15 | Nebulon | Nov 7, 2026 | Dec 7, 2026 | ![End of Support](https://img.shields.io/badge/EOL-End%20of%20Support-dc2626) (Ended) | Jan 31, 2027 | ![EEOL Active](https://img.shields.io/badge/EEOL-Active-0284c7) (54d left) |
| 0.9.5167 | Nova OS Beta 16 | Vortex | Nov 7, 2026 | Dec 7, 2026 | ![End of Support](https://img.shields.io/badge/EOL-End%20of%20Support-dc2626) (Ended) | Jan 31, 2027 | ![EEOL Active](https://img.shields.io/badge/EEOL-Active-0284c7) (54d left) |
| 1.00.0000 | Nova OS 1.00.0000 | Supernova 1 | Nov 7, 2026 | Dec 7, 2026 | ![End of Support](https://img.shields.io/badge/EOL-End%20of%20Support-dc2626) (Ended) | Jan 31, 2027 | ![EEOL Active](https://img.shields.io/badge/EEOL-Active-0284c7) (54d left) |
| 1.00.0000.2 | Nova OS 1.00.0000.2 (Prep) | Supernova 1.2 (EOL Prep) | Dec 6, 2026 | Jan 31, 2027 | ![Supported](https://img.shields.io/badge/EOL-Supported-16a34a) (54d left) | Jan 31, 2027 | ![EEOL Active](https://img.shields.io/badge/EEOL-Active-0284c7) (54d left) |
| 1.01.0000 | Nova OS 1.01.0000 | Supernova 2 | Nov 10, 2026 | Dec 10, 2026 | ![Supported](https://img.shields.io/badge/EOL-Supported-16a34a) (2d left) | Jan 31, 2027 | ![EEOL Active](https://img.shields.io/badge/EEOL-Active-0284c7) (54d left) |
| 1.01.0000.2 | Nova OS 1.01.0000.2 (Prep) | Supernova 2.2 (EOL Prep) | Dec 6, 2026 | Jan 31, 2027 | ![Supported](https://img.shields.io/badge/EOL-Supported-16a34a) (54d left) | Jan 31, 2027 | ![EEOL Active](https://img.shields.io/badge/EEOL-Active-0284c7) (54d left) |
| 1.02.0000 | Nova OS 1.02.0000 | Supernova 3 | Nov 10, 2026 | Dec 10, 2026 | ![Supported](https://img.shields.io/badge/EOL-Supported-16a34a) (2d left) | Jan 31, 2027 | ![EEOL Active](https://img.shields.io/badge/EEOL-Active-0284c7) (54d left) |
| 1.02.1000 | Nova OS 1.02.1000 | Supernova 4 | Nov 14, 2026 | Dec 14, 2026 | ![Supported](https://img.shields.io/badge/EOL-Supported-16a34a) (6d left) | Jan 31, 2027 | ![EEOL Active](https://img.shields.io/badge/EEOL-Active-0284c7) (54d left) |
| 1.02.2000 | Nova OS 1.02.2000 | Supernova 5 | Nov 14, 2026 | Dec 14, 2026 | ![Supported](https://img.shields.io/badge/EOL-Supported-16a34a) (6d left) | Jan 31, 2027 | ![EEOL Active](https://img.shields.io/badge/EEOL-Active-0284c7) (54d left) |
| 1.02.3000 | Nova OS 1.02.3000 | Supernova 6 | Nov 15, 2026 | Dec 15, 2026 | ![Supported](https://img.shields.io/badge/EOL-Supported-16a34a) (7d left) | Jan 31, 2027 | ![EEOL Active](https://img.shields.io/badge/EEOL-Active-0284c7) (54d left) |
| 1.02.4000 | Nova OS 1.02.4000 | Supernova 7 | Nov 15, 2026 | Dec 15, 2026 | ![Supported](https://img.shields.io/badge/EOL-Supported-16a34a) (7d left) | Jan 31, 2027 | ![EEOL Active](https://img.shields.io/badge/EEOL-Active-0284c7) (54d left) |
| 1.02.5000 | Nova OS 1.02.5000 LTS | Supernova 8 (LTS) | Nov 20, 2026 | Nov 20, 2027 | ![Supported](https://img.shields.io/badge/EOL-Supported-16a34a) (347d left) | Dec 20, 2027 | ![EEOL Active](https://img.shields.io/badge/EEOL-Active-0284c7) (377d left) |
| 1.03.0000 | Nova OS 1.03.0000 | Hypernova 1 | Nov 20, 2026 | Dec 20, 2026 | ![Supported](https://img.shields.io/badge/EOL-Supported-16a34a) (12d left) | Jan 31, 2027 | ![EEOL Active](https://img.shields.io/badge/EEOL-Active-0284c7) (54d left) |
| 1.03.1000 | Nova OS 1.03.1000 | Hypernova 2 | Nov 21, 2026 | Dec 21, 2026 | ![Supported](https://img.shields.io/badge/EOL-Supported-16a34a) (13d left) | Jan 31, 2027 | ![EEOL Active](https://img.shields.io/badge/EEOL-Active-0284c7) (54d left) |
| 1.03.2000 | Nova OS 1.03.2000 | Hypernova 3 | Nov 21, 2026 | Dec 21, 2026 | ![Supported](https://img.shields.io/badge/EOL-Supported-16a34a) (13d left) | Jan 31, 2027 | ![EEOL Active](https://img.shields.io/badge/EEOL-Active-0284c7) (54d left) |
| 1.03.3000 | Nova OS 1.03.3000 | Hypernova 4 | Nov 21, 2026 | Dec 21, 2026 | ![Supported](https://img.shields.io/badge/EOL-Supported-16a34a) (13d left) | Jan 31, 2027 | ![EEOL Active](https://img.shields.io/badge/EEOL-Active-0284c7) (54d left) |
| 1.03.4000 | Nova OS 1.03.4000 | Hypernova 5 | Nov 21, 2026 | Dec 21, 2026 | ![Supported](https://img.shields.io/badge/EOL-Supported-16a34a) (13d left) | Jan 31, 2027 | ![EEOL Active](https://img.shields.io/badge/EEOL-Active-0284c7) (54d left) |
| 1.03.5000 | Nova OS 1.03.5000 LTS | Hypernova 6 (LTS) | Nov 21, 2026 | Nov 21, 2027 | ![Supported](https://img.shields.io/badge/EOL-Supported-16a34a) (348d left) | Dec 21, 2027 | ![EEOL Active](https://img.shields.io/badge/EEOL-Active-0284c7) (378d left) |
| 1.03.5000.1 | Nova OS 1.03.5000.1 LTS | Hypernova 6.1 (Frozen LTS) | Dec 5, 2026 | Dec 5, 2027 | ![Supported](https://img.shields.io/badge/EOL-Supported-16a34a) (362d left) | Jan 5, 2028 | ![EEOL Active](https://img.shields.io/badge/EEOL-Active-0284c7) (393d left) |
| **1.03.5000.2** | **Nova OS 1.03.5000.2 LTS** | **Hypernova 6.2 (Bugfix LTS)** | **Dec 6, 2026** | **Dec 5, 2027** | ![Supported](https://img.shields.io/badge/EOL-Supported-16a34a) (362d left) | **Jan 5, 2028** | ![EEOL Active](https://img.shields.io/badge/EEOL-Active-0284c7) (393d left) |
| 2.00.27000 | Nova OS 2.00 Beta 1 | Polaris 1 | Nov 21, 2026 | Dec 21, 2026 | ![Supported](https://img.shields.io/badge/EOL-Supported-16a34a) (13d left) | Jan 31, 2027 | ![EEOL Active](https://img.shields.io/badge/EEOL-Active-0284c7) (54d left) |
| 2.00.27100 | Nova OS 2.00 Beta 2 | Polaris 2 | Nov 21, 2026 | Dec 21, 2026 | ![Supported](https://img.shields.io/badge/EOL-Supported-16a34a) (13d left) | Jan 31, 2027 | ![EEOL Active](https://img.shields.io/badge/EEOL-Active-0284c7) (54d left) |
| 2.00.27200 | Nova OS 2.00 Beta 3 | Polaris 3 | Nov 21, 2026 | Dec 21, 2026 | ![Supported](https://img.shields.io/badge/EOL-Supported-16a34a) (13d left) | Jan 31, 2027 | ![EEOL Active](https://img.shields.io/badge/EEOL-Active-0284c7) (54d left) |
| 2.00.27300 | Nova OS 2.00 Beta 4 | Polaris 4 | Nov 22, 2026 | Dec 22, 2026 | ![Supported](https://img.shields.io/badge/EOL-Supported-16a34a) (14d left) | Jan 31, 2027 | ![EEOL Active](https://img.shields.io/badge/EEOL-Active-0284c7) (54d left) |
| 2.00.27400 | Nova OS 2.00 Beta 5 | Polaris 5 | Nov 25, 2026 | Dec 25, 2026 | ![Supported](https://img.shields.io/badge/EOL-Supported-16a34a) (17d left) | Jan 31, 2027 | ![EEOL Active](https://img.shields.io/badge/EEOL-Active-0284c7) (54d left) |
| 2.00.27500 | Nova OS 2.00 Beta 6 | Polaris 6 | Nov 30, 2026 | Dec 30, 2026 | ![Supported](https://img.shields.io/badge/EOL-Supported-16a34a) (22d left) | Jan 31, 2027 | ![EEOL Active](https://img.shields.io/badge/EEOL-Active-0284c7) (54d left) |
| **2.00.27600** | **Nova OS 2.00 Beta 7 (64-bit & 32-bit)** | **Polaris 7** | **Dec 6, 2026** | **Dec 31, 2026** | ![Supported](https://img.shields.io/badge/EOL-Supported-16a34a) (23d left) | **Jan 31, 2027** | ![EEOL Active](https://img.shields.io/badge/EEOL-Active-0284c7) (54d left) |
| **2.00.27600.2** | **Nova OS 2.00 Beta 7.2 (64-bit & 32-bit)** | **Polaris 7.2** | **Dec 7, 2026** | **Jan 31, 2027** | ![Supported](https://img.shields.io/badge/EOL-Supported-16a34a) (54d left) | **Jan 31, 2027** | ![EEOL Active](https://img.shields.io/badge/EEOL-Active-0284c7) (54d left) |
