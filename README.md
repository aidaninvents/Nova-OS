Full logo: 
<img width="2048" height="768" alt="Nova OS Futuristic Blue Logo" src="https://github.com/user-attachments/assets/0bd70e3a-745b-4bca-ad0b-4a071ff3e35d" />

Single Letter logo: 
<img width="1254" height="1254" alt="Cosmic N Emblem with Orbital Star" src="https://github.com/user-attachments/assets/f890685e-840d-4da1-a78a-f8a4f663de25" />

# Nova OS `2.00` (`2x` Release Branch)

**Nova OS `2.00`** (as of **December 18, 2026**) is a 100% bare-metal **64-bit (`x86_64`) & 32-bit (`x86`)** operating system (Zero Linux) built with custom Multiboot2/UEFI bootloaders, freestanding C + NASM kernels (`novaos.elf` / `novaos32.elf`), BearSSL TLS 1.2 networking, genuine FAT32 LFN filesystem, Intel AC'97 + Intel HD Audio (`HDA`), and native `.NOSP` PIE ELF64/ELF32 applications.

> Looking for `2.00` Betas, `1.x`, Pre-`1.x` Betas, or `.NOSP` apps? See **`beta-2x`**, **`1x`**, **`beta-1x`**, and **`nosp-repo`**.

