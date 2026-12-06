NovaOS Pure Bare-Metal x86_64 Builds (1.03.5000.1 LTS & 2.00 Beta 6 Build 27500)
================================================================================

1. Building All Kernels & Hybrid BIOS+UEFI ISOs (WSL Ubuntu):
   cd /mnt/c/Users/aidan/Downloads/NovaOS_fixed/NovaOS_fixed/novaos_scratch
   bash tools/build_27500_isos.sh

   Outputs in release_27500/:
   - NovaOS-1.03.5000.1-EN.iso / MultiLang.iso
   - NovaOS-2.00-Beta6-27500-MultiLang.iso / EN / ES / IT
   - Chrome.NOSP, NovaOS-Patch-KB202612-P4-Chrome131.NOSP, *-Patch.zip
   - NovaOS-WiFi-Drivers-Floppy.img, USB.img, USB.vdi, Pack.iso

2. Building Update Server Repo & Running Host Media/Browser Relay:
   python3 tools/build_nosp27500_repo.py /tmp/nosp_repo_27500
   python3 tools/nova_media_relay.py   # listens on port 8095 for 720x405 HD YouTube & live web

3. New Features (Dec 2026 P4):
   - Nova Aero (Glossy Transparent Glass) toggle in Settings -> Personalization
   - Time & Date Settings (12h/24h, seconds/date toggles, time zones, +/- clock & calendar adjust)
   - Chrome 131 (.NOSP) embedded Duktape 2.7.0 JavaScript engine + Chromium Live Web
   - 1-Week Regular EOL notification alert with RTC calendar check + "Update Now?" button
   - EOL cutoff: final security update (.1 Update+Notifications for 1.00-1.02.5000) & App Shop closes; Console override: open "appshop.nosp" - revive
   - Daily Green/Red support status badges in README.md updated via GitHub Actions
   - Nova Chrome 131 (.NOSP) full-video HD streaming + Chromium Live Web + native X/Y DOM layout
   - Multi-Beta update selector (Beta 2 27100 .. Beta 6 27500) directly from 1.03.5000.1
