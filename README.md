Full logo: 
<img width="2048" height="768" alt="Nova OS Futuristic Blue Logo" src="https://github.com/user-attachments/assets/0bd70e3a-745b-4bca-ad0b-4a071ff3e35d" />

Single Letter logo: 
<img width="1254" height="1254" alt="Cosmic N Emblem with Orbital Star" src="https://github.com/user-attachments/assets/f890685e-840d-4da1-a78a-f8a4f663de25" />

# Nova OS

**Nova OS** (as of **December 15, 2026**) is a 100% bare-metal **64-bit (`x86_64`) & 32-bit (`x86`)** operating system project (Zero Linux) built with custom Multiboot2/UEFI bootloaders, freestanding C + NASM kernels (`novaos.elf` / `novaos32.elf`), BearSSL TLS 1.2 networking, genuine FAT32 LFN filesystem, Intel AC'97 + Intel HD Audio (`HDA`) hardware audio, and native `.NOSP` PIE ELF64/ELF32 applications.

## What's New (December 2026 • `2.00` Build `28000` & `2.00.1` Update — Releasing Next Sunday, Dec 20, 2026)
- **Nova OS `2.00.1` Security & Feature Update (30 MB OTA from GitHub — Releasing Dec 20, 2026)**:
  - **30 MB Direct GitHub OTA Update + Live Progress Bar**: `Settings → Update` downloads the ~30 MB `.1` update directly from GitHub with human-readable **MB / GB** size display (instead of only KB) and a real-time **download progress bar & status**.
  - **More Fonts**: Added extra typography sizes (`FONT_16_REG`, `FONT_18_BLD`, `FONT_28_BLD`) across UI and apps.
  - **Dynamic Mouse Cursors & Non-Freezing App Launch**: Added **I-beam (`I`)** text cursor over inputs, **Hand** pointer cursor over buttons, and an animated **Loading** spinner cursor when launching large `.NOSP` apps (eliminating UI freezes on launch).
  - **Gmail & Outlook Accounts + `Mail.NOSP`**: Link your **Gmail** (`imap.gmail.com`) and **Outlook** (`outlook.office365.com`) accounts in **Settings → Accounts & PIN** and read/compose mail in **Nova Mail (`Mail.NOSP`)**.
- **Final Beta Build `27900` (Beta 10 — Last 2.00 Beta before `2.00` Build `28000` RTM today at 5:00 PM)**:
  - **Intel HD Audio (`HDA`) + HP `15-fd0xxx` (2024) Support**: Added bare-metal Intel High Definition Audio (`PCI Class 04:03` CORB/RIRB + Output Stream DMA + EAPD pin enable for `8086:51c8/54c8/a0c8/2668/293e`) alongside Intel ICH AC'97.
  - **40+ Terminal Commands (`Terminal.NOSP`)**: Added `cd`, `pwd`, `ls`, `dir`, `tree`, `cat`, `type`, `head`, `tail`, `wc`, `touch`, `write`, `echo`, `mkdir`, `rm`, `del`, `cp`, `copy`, `mv`, `ren`, `grep`, `find`, `hexdump`, `ver`, `uname`, `neofetch`, `whoami`, `hostname`, `date`, `time`, `uptime`, `free`, `mem`, `disks`, `lsblk`, `beep`, `ping`, `curl`, `wget`, `ipconfig`, `ifconfig`, `calc`, `cal`, `history`, `open`, `appshop`, `eol`, `clear`.
  - **EEOL Network Cutoff + Self-Hosted `NovaServer.exe`**: When a build's Extended End of Life (EEOL) expires, all internet & official servers shut off (only **Settings → Update** stays active to upgrade to the newest version), unless connected to your own `NovaServer.exe`.
  - **Cross-Platform ISO Extras**: Every Build `27900` ISO now includes Windows `setup.exe`, `NovaServer.exe`, and Linux `novaos-setup.deb` (`novaos-2.00-27900_amd64.deb`).
- **Universal Live JavaScript Web Browser (`Chrome.NOSP` + `nova_media_relay.py`)**:
  - Upgraded headless CDP browser spoofing (`Network.setUserAgentOverride` + `userAgentMetadata` matching installed Edge/Chrome major version, `navigator.webdriver` stealth, `window.chrome` & `plugins`), SPA JS/Shadow DOM hydration settle wait, React/YouTube/Google native input setter (`HTMLInputElement.prototype.value`), and `Ctrl+L` / `Ctrl+A` shortcuts.
  - Enhanced bare-metal standalone **QuickJS ES2023** (`chrome_js.h`): real BearSSL-backed `fetch()`, `XMLHttpRequest`, `document.cookie`, `querySelectorAll`, `URLSearchParams`, `TextEncoder`/`TextDecoder`, `DOMContentLoaded`/`load` dispatch, `.no-js`/`noscript` hiding, and live DuckDuckGo HTML fallback when search engines serve BotGuard `/enablejs` redirects offline from the relay.