## What's New on `2x` (`2.00` RTM, `2.00.1` & Upcoming `2.00.2`)
- **Nova OS `2.00` RTM (Build `28000` — Released Dec 13, 2026)**:
  - Official [NovaOS_2.00_28000_Release](https://github.com/aidaninvents/Nova-OS/releases/tag/NovaOS_2.00_28000_Release) (`64-bit` & `32-bit` hybrid BIOS+UEFI ISOs, `setup.exe`, `novaos-2.00-28000_amd64.deb`, and `NovaServer.exe`).
  - **Intel HD Audio (`HDA`) + HP `15-fd0xxx` (2024) Support**: Bare-metal Intel HDA (`PCI Class 04:03` CORB/RIRB + OSDMA + EAPD) alongside Intel ICH AC'97.
  - **40+ Terminal Commands (`Terminal.NOSP`)**: Full Unix/DOS command set (`cd`, `ls`, `tree`, `cat`, `grep`, `find`, `hexdump`, `neofetch`, `ping`, `curl`, `wget`, `ipconfig`, `calc`, `cal`, `open`, `eol`, etc.).
  - **Universal Live JavaScript Browser (`Chrome.NOSP`)**: BearSSL TLS 1.2 + QuickJS ES2023 + `stb_image`/`NanoSVG` + `6 GB+` FAT32 streaming downloads + optional CDP relay (`nova_media_relay.py`).
  - **18 Native Bare-Metal `.NOSP` Apps**, Login Screen Passcode, Aero Blur, and `1,000` Offline + `1,000` Online Drivers.
- **Nova OS `2.00.1` (Build `28000.1` — Released Dec 15, 2026 • 30 MB GitHub OTA)**:
  - **30 MB Direct GitHub OTA Update + Live Progress Bar**: `Settings → Update` downloads `NovaOS-2.00.1-Update.bin` with **MB / GB** size formatting and a real-time progress bar.
  - **Extra Fonts**: Added `FONT_16_REG`, `FONT_18_BLD`, and `FONT_28_BLD`.
  - **Dynamic Mouse Cursors & Non-Freezing App Launch**: **I-beam (`I`)** over text inputs, **Hand** over buttons, and animated **Loading** spinner cursor on app launch.
  - **Gmail & Outlook Accounts + `Mail.NOSP`**: Link Gmail/Outlook in **Settings → Accounts & PIN** and use **Nova Mail (`Mail.NOSP`)**.
- **Nova OS `2.00.2` (Build `28000.2` — Coming This Sunday, Dec 20, 2026)**:
  - **Mystery Update** — stay tuned for Sunday's release!
- **Nova OS `2.01 Beta 1` (Build `28010` — `beta-2x` • Codename: Quantum 1)**:
  - **Python 3.x Interpreter (`Python.NOSP`)**: Real bare-metal Python 3 interpreter powered by **PocketPy 2.2.1** (`499 KB` `.NOSP` PIE ELF) with interactive script editor, `>>>` REPL, FAT32 `.py` file I/O, and universal support across **every Nova OS version (`1.x` & `2.x`)** via `nosp-repo`.
  - **New 2.01 Utilities**: `HexViewer.NOSP`, `HashCheck.NOSP`, and `PerfMonitor.NOSP`, bundled in the ~87 MB `NovaOS-2.01-Beta1-28010-x64-EN.iso`.

---

## Repository & Release Organization

- **`beta-1x`**: Pre-`1.x` Beta archives (`0.1.1267`–`0.9.5167`).
- **`1x`**: `1.00`–`1.03.5000.2` LTS and authentic OG `.1`/`.2` EOL builds.
- **`beta-2x`**: All `2.00` Beta builds (`27000`–`27900`).
- **`2x`**: Official `2.00` RTM (`28000`), `2.00.1` (`28000.1`), and `2.00.2` (`28000.2`).
- **`nosp-repo`**: Unified `.NOSP` app catalog, 64-bit/32-bit packages, drivers, and OTA feeds.

### Release Cadence
- **Every Quarter**: A new major Nova OS version releases (e.g. `3.00`).
- **Every Week In Between**: Weekly `.1`, `.2`, `.3`... updates ship.
- **At End of EEOL**: **1 final security update** is released and official servers/internet shut off.

---

## Status of Nova OS Versions (Python-Style Release & Bugfix Schedule)

> **Lifecycle Policy:** Modeled after Python's release status schedule (`feature` → `prerelease` → `bugfix` → `security` → `end-of-life`). **EOL** (End of Bugfixes) = **1 month** for regular builds (**1 year** for LTS builds). **EEOL** (End of Security Fixes) = always **1 month** ahead of EOL; at EEOL end, **1 final security update** is released and official servers shut off.

<!-- EOL-STATUS-DATE -->*Support status auto-updated daily (`2026-12-18` UTC): ![prerelease](https://img.shields.io/badge/status-prerelease-0284c7) prerelease &nbsp;|&nbsp; ![bugfix](https://img.shields.io/badge/status-bugfix-16a34a) bugfix &nbsp;|&nbsp; ![security](https://img.shields.io/badge/status-security-d97706) security &nbsp;|&nbsp; ![end-of-life](https://img.shields.io/badge/status-end--of--life-dc2626) end-of-life*

| Version | Codename | Status | First release | End of bugfixes (EOL) | End of security fixes (EEOL) | Notes |
| --- | --- | --- | --- | --- | --- | --- |
| **2.01 (`28010` Beta 1)** | **Quantum 1** | ![prerelease](https://img.shields.io/badge/status-prerelease-0284c7) | Dec 18, 2026 | — | — | Active `beta-2x` preview (Python 3 `.NOSP`, HexViewer, HashCheck, PerfMonitor) |
| **2.00.2 (`28000.2`)** | **Plasma 1.2** | ![prerelease](https://img.shields.io/badge/status-prerelease-0284c7) | Dec 20, 2026 | Jan 20, 2027 (33d left) | Feb 20, 2027 (64d left) | Scheduled Sunday bugfix & feature update |
| **2.00.1 (`28000.1`)** | **Plasma 1.1** | ![bugfix](https://img.shields.io/badge/status-bugfix-16a34a) | Dec 15, 2026 | Jan 15, 2027 (28d left) | Feb 15, 2027 (59d left) | Current `2x` OTA bugfix release (30 MB, dynamic cursors, Mail) |
| **2.00 (`28000` RTM)** | **Plasma 1** | ![bugfix](https://img.shields.io/badge/status-bugfix-16a34a) | Dec 13, 2026 | Jan 13, 2027 (26d left) | Feb 13, 2027 (57d left) | `2x` RTM (Intel HDA, Chrome ES2023, 40+ Terminal cmds) |
| **2.00 Betas (`27600`–`27900`)** | Polaris 7–10 | ![bugfix](https://img.shields.io/badge/status-bugfix-16a34a) | Dec 6–12, 2026 | Jan 6–31, 2027 | Feb 6–28, 2027 | `beta-2x` late betas (x64 & x86) |
| **2.00 Betas (`27000`–`27500`)** | Polaris 1–6 | ![bugfix](https://img.shields.io/badge/status-bugfix-16a34a) | Nov 21–30, 2026 | Dec 21–30, 2026 | Jan 21–30, 2027 | `beta-2x` early betas |
| **1.03.5000.2 LTS** | Hypernova 6.2 | ![bugfix](https://img.shields.io/badge/status-bugfix-16a34a) | Dec 6, 2026 | Dec 5, 2027 (352d left) | Jan 5, 2028 (383d left) | `1x` Frozen Security/Bugfix LTS |
| **1.02.5000 LTS** | Supernova 8 | ![bugfix](https://img.shields.io/badge/status-bugfix-16a34a) | Nov 20, 2026 | Nov 20, 2027 (337d left) | Dec 20, 2027 (367d left) | `1x` LTS branch |
| **1.02.3000–1.03.4000** | Supernova 6–7 / Hypernova 1–5 | ![security](https://img.shields.io/badge/status-security-d97706) | Nov 15–21, 2026 | Dec 15–21, 2026 | Jan 15–21, 2027 | Security-only / `.1`–`.2` EOL transition |
| **1.00–1.02.2000** | Supernova 1–5 | ![security](https://img.shields.io/badge/status-security-d97706) | Nov 7–14, 2026 | Dec 7–14, 2026 | Jan 7–14, 2027 | `.1`–`.3` security updates; App Shop active until EEOL |
| **0.1–0.9 (`1267`–`5167`)** | Stardust–Vortex | ![end-of-life](https://img.shields.io/badge/status-end--of--life-dc2626) | Sep–Nov 2026 | Oct–Dec 2026 | Nov–Dec 2026 | `beta-1x` archive |

---

## Python 3 Interpreter (`Python.NOSP` — All Versions)
- **Engine**: Real Python 3.x interpreter (**PocketPy 2.2.1**, pure C11) compiled as a standalone bare-metal `.NOSP` PIE ELF (`Python.NOSP`), compatible with **all Nova OS versions (`1.x` & `2.x`)**.
- **Features**: Multi-line script editor, live `>>>` REPL bar, `F5` run shortcut, FAT32 `C:\script.py` load/save, `math`/`json`/`sys` modules, and CLI launch via `open "python.nosp" - C:\script.py` in Terminal.
- **Install on any version**: Open **App Shop** (`nosp-repo` catalog) and launch **Python 3.x (`Python.NOSP`)**, or boot **Nova OS 2.01 Beta 1 (`28010`)** where it is pre-bundled.

---

## Tutorials

### 1. Installing or Booting Nova OS `2.00` (Windows, Linux & Real Hardware)
- **Windows (`setup.exe`)**: Run `setup.exe` from [NovaOS_2.00_28000_Release](https://github.com/aidaninvents/Nova-OS/releases/tag/NovaOS_2.00_28000_Release) to launch VirtualBox or open the ISO folder to flash to USB with Rufus/Ventoy.
- **Linux (`novaos-2.00-28000_amd64.deb`)**: Install the `.deb` package (`sudo dpkg -i novaos-2.00-28000_amd64.deb`) or boot `NovaOS-2.00-28000-x64-EN.iso` directly in QEMU/VirtualBox.
- **VirtualBox**: Attach `NovaOS-2.00-28000-x64-EN.iso` (or `x86-32bit-EN.iso`), set Network to **NAT**, and boot.

### 2. Updating `2.00` to `2.00.1` (`30 MB` OTA)
1. Boot **Nova OS 2.00 (`28000`)** with NAT/Ethernet connected.
2. Open **Settings → Update → Check for Updates**.
3. Click **Download & Install Update** to download the 30 MB `2.00.1` update from `nosp-repo` with the live progress bar and reboot.

### 3. Build From Source (`novaos_scratch`)
```bash
cd novaos_scratch
bash tools/build_27500_isos.sh
python3 tools/build_nosp27500_repo.py /tmp/nosp_repo_27500
```
