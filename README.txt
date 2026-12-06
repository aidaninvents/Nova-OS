NovaOS Pure Bare-Metal x86_64 Builds (1.03.5000.2 Bugfix LTS & 2.00 Beta 6 Build 27500)
================================================================================

1. Building All Kernels & Hybrid BIOS+UEFI ISOs (WSL Ubuntu):
   cd /mnt/c/Users/aidan/Downloads/NovaOS_fixed/NovaOS_fixed/novaos_scratch
   bash tools/build_27500_isos.sh

   Outputs in release_27500/:
   - NovaOS-1.03.5000.2-EN.iso / MultiLang.iso (1.03.5000.1 frozen)
   - NovaOS-2.00-Beta6-27500-MultiLang.iso / EN / ES / IT
   - Chrome.NOSP, NovaOS-Patch-KB202612-P5-ChromeES2023.NOSP, *-Patch.zip
   - NovaOS-WiFi-Drivers-Floppy.img, USB.img, USB.vdi, Pack.iso

2. Building Update Server Repo & Running Host Media/Browser Relay:
   python3 tools/build_nosp27500_repo.py /tmp/nosp_repo_27500
   python3 tools/nova_media_relay.py   # listens on port 8095 for 720x405 HD YouTube & live web

3. New Features (Dec 2026 P5 / 1.03.5000.2 Bugfix):
   - Bare-Metal Chrome.NOSP upgraded to QuickJS 0.8.0 (ES2023), DejaVu TrueType fonts, NanoSVG vectors, STB PNG/JPEG/GIF, rounded borders & CSS3 gradients
   - Bilinear alpha preservation in kernel image scaler + quote-aware HTML tag parser + 1.00+ server update coverage
   - Nova Aero (Glossy Transparent Glass) toggle in Settings -> Personalization
   - Time & Date Settings (12h/24h, seconds/date toggles, time zones, +/- clock & calendar adjust)
   - 1-Week Regular EOL notification alert with RTC calendar check + "Update Now?" button
   - EOL cutoff: final security update (.1 Update+Notifications for 1.00-1.02.5000) & App Shop closes; Console override: open "appshop.nosp" - revive
   - Daily Green/Red support status badges in README.md updated via GitHub Actions
   - Multi-Beta update selector (Beta 2 27100 .. Beta 6 27500) & 1.03.5000.1 -> 1.03.5000.2 bugfix upgrade path