- **Login Screen Passcode, Accounts & PIN Settings, Richer Setup & Desktop Features**:
  - Added **Accounts & PIN** tab in **Settings**: change Username & Computer Name (`NOVA-PC`), set/show/clear **Login Screen Passcode**, toggle Boot Lock, configure **Idle Auto-Lock** (`Never / 1 / 3 / 5 / 10 min`), toggle Desktop Icons, and toggle Notification Sounds.
  - Expanded **Setup Wizard Step 4** with Username, Computer Name, masked Passcode + Show/Hide, Boot Lock toggle, Desktop Theme Preset selector, Timezone picker, Auto-Updates, and Startup Chimes, plus fixed `wp_id % 10` persistence for Nova/Red Logo wallpapers.
  - Expanded **Desktop Right-Click Menu** (`New Folder on Desktop`, `New Text File on Desktop`, `Personalize & Wallpapers`, `Toggle Dark / Light (F9)`, `Open Task Manager`, `Open Terminal (Ctrl+T)`, `Take Screenshot (PrtSc)`, `Lock Screen (Ctrl+L)`), added **`Ctrl+D`** Show/Restore Desktop, **`Ctrl+T`** Terminal, and **`F9`** live Theme toggle, and fixed dynamic **Update Detection** (`Settings -> Update` + Boot notification) so newer server builds (`27800+`) are detected automatically.
  - Added **Glossy Vector App Badges** across Desktop, Start Menu, Taskbar, Titlebars, and `Ctrl+Tab` Switcher so every `.NOSP` app displays its own distinct color-coded icon.
