Full logo: 
<img width="2048" height="768" alt="Nova OS Futuristic Blue Logo" src="https://github.com/user-attachments/assets/0bd70e3a-745b-4bca-ad0b-4a071ff3e35d" />

Single Letter logo: 
<img width="1254" height="1254" alt="Cosmic N Emblem with Orbital Star" src="https://github.com/user-attachments/assets/f890685e-840d-4da1-a78a-f8a4f663de25" />

# Nova OS `2.00` (`2x` Release Branch)

**Nova OS `2.00`** (as of **December 23, 2026**) is a 100% bare-metal **64-bit (`x86_64`) & 32-bit (`x86`)** operating system (Zero Linux) built with custom Multiboot2/UEFI bootloaders, freestanding C + NASM kernels (`novaos.elf` / `novaos32.elf`), BearSSL TLS 1.2 networking, genuine FAT32 LFN filesystem, Intel AC'97 + Intel HD Audio (`HDA`), and native `.NOSP` PIE ELF64/ELF32 applications.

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

## Support Lifecycle (`2x` — `2026-12-15`)

> **Lifecycle Policy:** **EOL** = **End of Life** (**1 month** for regular builds, **1 year** for LTS builds). **EEOL** = **Extended End of Life** (always **1 month** ahead of EOL). At the end of **EEOL**, **1 final security update** is released and official servers/internet shut off.

<!-- EOL-STATUS-DATE -->*Support status auto-updated daily (`2026-12-23` UTC): ![Supported](https://img.shields.io/badge/EOL-Supported-16a34a) Supported &nbsp;|&nbsp; ![End of Support](https://img.shields.io/badge/EOL-End%20of%20Support-dc2626) End of Support &nbsp;|&nbsp; ![EEOL Active](https://img.shields.io/badge/EEOL-Active-0284c7) EEOL Active &nbsp;|&nbsp; ![EEOL Ended](https://img.shields.io/badge/EEOL-Ended-dc2626) EEOL Ended*

![Nova OS 2x Release Cycle](assets/novaos-release-cycle-2x.svg)

[See every version individually (all .1+ updates)](assets/novaos-release-cycle-all.svg) • [Interactive Zoom & Date Viewer](https://htmlpreview.github.io/?https://github.com/aidaninvents/Nova-OS/blob/2x/docs/release-cycle.html)

| Version | Name | Codename | Release Date | End of Life (EOL) | EOL Status | Extended End of Life (EEOL) | EEOL Status |
| --- | --- | --- | --- | --- | --- | --- | --- |
| **2.00.28000** | **Nova OS 2.00 (RTM)** | **Plasma 1** | **Dec 13, 2026** | **Jan 13, 2027** | ![Supported](https://img.shields.io/badge/EOL-Supported-16a34a) (21d left) | **Feb 13, 2027** | ![EEOL Active](https://img.shields.io/badge/EEOL-Active-0284c7) (52d left) |
| **2.00.28000.1** | **Nova OS 2.00.1 (OTA Update)** | **Plasma 1.1** | **Dec 15, 2026** | **Jan 15, 2027** | ![Supported](https://img.shields.io/badge/EOL-Supported-16a34a) (23d left) | **Feb 15, 2027** | ![EEOL Active](https://img.shields.io/badge/EEOL-Active-0284c7) (54d left) |
| **2.00.28000.2** | **Nova OS 2.00.2 (Coming Dec 20)** | **Plasma 1.2** | **Dec 20, 2026** | **Jan 20, 2027** | ![Supported](https://img.shields.io/badge/EOL-Supported-16a34a) (28d left) | **Feb 20, 2027** | ![EEOL Active](https://img.shields.io/badge/EEOL-Active-0284c7) (59d left) |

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