- **11 New Usable Bare-Metal `.NOSP` Applications (64-bit & 32-bit)**:
  - Bundled `Minesweeper.NOSP`, `StickyNotes.NOSP`, `MusicPlayer.NOSP` (AC'97 synth wave + equalizer), `Calendar.NOSP`, `ColorStudio.NOSP`, `PaintStudio.NOSP`, `Sudoku.NOSP` (3 difficulties, hints & conflict check), `MemoryMatch.NOSP` (4×4 card match + AC'97 chimes), `FocusTimer.NOSP` (Pomodoro presets & progress bar), `NovaBench.NOSP` (bare-metal CPU ALU, RAM & FAT32 disk benchmark), and `NovaPiano.NOSP` (14-key playable AC'97 synthesizer) pre-installed across Desktop, Start Menu, and App Store.
- **Beta 8 Build `27700` Foundation**:
  - Real Live Web Chrome (zero hardcoded external sites), `6 GB+` FAT32 multi-part streaming downloads, 10 Wallpaper variants (`Nova Logo`, `Nova N`, `Red Nova`, `Red N`), and `1,000` Offline + `1,000` GitHub drivers (`500` Ethernet + `500` Wi-Fi each).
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
- **1-Week Regular EOL Alert**: Built-in CMOS RTC calendar check (`state_days_to_eol`) and update server notifications (`notifications.json`) automatically alert users **within 7 days of their build's regular End of Life** with a one-click **`Update Now?`** action.
- **Live Chromium Mode (`Web: Live`)**: Bridges real desktop Blink/V8 viewports via Chromium CDP over [nova_media_relay.py](novaos_scratch/tools/nova_media_relay.py) for heavy web apps (because the bare-metal `.NOSP` kernel omits Linux/POSIX/X11/glibc ABIs required to execute a ~600 MB desktop Chrome binary natively), alongside **`720x405 HD`** (`20 FPS`) / `360p` AC'97 YouTube playback.
- **EOL Security Policy & Console App Shop Revive**:
  - Within **7 days** before a build's Regular End of Life (`27500` Dec 30, `2x` betas Dec 21–25, and `1.03.5000.1` Dec 5 2027 are NOT triggered early), Nova OS alerts the user.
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
# Build Nova OS 2.00 RTM (Build 28000, 64-bit & 32-bit) + 1.03.5000.2 bugfix & hybrid BIOS+UEFI ISOs:
bash tools/build_27500_isos.sh

# Build full .NOSP catalog, 2,112 Wi-Fi driver packages, updates.json, 2.00.1 (30 MB OTA) & notifications.json:
python3 tools/build_nosp27500_repo.py /tmp/nosp_repo_27500

# Build authentic OG-ISO .1 EOL & .2 Prep ISOs (1.00.0000.1 .. 1.02.5000.1) with NovaServer support:
python3 tools/patch_og_isos.py --targets 1.00.0000.1 1.00.0000.2 1.01.0000.1 1.01.0000.2 1.02.0000.1 1.02.3000.1 1.03.5000

# Optional host relay on port 8095 (enables full-length 720x405 HD YouTube + Chromium CDP live web layout):
python3 tools/nova_media_relay.py
```

Outputs are written to `release_27500/` (hybrid ISOs, `Chrome.NOSP`, patches, and USB/Floppy/DVD driver media images).

---

## Version History

**BETA PRE 1X:**
- Nova OS 1 Beta 1 Build 1267 through Beta 16 Build 5167

**1X:**
- Nova OS `1.00.0000` Build `0000` → **`1.00.0000.1`** *(Final EOL)* & **`1.00.0000.2`** *(Prep)* — original `1.00` architecture preserved
- Nova OS `1.01.0000` Build `0000` → **`1.01.0000.1`** *(Final EOL)* & **`1.01.0000.2`** *(Prep)* — original `1.01` architecture preserved
- Nova OS `1.02.0000` .. `1.02.5000` LTS → **`1.02.0000.1`**–**`1.02.5000.1`** *(Final EOL)* & **`1.02.0000.2`** *(Prep)* — original `1.02` architecture preserved + `NovaServer.exe` (`connect` / `[S] NovaServer`)
- Nova OS `1.03.0000` Build `0000` .. Nova OS `1.03.5000` LTS Build `5000`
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
- **Nova OS 2.00 Beta 8 Build 27700** *(x64 64-bit & x86 32-bit — Real Live Web Chrome, 6 GB >4 GiB Downloads, Nova/Red Logo Wallpapers, 1,000 Offline + 1,000 GitHub Drivers [50% Ethernet])*
- **Nova OS 2.00 Final Beta Build 27800** *(x64 64-bit & x86 32-bit — Full JS Web Fix, Login Passcode, Accounts & PIN Settings, Richer Setup, 11 New Usable Apps, Glossy App Badges, `Ctrl+D`/`Ctrl+T`/`F9` Shortcuts & Dynamic Update Detection)*
- **Nova OS 2.00 Final Beta Build 27900** *(Beta 10 — Final 2.00 Beta: Intel HD Audio + HP `15-fd0xxx` 2024 support, 40+ Terminal commands, EEOL cutoff, `setup.exe`, `novaos-setup.deb`, `NovaServer.exe`)*
- **Nova OS 2.00 RTM Build `28000`** *(Released Dec 13, 2026 in the [`2x` release](https://github.com/aidaninvents/Nova-OS/releases/tag/NovaOS_2.00_28000_Release))*
- **Nova OS 2.00.1 (Build `28000.1`)** *(Releasing Dec 20, 2026 for Build `28000` — 30 MB GitHub OTA Update: More Fonts, MB/GB Download Progress Bar, I-beam/Hand/Loading Cursors, Non-Freezing App Launch, Gmail & Outlook Accounts + `Mail.NOSP`)*

---

## Repository & Release Organization

- **`beta-1x`**: Pre-`1.x` Beta archives (`0.1.1267`–`0.9.5167`).
- **`1x`**: `1.00`–`1.03.5000.2` LTS and authentic OG `.1`/`.2` EOL builds.
- **`beta-2x`**: All `2.00` Beta builds (`27000`–`27900`).
- **`2x`**: Regular `2.00` (`28000` RTM) and stable `2.x` / quarterly releases.
- **`nosp-repo`**: Unified `.NOSP` app catalog, 64-bit/32-bit packages, drivers, and OTA feeds (merged `nosp-repo` + `nosp-repo-27500`).

### Release Cadence
- **Every Quarter**: A new major Nova OS version releases (e.g. `3.00`).
- **Every Week In Between**: Weekly `.1`, `.2`, `.3`... security updates ship.
- **EOL Point Releases**: All versions that reach EOL receive their final `.1` / `.2` point update **keeping 100% of their original architecture and UI** (never made similar to 2.00).
- **EEOL Final Security Update & Shutdown**: When EEOL ends, **1 final security update is released** and **all internet and official server support is shut off** for that OS — only the **Update to Newest Version** program (`Settings → Update`) works.

---

## Support Lifecycle (End of Life)

> Nova OS displays a support warning notification (`Update Now?`) automatically when a version reaches **1 week (<= 7 days)** before its **Regular End of Life** date. When EOL ends, a final security update is released (`1.00–1.02.5000` receive minimal `.1` Update+Notifications builds) and App Shop closes (revive via Console: `open "appshop.nosp" - revive`).

> **Lifecycle Policy:** **EOL** = **End of Life** (**1 month** for regular builds, **1 year** for LTS builds). **EEOL** = **Extended End of Life** (always **1 month** ahead of EOL). At the end of **EEOL**, **1 final security update** is released and official servers/internet shut off (use `NovaServer.exe` on supported `1.00.0000`–`1.02.5000.1` builds to stay connected).

<!-- EOL-STATUS-DATE -->*Support status auto-updated (`2026-12-15` UTC): ![Supported](https://img.shields.io/badge/EOL-Supported-16a34a) Supported &nbsp;|&nbsp; ![End of Life](https://img.shields.io/badge/EOL-End%20of%20Support-dc2626) End of Life &nbsp;|&nbsp; ![EEOL Active](https://img.shields.io/badge/EEOL-Active-0284c7) EEOL Active &nbsp;|&nbsp; ![EEOL Ended](https://img.shields.io/badge/EEOL-Ended-dc2626) EEOL Ended*

| Version | Name | Codename | Release Date | End of Life (EOL) | EOL Status | Extended End of Life (EEOL) | EEOL Status |
| --- | --- | --- | --- | --- | --- | --- | --- |
| 0.1.1267 | Nova OS Beta 1 | Stardust | Sep 26, 2026 | Oct 26, 2026 | ![End of Life](https://img.shields.io/badge/EOL-End%20of%20Life-dc2626) (Ended) | Nov 26, 2026 | ![EEOL Ended](https://img.shields.io/badge/EEOL-Ended-dc2626) (Final Security Update) |
| 0.1.9739 | Nova OS Beta 2 | Orion | Oct 1, 2026 | Nov 1, 2026 | ![End of Life](https://img.shields.io/badge/EOL-End%20of%20Life-dc2626) (Ended) | Dec 1, 2026 | ![EEOL Ended](https://img.shields.io/badge/EEOL-Ended-dc2626) (Final Security Update) |
| 0.2.1254 | Nova OS Beta 3 | Nebula | Oct 3, 2026 | Nov 3, 2026 | ![End of Life](https://img.shields.io/badge/EOL-End%20of%20Life-dc2626) (Ended) | Dec 3, 2026 | ![EEOL Ended](https://img.shields.io/badge/EEOL-Ended-dc2626) (Final Security Update) |
| 0.2.9457 | Nova OS Beta 4 | Eclipse | Oct 5, 2026 | Nov 5, 2026 | ![End of Life](https://img.shields.io/badge/EOL-End%20of%20Life-dc2626) (Ended) | Dec 5, 2026 | ![EEOL Ended](https://img.shields.io/badge/EEOL-Ended-dc2626) (Final Security Update) |
| 0.3.1342 | Nova OS Beta 5 | Andromeda | Oct 7, 2026 | Nov 7, 2026 | ![End of Life](https://img.shields.io/badge/EOL-End%20of%20Life-dc2626) (Ended) | Dec 7, 2026 | ![EEOL Ended](https://img.shields.io/badge/EEOL-Ended-dc2626) (Final Security Update) |
| 0.3.9653 | Nova OS Beta 6 | Hyperion | Oct 9, 2026 | Nov 9, 2026 | ![End of Life](https://img.shields.io/badge/EOL-End%20of%20Life-dc2626) (Ended) | Dec 9, 2026 | ![EEOL Ended](https://img.shields.io/badge/EEOL-Ended-dc2626) (Final Security Update) |
| 0.4.1842 | Nova OS Beta 7 | Zenith | Oct 11, 2026 | Nov 11, 2026 | ![End of Life](https://img.shields.io/badge/EOL-End%20of%20Life-dc2626) (Ended) | Dec 11, 2026 | ![EEOL Ended](https://img.shields.io/badge/EEOL-Ended-dc2626) (Final Security Update) |
| 0.4.9274 | Nova OS Beta 8 | Pulsar | Oct 13, 2026 | Nov 13, 2026 | ![End of Life](https://img.shields.io/badge/EOL-End%20of%20Life-dc2626) (Ended) | Dec 13, 2026 | ![EEOL Ended](https://img.shields.io/badge/EEOL-Ended-dc2626) (Final Security Update) |
| 0.5.1568 | Nova OS Beta 9 | Singularity | Oct 16, 2026 | Nov 16, 2026 | ![End of Life](https://img.shields.io/badge/EOL-End%20of%20Life-dc2626) (Ended) | Dec 16, 2026 | ![EEOL Active](https://img.shields.io/badge/EEOL-Active-0284c7) (1d left) |
| 0.5.9831 | Nova OS Beta 10 | Darkstar | Oct 19, 2026 | Nov 19, 2026 | ![End of Life](https://img.shields.io/badge/EOL-End%20of%20Life-dc2626) (Ended) | Dec 19, 2026 | ![EEOL Active](https://img.shields.io/badge/EEOL-Active-0284c7) (4d left) |
| 0.6.1746 | Nova OS Beta 11 | Genesis | Oct 21, 2026 | Nov 21, 2026 | ![End of Life](https://img.shields.io/badge/EOL-End%20of%20Life-dc2626) (Ended) | Dec 21, 2026 | ![EEOL Active](https://img.shields.io/badge/EEOL-Active-0284c7) (6d left) |
| 0.6.9612 | Nova OS Beta 12 | Astra | Oct 24, 2026 | Nov 24, 2026 | ![End of Life](https://img.shields.io/badge/EOL-End%20of%20Life-dc2626) (Ended) | Dec 24, 2026 | ![EEOL Active](https://img.shields.io/badge/EEOL-Active-0284c7) (9d left) |
| 0.7.1385 | Nova OS Beta 13 | Infinity | Oct 27, 2026 | Nov 27, 2026 | ![End of Life](https://img.shields.io/badge/EOL-End%20of%20Life-dc2626) (Ended) | Dec 27, 2026 | ![EEOL Active](https://img.shields.io/badge/EEOL-Active-0284c7) (12d left) |
| 0.7.9749 | Nova OS Beta 14 | Quasar | Oct 30, 2026 | Nov 30, 2026 | ![End of Life](https://img.shields.io/badge/EOL-End%20of%20Life-dc2626) (Ended) | Dec 30, 2026 | ![EEOL Active](https://img.shields.io/badge/EEOL-Active-0284c7) (15d left) |
| 0.8.5648 | Nova OS Beta 15 | Nebulon | Nov 7, 2026 | Dec 7, 2026 | ![End of Life](https://img.shields.io/badge/EOL-End%20of%20Life-dc2626) (Ended) | Jan 7, 2027 | ![EEOL Active](https://img.shields.io/badge/EEOL-Active-0284c7) (23d left) |
| 0.9.5167 | Nova OS Beta 16 | Vortex | Nov 7, 2026 | Dec 7, 2026 | ![End of Life](https://img.shields.io/badge/EOL-End%20of%20Life-dc2626) (Ended) | Jan 7, 2027 | ![EEOL Active](https://img.shields.io/badge/EEOL-Active-0284c7) (23d left) |
| 1.00.0000 | Nova OS 1.00.0000 | Supernova 1 | Nov 7, 2026 | Dec 7, 2026 | ![End of Life](https://img.shields.io/badge/EOL-End%20of%20Life-dc2626) (Ended) | Jan 7, 2027 | ![EEOL Active](https://img.shields.io/badge/EEOL-Active-0284c7) (23d left) |
| 1.00.0000.1 | Nova OS 1.00.0000.1 (Final .1) | Supernova 1.1 | Dec 7, 2026 | Jan 7, 2027 | ![Active](https://img.shields.io/badge/EOL-Active-16a34a) (23d left) | Feb 7, 2027 | ![EEOL Active](https://img.shields.io/badge/EEOL-Active-0284c7) (54d left) |
| 1.00.0000.2 | Nova OS 1.00.0000.2 (Prep) | Supernova 1.2 | Dec 6, 2026 | Jan 6, 2027 | ![Active](https://img.shields.io/badge/EOL-Active-16a34a) (22d left) | Feb 6, 2027 | ![EEOL Active](https://img.shields.io/badge/EEOL-Active-0284c7) (53d left) |
| 1.01.0000 | Nova OS 1.01.0000 | Supernova 2 | Nov 10, 2026 | Dec 10, 2026 | ![End of Life](https://img.shields.io/badge/EOL-End%20of%20Life-dc2626) (Ended) | Jan 10, 2027 | ![EEOL Active](https://img.shields.io/badge/EEOL-Active-0284c7) (26d left) |
| 1.01.0000.1 | Nova OS 1.01.0000.1 (Final .1) | Supernova 2.1 | Dec 10, 2026 | Jan 10, 2027 | ![Active](https://img.shields.io/badge/EOL-Active-16a34a) (26d left) | Feb 10, 2027 | ![EEOL Active](https://img.shields.io/badge/EEOL-Active-0284c7) (57d left) |
| 1.01.0000.2 | Nova OS 1.01.0000.2 (Prep) | Supernova 2.2 | Dec 6, 2026 | Jan 6, 2027 | ![Active](https://img.shields.io/badge/EOL-Active-16a34a) (22d left) | Feb 6, 2027 | ![EEOL Active](https://img.shields.io/badge/EEOL-Active-0284c7) (53d left) |
| 1.02.0000 | Nova OS 1.02.0000 | Supernova 3 | Nov 10, 2026 | Dec 10, 2026 | ![End of Life](https://img.shields.io/badge/EOL-End%20of%20Life-dc2626) (Ended) | Jan 10, 2027 | ![EEOL Active](https://img.shields.io/badge/EEOL-Active-0284c7) (26d left) |
| 1.02.0000.1 | Nova OS 1.02.0000.1 (Final .1) | Supernova 3.1 | Dec 10, 2026 | Jan 10, 2027 | ![Active](https://img.shields.io/badge/EOL-Active-16a34a) (26d left) | Feb 10, 2027 | ![EEOL Active](https://img.shields.io/badge/EEOL-Active-0284c7) (57d left) |
| 1.02.0000.2 | Nova OS 1.02.0000.2 (Prep) | Supernova 3.2 | Dec 13, 2026 | Jan 13, 2027 | ![Active](https://img.shields.io/badge/EOL-Active-16a34a) (29d left) | Feb 13, 2027 | ![EEOL Active](https://img.shields.io/badge/EEOL-Active-0284c7) (60d left) |
| 1.02.1000 | Nova OS 1.02.1000 | Supernova 4 | Nov 14, 2026 | Dec 14, 2026 | ![End of Life](https://img.shields.io/badge/EOL-End%20of%20Life-dc2626) (Ended) | Jan 14, 2027 | ![EEOL Active](https://img.shields.io/badge/EEOL-Active-0284c7) (30d left) |
| 1.02.1000.1 | Nova OS 1.02.1000.1 (Final .1) | Supernova 4.1 | Dec 14, 2026 | Jan 14, 2027 | ![Active](https://img.shields.io/badge/EOL-Active-16a34a) (30d left) | Feb 14, 2027 | ![EEOL Active](https://img.shields.io/badge/EEOL-Active-0284c7) (61d left) |
| 1.02.2000 | Nova OS 1.02.2000 | Supernova 5 | Nov 14, 2026 | Dec 14, 2026 | ![End of Life](https://img.shields.io/badge/EOL-End%20of%20Life-dc2626) (Ended) | Jan 14, 2027 | ![EEOL Active](https://img.shields.io/badge/EEOL-Active-0284c7) (30d left) |
| 1.02.2000.1 | Nova OS 1.02.2000.1 (Final .1) | Supernova 5.1 | Dec 14, 2026 | Jan 14, 2027 | ![Active](https://img.shields.io/badge/EOL-Active-16a34a) (30d left) | Feb 14, 2027 | ![EEOL Active](https://img.shields.io/badge/EEOL-Active-0284c7) (61d left) |
| 1.02.3000 | Nova OS 1.02.3000 | Supernova 6 | Nov 15, 2026 | Dec 15, 2026 | ![End of Life](https://img.shields.io/badge/EOL-End%20of%20Life-dc2626) (Ended Today) | Jan 15, 2027 | ![EEOL Active](https://img.shields.io/badge/EEOL-Active-0284c7) (31d left) |
| 1.02.3000.1 | Nova OS 1.02.3000.1 (Final .1) | Supernova 6.1 | Dec 15, 2026 | Jan 15, 2027 | ![Active](https://img.shields.io/badge/EOL-Active-16a34a) (31d left) | Feb 15, 2027 | ![EEOL Active](https://img.shields.io/badge/EEOL-Active-0284c7) (62d left) |
| 1.02.4000 | Nova OS 1.02.4000 | Supernova 7 | Nov 15, 2026 | Dec 15, 2026 | ![End of Life](https://img.shields.io/badge/EOL-End%20of%20Life-dc2626) (Ended Today) | Jan 15, 2027 | ![EEOL Active](https://img.shields.io/badge/EEOL-Active-0284c7) (31d left) |
| 1.02.4000.1 | Nova OS 1.02.4000.1 (Final .1) | Supernova 7.1 | Dec 15, 2026 | Jan 15, 2027 | ![Active](https://img.shields.io/badge/EOL-Active-16a34a) (31d left) | Feb 15, 2027 | ![EEOL Active](https://img.shields.io/badge/EEOL-Active-0284c7) (62d left) |
| 1.02.5000 | Nova OS 1.02.5000 LTS | Supernova 8 (LTS) | Nov 20, 2026 | Nov 20, 2027 | ![Active](https://img.shields.io/badge/EOL-Active-16a34a) (340d left) | Dec 20, 2027 | ![EEOL Active](https://img.shields.io/badge/EEOL-Active-0284c7) (370d left) |
| 1.02.5000.1 | Nova OS 1.02.5000.1 LTS | Supernova 8.1 (LTS) | Dec 13, 2026 | Dec 13, 2027 | ![Active](https://img.shields.io/badge/EOL-Active-16a34a) (363d left) | Jan 13, 2028 | ![EEOL Active](https://img.shields.io/badge/EEOL-Active-0284c7) (394d left) |
| 1.03.0000 | Nova OS 1.03.0000 | Hypernova 1 | Nov 20, 2026 | Dec 20, 2026 | ![Active](https://img.shields.io/badge/EOL-Active-16a34a) (5d left) | Jan 20, 2027 | ![EEOL Active](https://img.shields.io/badge/EEOL-Active-0284c7) (36d left) |
| 1.03.1000 | Nova OS 1.03.1000 | Hypernova 2 | Nov 21, 2026 | Dec 21, 2026 | ![Active](https://img.shields.io/badge/EOL-Active-16a34a) (6d left) | Jan 21, 2027 | ![EEOL Active](https://img.shields.io/badge/EEOL-Active-0284c7) (37d left) |
| 1.03.2000 | Nova OS 1.03.2000 | Hypernova 3 | Nov 21, 2026 | Dec 21, 2026 | ![Active](https://img.shields.io/badge/EOL-Active-16a34a) (6d left) | Jan 21, 2027 | ![EEOL Active](https://img.shields.io/badge/EEOL-Active-0284c7) (37d left) |
| 1.03.3000 | Nova OS 1.03.3000 | Hypernova 4 | Nov 21, 2026 | Dec 21, 2026 | ![Active](https://img.shields.io/badge/EOL-Active-16a34a) (6d left) | Jan 21, 2027 | ![EEOL Active](https://img.shields.io/badge/EEOL-Active-0284c7) (37d left) |
| 1.03.4000 | Nova OS 1.03.4000 | Hypernova 5 | Nov 21, 2026 | Dec 21, 2026 | ![Active](https://img.shields.io/badge/EOL-Active-16a34a) (6d left) | Jan 21, 2027 | ![EEOL Active](https://img.shields.io/badge/EEOL-Active-0284c7) (37d left) |
| 1.03.5000 | Nova OS 1.03.5000 LTS | Hypernova 6 (LTS) | Nov 21, 2026 | Nov 21, 2027 | ![Active](https://img.shields.io/badge/EOL-Active-16a34a) (341d left) | Dec 21, 2027 | ![EEOL Active](https://img.shields.io/badge/EEOL-Active-0284c7) (371d left) |
| 1.03.5000.1 | Nova OS 1.03.5000.1 LTS | Hypernova 6.1 (Frozen LTS) | Dec 5, 2026 | Dec 5, 2027 | ![Active](https://img.shields.io/badge/EOL-Active-16a34a) (355d left) | Jan 5, 2028 | ![EEOL Active](https://img.shields.io/badge/EEOL-Active-0284c7) (386d left) |
| **1.03.5000.2** | **Nova OS 1.03.5000.2 LTS** | **Hypernova 6.2 (Bugfix LTS)** | **Dec 6, 2026** | **Dec 6, 2027** | ![Active](https://img.shields.io/badge/EOL-Active-16a34a) (356d left) | **Jan 6, 2028** | ![EEOL Active](https://img.shields.io/badge/EEOL-Active-0284c7) (387d left) |
| 2.00.27000 | Nova OS 2.00 Beta 1 | Polaris 1 | Nov 21, 2026 | Dec 21, 2026 | ![Active](https://img.shields.io/badge/EOL-Active-16a34a) (6d left) | Jan 21, 2027 | ![EEOL Active](https://img.shields.io/badge/EEOL-Active-0284c7) (37d left) |
| 2.00.27100 | Nova OS 2.00 Beta 2 | Polaris 2 | Nov 21, 2026 | Dec 21, 2026 | ![Active](https://img.shields.io/badge/EOL-Active-16a34a) (6d left) | Jan 21, 2027 | ![EEOL Active](https://img.shields.io/badge/EEOL-Active-0284c7) (37d left) |
| 2.00.27200 | Nova OS 2.00 Beta 3 | Polaris 3 | Nov 21, 2026 | Dec 21, 2026 | ![Active](https://img.shields.io/badge/EOL-Active-16a34a) (6d left) | Jan 21, 2027 | ![EEOL Active](https://img.shields.io/badge/EEOL-Active-0284c7) (37d left) |
| 2.00.27300 | Nova OS 2.00 Beta 4 | Polaris 4 | Nov 22, 2026 | Dec 22, 2026 | ![Active](https://img.shields.io/badge/EOL-Active-16a34a) (7d left) | Jan 22, 2027 | ![EEOL Active](https://img.shields.io/badge/EEOL-Active-0284c7) (38d left) |
| 2.00.27400 | Nova OS 2.00 Beta 5 | Polaris 5 | Nov 25, 2026 | Dec 25, 2026 | ![Active](https://img.shields.io/badge/EOL-Active-16a34a) (10d left) | Jan 25, 2027 | ![EEOL Active](https://img.shields.io/badge/EEOL-Active-0284c7) (41d left) |
| 2.00.27500 | Nova OS 2.00 Beta 6 | Polaris 6 | Nov 30, 2026 | Dec 30, 2026 | ![Active](https://img.shields.io/badge/EOL-Active-16a34a) (15d left) | Jan 30, 2027 | ![EEOL Active](https://img.shields.io/badge/EEOL-Active-0284c7) (46d left) |
| 2.00.27600 | Nova OS 2.00 Beta 7 (64-bit & 32-bit) | Polaris 7 | Dec 6, 2026 | Jan 6, 2027 | ![Active](https://img.shields.io/badge/EOL-Active-16a34a) (22d left) | Feb 6, 2027 | ![EEOL Active](https://img.shields.io/badge/EEOL-Active-0284c7) (53d left) |
| 2.00.27700 | Nova OS 2.00 Beta 8 (64-bit & 32-bit) | Polaris 8 | Dec 8, 2026 | Jan 8, 2027 | ![Active](https://img.shields.io/badge/EOL-Active-16a34a) (24d left) | Feb 8, 2027 | ![EEOL Active](https://img.shields.io/badge/EEOL-Active-0284c7) (55d left) |
| 2.00.27800 | Nova OS 2.00 Beta 9 (64-bit & 32-bit) | Polaris 9 | Dec 10, 2026 | Jan 10, 2027 | ![Active](https://img.shields.io/badge/EOL-Active-16a34a) (26d left) | Feb 10, 2027 | ![EEOL Active](https://img.shields.io/badge/EEOL-Active-0284c7) (57d left) |
| **2.00.27900** | **Nova OS 2.00 Final Beta (Beta 10)** | **Polaris 10 (Final Beta)** | **Dec 13, 2026** | **Jan 13, 2027** | ![Active](https://img.shields.io/badge/EOL-Active-16a34a) (29d left) | **Feb 13, 2027** | ![EEOL Active](https://img.shields.io/badge/EEOL-Active-0284c7) (60d left) |
| **2.00.28000** | **Nova OS 2.00 (RTM)** | **Polaris RTM** | **Dec 13, 2026** | **Jan 13, 2027** | ![Active](https://img.shields.io/badge/EOL-Active-16a34a) (29d left) | **Feb 13, 2027** | ![EEOL Active](https://img.shields.io/badge/EEOL-Active-0284c7) (60d left) |
| **2.00.28000.1** | **Nova OS 2.00.1 (Weekly Security & Feature Update)** | **Polaris 2.00.1 (30 MB OTA)** | **Dec 20, 2026** | **Jan 20, 2027** | ![Active](https://img.shields.io/badge/EOL-Active-16a34a) (36d left) | **Feb 20, 2027** | ![EEOL Active](https://img.shields.io/badge/EEOL-Active-0284c7) (67d left) |

---

## Tutorials

### 1. Self-Hosted Server Tutorial (`NovaServer.exe` — Keep EEOL Nova OS Alive)

When a Nova OS version reaches **EEOL**, official servers & internet access are shut off. You can keep legacy EEOL builds alive by hosting your own local server with **`NovaServer.exe`** (included in [NovaOS_2.00_28000_Release](https://github.com/aidaninvents/Nova-OS/releases/tag/NovaOS_2.00_28000_Release) alongside `NovaServer_EEOL_Tutorial.mp4` and in `release_27500/`).

> **Supported Versions (Right Now):** `1.00.0000`, `1.00.0000.1`, `1.00.0000.2`, `1.01.0000`, `1.01.0000.1`, `1.01.0000.2`, `1.02.0000`, `1.02.0000.1`, `1.02.0000.2`, `1.02.1000`–`1.02.5000`, and `1.02.1000.1`–`1.02.5000.1`.

1. **Prepare a Genuine Nova OS `.iso`**: Have any genuine Nova OS `.iso` file ready on your Windows host PC (`NovaServer.exe` verifies the ISO9660 Volume ID starts with `NOVA` and rejects non-Nova ISOs).
2. **Start `NovaServer.exe`**:
   ```powershell
   .\NovaServer.exe "C:\path\to\NovaOS-2.00-28000-x64-EN.iso" 8099
   ```
   It verifies the ISO and starts serving `/updates.json`, `/notifications.json`, `/catalog.json`, and `/novaos.iso` on port `8099`.
3. **Connect Your EEOL Nova OS PC (`1.00.0000`–`1.02.5000.1`)**:
   - **On Authentic OG `1.0x` Builds (`nova>` Terminal / Update Modal)**:
     - Type `connect` (or `novaserver`) in the `nova>` Terminal, **OR** type `update` / click **Update Now** and press **`S`** (**`[S] NovaServer`**).
   - **On `C:\SYSTEM\CUSTOM_SERVER.INI`-enabled Builds**:
     - Open **Settings → Update** and click **Connect NovaServer (10.0.2.2)**, or run in Terminal:
       - **VirtualBox / QEMU (NAT)**: `write C:\SYSTEM\CUSTOM_SERVER.INI http://10.0.2.2:8099`
       - **Real Hardware (LAN, e.g. HP 15-fd0xxx)**: `write C:\SYSTEM\CUSTOM_SERVER.INI http://<HOST_PC_IP>:8099`

### 2. Installing or Booting Nova OS (Windows, Linux & Real Hardware)
- **Windows (`setup.exe`)**: Run `setup.exe` from the [GitHub Release](https://github.com/aidaninvents/Nova-OS/releases/tag/NovaOS_2.00_28000_Release) to launch VirtualBox or open the ISO folder for flashing to USB with Rufus/Ventoy.
- **Linux (`novaos-2.00-28000_amd64.deb`)**: Install the `.deb` package (`sudo dpkg -i novaos-2.00-28000_amd64.deb`) or boot the ISO directly in QEMU/VirtualBox.
- **VirtualBox**: Attach `NovaOS-2.00-28000-x64-EN.iso` (or `x86-32bit-EN.iso` / `NovaOS-1.02.3000.1.iso`), set Network to **NAT**, and boot.

### 3. Reviving App Shop & Checking EOL Status on `1.x`
- Check your build's EOL status in Terminal: `eol` (or `eol -status`).
- Re-enable App Shop after a `1.x` build reaches EOL:
  ```text
  open "appshop.nosp" - revive
  ```
