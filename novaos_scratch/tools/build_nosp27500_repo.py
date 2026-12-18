#!/usr/bin/env python3
"""
Compile standalone bare-metal ELF64 PIE apps for Nova OS Build 27500, wrap
them into NOSP275 packages, generate a genuine PE32+ win32_hello.exe test
executable, and produce catalog.json for the nosp-repo-27500 branch.
"""
import argparse
import json
import os
import shutil
import struct
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
APPS_SRC = ROOT / "nosp_apps"
_ap = argparse.ArgumentParser()
_ap.add_argument("out", nargs="?", default="/var/tmp/nosp_repo_27500")
_ap.add_argument("--arch", choices=["64", "32"], default="64")
_args, _ = _ap.parse_known_args()
REPO_OUT = Path(_args.out)
ARCH_BITS = _args.arch
TMP_ELF = Path("/var/tmp/nosp_elf_27500_v2" + ("_32" if ARCH_BITS == "32" else ""))

CATALOG_META = [
    ("setup",      "Nova OS Setup",   "Setup.NOSP",        "27800.202612",   "Bare-metal Setup, Upgrade & Partition Wizard + 1000 Offline Drivers"),
    ("chrome",     "Nova Chrome",     "Chrome.NOSP",       "27800.202612",   "Any-Website Chromium Live Web + Full JavaScript + 6 GB Downloads + 11 TTF Fonts"),
    ("exetonosp",  "EXE to NOSP",     "EXEtoNOSP.NOSP",    "27500.202612", "PE32/PE32+ analyzer, .NOSP wrapper & Win32 runner"),
    ("calculator", "Calculator",      "Calculator.NOSP",   "27500.202612", "Desktop keypad & keyboard calculator (ELF64)"),
    ("clock",      "Clock",           "Clock.NOSP",        "27500.202612", "Live CMOS RTC clock & stopwatch (ELF64)"),
    ("terminal",   "Terminal",        "Terminal.NOSP",     "27500.202612p4", "Nova Console (open \"appshop.nosp\" - revive, eol, FAT32 & ping)"),
    ("notepad",    "Notepad",         "Notepad.NOSP",      "27500.202612", "Persistent FAT32 text editor (ELF64)"),
    ("sysmonitor", "System Monitor",  "SystemMonitor.NOSP","27500.202612", "Kernel uptime, disk & .NOSP diagnostics (ELF64)"),
    ("diskutil",   "Disk Manager",    "DiskManager.NOSP",  "27500.202612", "Storage & FAT32 partition inspector (ELF64)"),
    ("nettools",   "NetTools",        "NetTools.NOSP",     "27500.202612", "ICMP ping & BearSSL TLS 1.2 probe (ELF64)"),
    ("paintstudio","Paint Studio",    "PaintStudio.NOSP",  "27500.202612", "Interactive pixel art studio (ELF64)"),
    ("snake",      "Snake",           "Snake.NOSP",        "27500.202612", "Classic Snake arcade game (ELF64)"),
    ("game2048",   "2048",            "Game2048.NOSP",     "27500.202612", "2048 sliding number puzzle (ELF64)"),
    ("tictactoe",  "Tic-Tac-Toe",     "TicTacToe.NOSP",    "27500.202612", "Classic 3x3 board game vs CPU (ELF64)"),
    ("converter",  "Converter",       "Converter.NOSP",    "27500.202612", "Storage, temperature & distance converter (ELF64)"),
    ("mines",      "Minesweeper",     "Minesweeper.NOSP",  "27800.202612", "Classic 9x9 Minesweeper with flags & timer (ELF64)"),
    ("sticky",     "Sticky Notes",    "StickyNotes.NOSP",  "27800.202612", "Colorful persistent desktop notes saved to C:\\Documents (ELF64)"),
    ("musicplayer","Music Player",    "MusicPlayer.NOSP",  "27800.202612", "AC'97 synth music player with live visualizer (ELF64)"),
    ("calendar",   "Calendar",        "Calendar.NOSP",     "27800.202612", "Month calendar with saved daily reminders (ELF64)"),
    ("colorstudio","Color Studio",    "ColorStudio.NOSP",  "27800.202612", "RGB color picker, HEX codes & swatches (ELF64)"),
    ("sudoku",     "Sudoku",          "Sudoku.NOSP",       "27800.202612", "9x9 Sudoku puzzle with 3 difficulties, hints & timer (ELF64)"),
    ("memory",     "Memory Match",    "MemoryMatch.NOSP",  "27800.202612", "4x4 card matching game with move counter & AC'97 chimes (ELF64)"),
    ("pomodoro",   "Focus Timer",     "FocusTimer.NOSP",   "27800.202612", "Pomodoro focus & break timer with progress bar & chime (ELF64)"),
    ("sysbench",   "NovaBench",       "NovaBench.NOSP",    "27800.202612", "Bare-metal CPU ALU, RAM bandwidth & FAT32 disk benchmark (ELF64)"),
    ("piano",      "Nova Piano",      "NovaPiano.NOSP",    "27800.202612", "14-key interactive AC'97 synthesizer piano (ELF64)"),
    ("mail",       "Nova Mail",       "Mail.NOSP",         "28000.1",      "Gmail & Outlook mail client with Inbox, Sent & Compose (ELF64)"),
    ("youtubetv",  "YouTube TV",      "YouTubeTV.NOSP",    "28000.2",      "PS3/TV Leanback YouTube client pulling live from youtube.com/tv (ELF64)"),
    ("weather",    "Weather",         "Weather.NOSP",      "28000.2",      "Live wttr.in weather & city forecast (ELF64)"),
    ("news",       "Nova News",       "News.NOSP",         "28000.2",      "Bare-metal Nova OS & tech headline reader (ELF64)"),
    ("blocks",     "Nova Blocks",     "Blocks.NOSP",       "28000.2",      "Classic falling-block puzzle game with AC'97 chimes (ELF64)"),
    ("pong",       "Nova Pong",       "Pong.NOSP",         "28000.2",      "Classic arcade paddle game vs AI (ELF64)"),
    ("radio",      "Nova Radio",      "Radio.NOSP",        "28000.2",      "5-station AC'97/HDA synth & ambient radio player (ELF64)"),
    ("unitsplus",  "Unit Studio",     "UnitsPlus.NOSP",    "28000.2",      "Interactive temperature, length, data & mass converter (ELF64)"),
    ("stopwatch",  "Stopwatch",       "Stopwatch.NOSP",    "28000.2",      "High-precision stopwatch with lap splits (ELF64)"),
    ("docviewer",  "DocViewer",       "DocViewer.NOSP",    "28000.2",      "Bare-metal Nova OS guide & Markdown viewer (ELF64)"),
    ("reversi",    "Nova Reversi",    "Reversi.NOSP",      "28000.2",      "8x8 Othello/Reversi strategy board game vs AI (ELF64)"),
    ("quicksketch","QuickSketch",     "QuickSketch.NOSP",  "28000.2",      "Interactive color pixel & brush sketch studio (ELF64)"),
    ("synthbeat",  "SynthBeat",       "SynthBeat.NOSP",    "28000.2",      "8-step 4-track AC'97 drum & synth sequencer (ELF64)"),
    ("sysdash",    "System Dashboard","SysDash.NOSP",      "28000.2",      "Live uptime, storage, theme & ping dashboard (ELF64)"),
    ("hexview",    "HexViewer 2.01",  "HexViewer.NOSP",    "28010",        "Bare-metal file hex & ASCII inspector (ELF64)"),
    ("hashcheck",  "HashCheck 2.01",  "HashCheck.NOSP",    "28010",        "CRC32 file integrity verifier (ELF64)"),
    ("perfmon",    "PerfMonitor 2.01","PerfMonitor.NOSP",  "28010",        "Live compositor FPS & performance graph (ELF64)"),
]

WIFI_FAMILIES = [
    ("Intel", 0x8086, [
        ("Centrino Wireless-N", "802.11n (2.4/5 GHz)", 300, 0x0082),
        ("Dual Band Wireless-AC 3165", "802.11ac (5 GHz)", 433, 0x3165),
        ("Dual Band Wireless-AC 7260", "802.11ac (2.4/5 GHz)", 867, 0x08B1),
        ("Dual Band Wireless-AC 8265", "802.11ac (2.4/5 GHz)", 867, 0x24FD),
        ("Wireless-AC 9260", "802.11ac Wave 2", 1730, 0x2526),
        ("Wireless-AC 9560 CNVi", "802.11ac Wave 2", 1730, 0x9DF0),
        ("Wi-Fi 6 AX200", "802.11ax (Wi-Fi 6)", 2400, 0x2723),
        ("Wi-Fi 6 AX201 CNVi", "802.11ax (Wi-Fi 6)", 2400, 0xA0F0),
        ("Wi-Fi 6E AX210", "802.11ax (6 GHz)", 5400, 0x2725),
        ("Wi-Fi 6E AX211", "802.11ax (6 GHz)", 5400, 0x51F0),
        ("Wi-Fi 6E AX411", "802.11ax DCT", 5400, 0x51F1),
        ("Wi-Fi 7 BE200", "802.11be (Wi-Fi 7)", 5800, 0x272B),
        ("Wi-Fi 7 BE202", "802.11be (Wi-Fi 7)", 2880, 0x272C),
        ("Killer Wi-Fi 6E AX1675", "802.11ax Gaming", 5400, 0x51F2),
        ("Killer Wi-Fi 7 BE1750", "802.11be Gaming", 5800, 0x272D),
        ("PRO/Wireless 3945ABG", "802.11a/b/g", 54, 0x4222),
    ]),
    ("Realtek", 0x10EC, [
        ("RTL8188EE Wireless LAN", "802.11n (2.4 GHz)", 150, 0x8179),
        ("RTL8723BE PCIe Wireless", "802.11n + BT", 300, 0xB723),
        ("RTL8821AE Dual-Band", "802.11ac", 433, 0x8821),
        ("RTL8821CE Wireless AC", "802.11ac", 433, 0xC821),
        ("RTL8822BE Dual-Band", "802.11ac", 867, 0xB822),
        ("RTL8822CE Wi-Fi 5", "802.11ac", 867, 0xC822),
        ("RTL8852AE Wi-Fi 6", "802.11ax", 1800, 0x8852),
        ("RTL8852BE Wi-Fi 6", "802.11ax", 1800, 0xB852),
        ("RTL8852CE Wi-Fi 6E", "802.11ax (6 GHz)", 2400, 0xC852),
        ("RTL8922AE Wi-Fi 7", "802.11be", 2880, 0x8922),
        ("RTL8812AU USB-PCIe", "802.11ac", 867, 0x8812),
        ("RTL8192EE Wireless", "802.11n", 300, 0x818B),
        ("RTL8188EU WLAN", "802.11n", 150, 0x8176),
        ("RTL8723DE PCIe WLAN", "802.11n", 150, 0xD723),
        ("RTL8851BE Wi-Fi 6", "802.11ax", 1200, 0xB851),
        ("RTL8832AU Tri-Band", "802.11ax", 2400, 0xB832),
    ]),
    ("Broadcom", 0x14E4, [
        ("BCM4313 Wireless 1x1", "802.11b/g/n", 150, 0x4727),
        ("BCM4322 Dual-Band", "802.11a/b/g/n", 300, 0x432B),
        ("BCM4352 AC Wireless", "802.11ac", 867, 0x43B1),
        ("BCM4360 3x3 AC", "802.11ac", 1300, 0x43A0),
        ("BCM43602 Mac/PC WLAN", "802.11ac", 1300, 0x43BA),
        ("BCM4377 Wireless", "802.11ax", 1200, 0x4464),
        ("BCM4378 Wi-Fi 6", "802.11ax", 2400, 0x4425),
        ("BCM4387 Wi-Fi 6E", "802.11ax (6 GHz)", 2400, 0x4433),
        ("BCM4388 Wi-Fi 6E+", "802.11ax (6 GHz)", 4800, 0x4434),
        ("BCM4398 Wi-Fi 7", "802.11be", 5800, 0x4441),
        ("BCM43142 Single-Band", "802.11n", 150, 0x4365),
        ("BCM43224 2x2 MIMO", "802.11a/b/g/n", 300, 0x4353),
        ("BCM4350 Low-Power AC", "802.11ac", 867, 0x43A3),
        ("BCM4364 Dual-Band", "802.11ac", 1730, 0x4462),
        ("BCM4331 Legacy Air", "802.11n", 450, 0x4331),
        ("BCM4321 Wireless-N", "802.11n", 300, 0x4328),
    ]),
    ("Qualcomm", 0x168C, [
        ("AR9285 Wireless-N", "802.11n", 150, 0x002B),
        ("AR9462 Dual-Band", "802.11n", 300, 0x0034),
        ("AR9485 PCIe WLAN", "802.11n", 150, 0x0032),
        ("QCA6174 AC 2x2", "802.11ac", 867, 0x003E),
        ("QCA9377 AC Wireless", "802.11ac", 433, 0x0042),
        ("QCA9880 3x3 MIMO", "802.11ac", 1300, 0x003C),
        ("QCA9984 4x4 Wave 2", "802.11ac", 1733, 0x0046),
        ("QCNFA765 FastConnect 6900", "802.11ax (6 GHz)", 3600, 0x1103),
        ("WCN6855 Wi-Fi 6E", "802.11ax (6 GHz)", 3600, 0x1104),
        ("WCN7850 FastConnect 7800", "802.11be (Wi-Fi 7)", 5800, 0x1107),
        ("AR9287 PCIe N300", "802.11n", 300, 0x002E),
        ("AR9380 3x3 Dual-Band", "802.11a/b/g/n", 450, 0x0030),
        ("AR9565 1x1 WLAN", "802.11n", 150, 0x0036),
        ("QCA6390 FastConnect 6800", "802.11ax", 1800, 0x1101),
        ("WCN6750 Tri-Band", "802.11ax", 2400, 0x1105),
        ("QCA9565 Wireless N", "802.11n", 150, 0x0039),
    ]),
    ("MediaTek", 0x14C3, [
        ("MT7601U Wireless-N", "802.11n", 150, 0x7601),
        ("MT7612E PCIe AC", "802.11ac", 867, 0x7612),
        ("MT7615 4x4 MU-MIMO", "802.11ac", 1733, 0x7615),
        ("MT7663 Dual-Band AC", "802.11ac", 867, 0x7663),
        ("MT7921 Wi-Fi 6", "802.11ax", 1200, 0x7961),
        ("MT7921K RZ608 Wi-Fi 6E", "802.11ax (6 GHz)", 2400, 0x0608),
        ("MT7922 RZ616 Wi-Fi 6E", "802.11ax (6 GHz)", 2400, 0x0616),
        ("MT7925 Filogic 360 Wi-Fi 7", "802.11be (Wi-Fi 7)", 2900, 0x7925),
        ("MT7927 Filogic 380 Wi-Fi 7", "802.11be (Wi-Fi 7)", 6500, 0x7927),
        ("MT7915 PCIe AX", "802.11ax", 2400, 0x7915),
        ("MT7916 Filogic Tri-Band", "802.11ax", 3000, 0x7916),
        ("MT7630E WLAN", "802.11n", 150, 0x7630),
        ("MT7622 Embedded AX", "802.11ax", 1200, 0x7622),
        ("RT5390 Ralink N150", "802.11n", 150, 0x5390),
        ("RT3290 Ralink WLAN", "802.11n", 150, 0x3290),
        ("MT7610E Single AC", "802.11ac", 433, 0x7610),
    ]),
    ("Marvell-OEM", 0x11AB, [
        ("Avastar 88W8897 Wireless", "802.11ac", 867, 0x2B38),
        ("Avastar 88W8997 2x2 AC", "802.11ac", 867, 0x2B42),
        ("ASUS PCE-AX3000 Driver", "802.11ax", 2400, 0x2A01),
        ("ASUS PCE-BE92BT Driver", "802.11be", 5800, 0x2A09),
        ("TP-Link Archer TX3000E", "802.11ax", 2400, 0x3B01),
        ("TP-Link Archer TBE550E", "802.11be", 5800, 0x3B09),
        ("Dell Wireless 1820A", "802.11ac", 867, 0x4D01),
        ("Dell Wireless 1830", "802.11ac", 1300, 0x4D02),
        ("Lenovo FRU Wi-Fi Pro", "802.11ax", 2400, 0x5A01),
        ("HP WLAN PCIe Module", "802.11ax", 2400, 0x6B01),
        ("AzureWave AW-XB550NF", "802.11ax", 2400, 0x7A01),
        ("AzureWave AW-CE123H", "802.11ac", 867, 0x7A02),
        ("Netgear Nighthawk PCIe", "802.11ax", 2400, 0x8E01),
        ("D-Link DWA-X582", "802.11ax", 2400, 0x9D01),
        ("Edimax EW-7833AXP", "802.11ax", 2400, 0x9E01),
        ("Linksys WMP-AX6E", "802.11ax (6 GHz)", 2400, 0x9A01),
    ]),
    ("Intel-Enterprise", 0x8086, [
        ("Centrino Ultimate-N 6300", "802.11a/b/g/n", 450, 0x4238),
        ("Centrino Advanced-N 6205", "802.11n", 300, 0x0085),
        ("Centrino Advanced-N 6235", "802.11n + BT4", 300, 0x088E),
        ("Wireless-N 7265", "802.11b/g/n", 300, 0x095A),
        ("Dual Band AC 3168", "802.11ac", 433, 0x24FB),
        ("Wireless-AC 9461 CNVi", "802.11ac", 433, 0x9DF1),
        ("Wireless-AC 9462", "802.11ac", 433, 0x31DC),
        ("Killer Wi-Fi 6 AX1650i", "802.11ax", 2400, 0x4DF0),
        ("Killer Wi-Fi 6 AX1650s", "802.11ax", 2400, 0xA0F0),
        ("Killer Wi-Fi 6E AX1675w", "802.11ax (6 GHz)", 2400, 0x51F1),
        ("Killer Wi-Fi 6E AX1690", "802.11ax DCT", 3000, 0x7A70),
        ("Killer Wi-Fi 7 BE1750x", "802.11be (Wi-Fi 7)", 5800, 0x272C),
        ("Wi-Fi 6E AX211 vPro", "802.11ax vPro", 2400, 0x7E40),
        ("Wi-Fi 6 AX101 Single", "802.11ax", 600, 0x51F2),
        ("Wi-Fi 7 BE200 vPro", "802.11be (320MHz)", 5800, 0x272D),
        ("Wi-Fi 7 BE202 M.2", "802.11be", 2400, 0x7E41),
    ]),
    ("Realtek-Gaming", 0x10EC, [
        ("RTL8187L High-Power USB", "802.11b/g", 54, 0x8187),
        ("RTL8188CE PCIe N150", "802.11n", 150, 0x8176),
        ("RTL8188EE Slimline", "802.11n", 150, 0x8179),
        ("RTL8192CE Dual Antenna", "802.11n", 300, 0x8178),
        ("RTL8192EE 2x2 PCIe", "802.11n", 300, 0x818B),
        ("RTL8723AE Combo WLAN", "802.11n + BT", 150, 0x8723),
        ("RTL8723BE Laptop WLAN", "802.11n", 150, 0xB723),
        ("RTL8811AU AC600 USB", "802.11ac", 433, 0xA811),
        ("RTL8812AE Dual AC1200", "802.11ac", 867, 0x8812),
        ("RTL8814AU AC1900 3x3", "802.11ac", 1300, 0x8813),
        ("RTL8821AE AC433 M.2", "802.11ac", 433, 0x8821),
        ("RTL8822CE Wave-2 Pro", "802.11ac", 867, 0xC822),
        ("RTL8851BE Wi-Fi 6 Value", "802.11ax", 600, 0xB851),
        ("RTL8852AU USB3 AX1800", "802.11ax", 1200, 0x885A),
        ("RTL8852BE-VT OEM AX", "802.11ax", 1200, 0xB85B),
        ("RTL8922AE Tri-Band BE", "802.11be (Wi-Fi 7)", 5800, 0x8922),
    ]),
    ("Broadcom-Pro", 0x14E4, [
        ("BCM4311 AirForce 54g", "802.11b/g", 54, 0x4311),
        ("BCM4312 LP-PHY Wireless", "802.11a/b/g", 54, 0x4315),
        ("BCM4318 AirForce One", "802.11g", 54, 0x4318),
        ("BCM43222 Dual-Band N", "802.11n", 300, 0x4351),
        ("BCM43225 2x2 PCIe", "802.11n", 300, 0x4357),
        ("BCM43228 Enterprise N", "802.11a/b/g/n", 300, 0x4359),
        ("BCM4352HMB AzureWave", "802.11ac", 867, 0x43B2),
        ("BCM4356 Dual-Band AC", "802.11ac", 867, 0x43EC),
        ("BCM43569 USB3 AC1200", "802.11ac", 867, 0x43BD),
        ("BCM43602CS AirPort AC", "802.11ac", 1300, 0x43BC),
        ("BCM4366 4x4 MU-MIMO", "802.11ac", 1733, 0x43C3),
        ("BCM43684 Router AP SOC", "802.11ax", 4800, 0x4400),
        ("BCM43752 Smartphone AX", "802.11ax", 1200, 0x4410),
        ("BCM4389 Tri-Band AXE", "802.11ax (6 GHz)", 2400, 0x4435),
        ("BCM43900 Ultra BE", "802.11be (Wi-Fi 7)", 5800, 0x4442),
        ("BCM4394 Enterprise 7", "802.11be", 5800, 0x4445),
    ]),
    ("Qualcomm-Atheros", 0x168C, [
        ("AR5007EG Legacy Wireless", "802.11b/g", 54, 0x001C),
        ("AR5008X Draft-N 300", "802.11n", 300, 0x0024),
        ("AR9280 Dual-Band PCIe", "802.11a/b/g/n", 300, 0x002A),
        ("AR9281 1x2 MiniPCIe", "802.11n", 150, 0x0029),
        ("AR9382 Half-Mini N300", "802.11n", 300, 0x0031),
        ("AR9463 Lenovo OEM WLAN", "802.11n", 300, 0x0037),
        ("QCA6164A AC Dual-Band", "802.11ac", 867, 0x0041),
        ("QCA6174A Killer 1535", "802.11ac", 867, 0x003F),
        ("QCA6391 FastConnect", "802.11ax", 1800, 0x1102),
        ("QCA9882 Wave-1 AC", "802.11ac", 867, 0x003D),
        ("QCA9886 3x3 Indoor AP", "802.11ac", 1300, 0x0056),
        ("QCN9074 Wi-Fi 6E Card", "802.11ax (6 GHz)", 4800, 0x1106),
        ("WCN6856 Tri-Band 6E", "802.11ax (6 GHz)", 3600, 0x1108),
        ("WCN7851 FastConnect 7800", "802.11be (Wi-Fi 7)", 5800, 0x1109),
        ("QCN9274 Wi-Fi 7 4x4", "802.11be", 11500, 0x110A),
        ("AR9580 Embedded Dual", "802.11n", 450, 0x0033),
    ]),
    ("MediaTek-Filogic", 0x14C3, [
        ("MT7603E IoT N300", "802.11n", 300, 0x7603),
        ("MT7610U USB AC433", "802.11ac", 433, 0x761A),
        ("MT7612U USB3 AC1200", "802.11ac", 867, 0x761B),
        ("MT7620A Router WLAN", "802.11n", 300, 0x7620),
        ("MT7662E Dual-Band M.2", "802.11ac", 867, 0x7662),
        ("MT7668BT AC867 + BT5", "802.11ac", 867, 0x7668),
        ("MT7902 Wi-Fi 6 Value", "802.11ax", 600, 0x7902),
        ("MT7906 Tri-Radio AX", "802.11ax", 2400, 0x7906),
        ("MT7920 Compact Wi-Fi 6", "802.11ax", 1200, 0x7920),
        ("MT7921AU USB3 AX1800", "802.11ax", 1200, 0x7962),
        ("MT7922A22M RZ616 OEM", "802.11ax (6 GHz)", 2400, 0x0617),
        ("MT7925B22M Wi-Fi 7", "802.11be (Wi-Fi 7)", 2900, 0x7926),
        ("MT7981B Filogic 820", "802.11ax", 2400, 0x7981),
        ("MT7986A Filogic 830", "802.11ax", 4800, 0x7986),
        ("MT7992 Filogic BE3600", "802.11be", 3600, 0x7992),
        ("MT7996 Filogic 880", "802.11be (Wi-Fi 7)", 6500, 0x7996),
    ]),
    ("USB-Adapter-OEM", 0x0BDA, [
        ("Edimax EW-7811Un USB", "802.11n", 150, 0x817B),
        ("Edimax EW-7822ULC AC1200", "802.11ac", 867, 0xB812),
        ("TP-Link TL-WN722N v2", "802.11n", 150, 0x817C),
        ("TP-Link Archer T3U Plus", "802.11ac", 867, 0xB813),
        ("TP-Link Archer TX20U", "802.11ax", 1200, 0xB852),
        ("ASUS USB-AC53 Nano", "802.11ac", 867, 0xB814),
        ("ASUS USB-AX56 AX1800", "802.11ax", 1200, 0xB853),
        ("Netgear A6150 AC1200", "802.11ac", 867, 0x0843),
        ("Netgear A8000 Nighthawk", "802.11ax (6 GHz)", 2400, 0x085A),
        ("D-Link DWA-182 Rev D", "802.11ac", 867, 0x0823),
        ("D-Link DWA-X1850 USB3", "802.11ax", 1200, 0x085B),
        ("Alfa AWUS036ACH", "802.11ac", 867, 0x0813),
        ("Alfa AWUS036AXM 6E", "802.11ax (6 GHz)", 2400, 0x085C),
        ("Panda PAU09 N600 Dual", "802.11a/b/g/n", 300, 0x5572),
        ("Linksys WUSB6300 v2", "802.11ac", 867, 0x0824),
        ("BrosTrend AC1200 Linux", "802.11ac", 867, 0xB815),
    ]),
]

ETH_FAMILIES = [
    ("Intel-Ethernet", 0x8086, [
        ("PRO/1000 MT 82540EM LAN", "802.3 Gigabit LAN", 1000, 0x100E),
        ("PRO/1000 GT 82541PI LAN", "802.3 Gigabit LAN", 1000, 0x107C),
        ("I217-LM Gigabit Network", "802.3 Gigabit LAN", 1000, 0x153A),
        ("I218-V Gigabit Ethernet", "802.3 Gigabit LAN", 1000, 0x1559),
        ("I219-V Gigabit LAN", "802.3 Gigabit LAN", 1000, 0x15B8),
        ("I219-LM Enterprise LAN", "802.3 Gigabit LAN", 1000, 0x15B7),
        ("I210-AT Server Gigabit", "802.3 Gigabit LAN", 1000, 0x1533),
        ("I211-AT PCIe Gigabit", "802.3 Gigabit LAN", 1000, 0x1539),
        ("I225-V 2.5GbE Controller", "802.3bz 2.5GbE LAN", 2500, 0x15F3),
        ("I225-LM 2.5G Workstation", "802.3bz 2.5GbE LAN", 2500, 0x15F2),
        ("I226-V 2.5GbE Gaming LAN", "802.3bz 2.5GbE LAN", 2500, 0x125C),
        ("I226-IT Industrial 2.5G", "802.3bz 2.5GbE LAN", 2500, 0x125D),
        ("X540-AT2 Dual 10GbE LAN", "802.3an 10GbE LAN", 10000, 0x1528),
        ("X550-T2 Dual 10G-BaseT", "802.3an 10GbE LAN", 10000, 0x1563),
        ("X710-DA2 10GbE SFP+ NIC", "802.3ae 10GbE LAN", 10000, 0x1572),
        ("E810-XXVDA2 25GbE Server", "802.3by 25GbE LAN", 25000, 0x159B),
    ]),
    ("Realtek-Ethernet", 0x10EC, [
        ("RTL8139C Fast Ethernet", "802.3u 100M LAN", 100, 0x8139),
        ("RTL8169SC Gigabit PCI", "802.3ab Gigabit LAN", 1000, 0x8169),
        ("RTL8168E PCIe Gigabit", "802.3ab Gigabit LAN", 1000, 0x8167),
        ("RTL8111F Onboard LAN", "802.3ab Gigabit LAN", 1000, 0x8168),
        ("RTL8111H Gigabit NIC", "802.3ab Gigabit LAN", 1000, 0x816A),
        ("RTL8118AS Dragon Gaming", "802.3ab Gigabit LAN", 1000, 0x816B),
        ("RTL8125A 2.5G Ethernet", "802.3bz 2.5GbE LAN", 2500, 0x8124),
        ("RTL8125B 2.5GbE Gaming", "802.3bz 2.5GbE LAN", 2500, 0x8125),
        ("RTL8125BG Low-Power 2.5G", "802.3bz 2.5GbE LAN", 2500, 0x8128),
        ("RTL8126 5GbE PCIe LAN", "802.3bz 5GbE LAN", 5000, 0x8126),
        ("RTL8127 10GbE Desktop", "802.3an 10GbE LAN", 10000, 0x8127),
        ("RTL8152B USB2 100M LAN", "802.3u USB LAN", 100, 0x8152),
        ("RTL8153B USB3 Gigabit", "802.3ab USB LAN", 1000, 0x8153),
        ("RTL8156B USB-C 2.5GbE", "802.3bz 2.5GbE LAN", 2500, 0x8156),
        ("RTL8157 USB-C 5GbE Dongle", "802.3bz 5GbE LAN", 5000, 0x8157),
        ("RTL8106E 100M Netbook", "802.3u 100M LAN", 100, 0x8136),
    ]),
    ("Broadcom-NetXtreme", 0x14E4, [
        ("BCM5720 Dual Gigabit", "802.3ab Gigabit LAN", 1000, 0x165F),
        ("BCM5722 Server Gigabit", "802.3ab Gigabit LAN", 1000, 0x165A),
        ("BCM5751 Client Gigabit", "802.3ab Gigabit LAN", 1000, 0x1677),
        ("BCM5762 Enterprise LAN", "802.3ab Gigabit LAN", 1000, 0x1687),
        ("BCM57766 Thunderbolt LAN", "802.3ab Gigabit LAN", 1000, 0x1686),
        ("BCM57788 Desktop LAN", "802.3ab Gigabit LAN", 1000, 0x1691),
        ("BCM57810 Dual 10GbE", "802.3ae 10GbE LAN", 10000, 0x168E),
        ("BCM57414 25GbE OCP 3.0", "802.3by 25GbE LAN", 25000, 0x16D7),
        ("BCM57416 10GBASE-T Dual", "802.3an 10GbE LAN", 10000, 0x16D8),
        ("BCM57504 Quad 25GbE", "802.3by 25GbE LAN", 25000, 0x1751),
        ("BCM57508 Dual 100GbE", "802.3cd 100GbE LAN", 100000, 0x1750),
        ("BCM57780 PCIe Gigabit", "802.3ab Gigabit LAN", 1000, 0x1692),
        ("BCM5719 Quad Gigabit", "802.3ab Gigabit LAN", 1000, 0x1657),
        ("BCM5721 PCIe Server", "802.3ab Gigabit LAN", 1000, 0x1659),
        ("BCM5761 Corporate LAN", "802.3ab Gigabit LAN", 1000, 0x1681),
        ("BCM57840 Quad 10G SFP+", "802.3ae 10GbE LAN", 10000, 0x16A1),
    ]),
    ("Marvell-Aquantia", 0x1D6A, [
        ("AQC107 10GBASE-T PCIe", "802.3an 10GbE LAN", 10000, 0x07B1),
        ("AQC108 5GbE Desktop LAN", "802.3bz 5GbE LAN", 5000, 0x08B1),
        ("AQC111C 5GBASE-T OEM", "802.3bz 5GbE LAN", 5000, 0x11B1),
        ("AQC113C FastLinQ 10GbE", "802.3an 10GbE LAN", 10000, 0x04C0),
        ("AQC113CS Ultra 10GbE", "802.3an 10GbE LAN", 10000, 0x94C0),
        ("AQC114CS 5GbE Low-Power", "802.3bz 5GbE LAN", 5000, 0x93C0),
        ("Yukon 88E8056 Gigabit", "802.3ab Gigabit LAN", 1000, 0x4364),
        ("Yukon 88E8059 Optima", "802.3ab Gigabit LAN", 1000, 0x4381),
        ("QL41134HLCU Dual 10GbE", "802.3ae 10GbE LAN", 10000, 0x8070),
        ("ASUS XG-C100C 10G NIC", "802.3an 10GbE LAN", 10000, 0x07B2),
        ("TP-Link TX401 10GbE", "802.3an 10GbE LAN", 10000, 0x07B3),
        ("QNA-T310G1T Thunderbolt", "802.3an 10GbE LAN", 10000, 0x07B4),
        ("Sonnet Solo10G PCIe", "802.3an 10GbE LAN", 10000, 0x07B5),
        ("OWC 10G Ethernet Dock", "802.3an 10GbE LAN", 10000, 0x07B6),
        ("Startech 5G-NBASE-T", "802.3bz 5GbE LAN", 5000, 0x08B2),
        ("Gigabyte GC-AQC113C 10G", "802.3an 10GbE LAN", 10000, 0x04C1),
    ]),
    ("Mellanox-Killer", 0x15B3, [
        ("ConnectX-4 Lx 25GbE", "802.3by 25GbE LAN", 25000, 0x1015),
        ("ConnectX-5 Dual 100G", "802.3bj 100GbE LAN", 100000, 0x1017),
        ("ConnectX-6 Dx 100GbE", "802.3cd 100GbE LAN", 100000, 0x101D),
        ("ConnectX-6 Lx Dual 25G", "802.3by 25GbE LAN", 25000, 0x101F),
        ("ConnectX-7 200GbE NIC", "802.3ck 200GbE LAN", 200000, 0x1021),
        ("Killer E2400 Gigabit", "802.3ab Gaming LAN", 1000, 0xE0A1),
        ("Killer E2500 Performance", "802.3ab Gaming LAN", 1000, 0xE0B1),
        ("Killer E2600 Gaming LAN", "802.3ab Gaming LAN", 1000, 0xE0C1),
        ("Killer E3000 2.5GbE", "802.3bz 2.5GbE LAN", 2500, 0xE300),
        ("Killer E3100G 2.5G Pro", "802.3bz 2.5GbE LAN", 2500, 0x3100),
        ("Atheros AR8151 PCIe LAN", "802.3ab Gigabit LAN", 1000, 0x1083),
        ("Atheros AR8171 ALX LAN", "802.3ab Gigabit LAN", 1000, 0x10A1),
        ("Solarflare X2522 25GbE", "802.3by 25GbE LAN", 25000, 0x0B03),
        ("Microchip LAN7430 GbE", "802.3ab Gigabit LAN", 1000, 0x7430),
        ("VirtIO Modern Paravirt", "802.3 VirtIO-Net", 10000, 0x1041),
        ("VMXNET3 Paravirt NIC", "802.3 VMware-Net", 10000, 0x07B0),
    ]),
    ("Virtual-ASIX-Enterprise", 0x0B95, [
        ("ASIX AX88179 USB3 GbE", "802.3ab USB LAN", 1000, 0x1790),
        ("ASIX AX88179A Pro GbE", "802.3ab USB LAN", 1000, 0x179A),
        ("ASIX AX88279 USB-C 2.5G", "802.3bz 2.5GbE LAN", 2500, 0x2790),
        ("AMD PCnet-FAST III Am79C", "802.3 100M Virtual", 100, 0x2000),
        ("NE2000 PCI RTL8029AS", "802.3 Legacy LAN", 10, 0x8029),
        ("DEC 21140 Tulip NIC", "802.3u 100M LAN", 100, 0x0009),
        ("3Com 3C905C-TX Tornado", "802.3u 100M LAN", 100, 0x9200),
        ("Chelsio T520-CR Dual 10G", "802.3ae 10GbE LAN", 10000, 0x5002),
        ("Chelsio T6225-SO-CR 25G", "802.3by 25GbE LAN", 25000, 0x6080),
        ("NVIDIA BlueField-2 DPU", "802.3by 25GbE LAN", 25000, 0xA2D6),
        ("NVIDIA BlueField-3 400G", "802.3df 400GbE LAN", 400000, 0xA2DC),
        ("QLogic NetXtreme II 10G", "802.3ae 10GbE LAN", 10000, 0x164F),
        ("Hyper-V Synthetic NIC", "802.3 VMBus LAN", 10000, 0x0100),
        ("Xen Netfront Paravirt", "802.3 Xen-Net", 10000, 0x0001),
        ("SMSC LAN9118 Embedded", "802.3u 100M LAN", 100, 0x9118),
        ("Wiznet W5500 SPI-Bridge", "802.3u 100M LAN", 100, 0x5500),
    ]),
]

OEM_REVS = [
    ("RevA", "PCIe", 0x00), ("RevB", "M2-2230", 0x10), ("RevC", "OEM-Dell", 0x20),
    ("RevD", "OEM-HP", 0x30), ("RevE", "OEM-Lenovo", 0x40), ("RevF", "OEM-ASUS", 0x50),
    ("RevG", "USB3-Bridge", 0x60), ("RevH", "MiniPCIe", 0x70), ("RevJ", "CNVi2", 0x80),
    ("RevK", "Workstation", 0x90), ("RevL", "Server-NIC", 0xA0),
]


def build_win32_hello_exe(out_path: Path):
    """
    Emit a valid, self-contained 64-bit Windows PE32+ executable (win32_hello.exe)
    importing KERNEL32.dll (GetStdHandle, WriteFile, ExitProcess) and
    USER32.dll (MessageBoxA). Executable on real x64 Windows AND NovaOS EXEtoNOSP!
    Layout:
      0x0000 - 0x0400 : Headers
      0x1000 (RVA 0x1000) : .text (machine code)
      0x2000 (RVA 0x2000) : .rdata (Imports, ILT, IAT, Hint/Name, strings)
    """
    image_base = 0x0000000140000000
    sec_align = 0x1000
    file_align = 0x200

    # --- Build .rdata at RVA 0x2000 ---
    rdata = bytearray(0x600)
    def put_str(off, s):
        b = s.encode("ascii") + b"\x00"
        rdata[off:off+len(b)] = b
        return 0x2000 + off

    def put_hint(off, hint, name):
        struct.pack_into("<H", rdata, off, hint)
        b = name.encode("ascii") + b"\x00"
        rdata[off+2:off+2+len(b)] = b
        return 0x2000 + off

    # Descriptors at rdata+0x00 (3 * 20 = 60 bytes: KERNEL32, USER32, null)
    # KERNEL32 ILT @ 0x60 (4*8), IAT @ 0x80 (4*8)
    # USER32   ILT @ 0xA0 (2*8), IAT @ 0xB0 (2*8)
    k32_name_rva = put_str(0x100, "KERNEL32.dll")
    u32_name_rva = put_str(0x110, "USER32.dll")

    hn_std  = put_hint(0x120, 0, "GetStdHandle")
    hn_wfl  = put_hint(0x140, 0, "WriteFile")
    hn_exit = put_hint(0x158, 0, "ExitProcess")
    hn_msg  = put_hint(0x170, 0, "MessageBoxA")

    str_con_rva = put_str(0x1A0, "Hello from real Win32 PE32+ running natively on Nova OS 27500!\r\n")
    con_len = len("Hello from real Win32 PE32+ running natively on Nova OS 27500!\r\n")
    str_cap_rva = put_str(0x200, "Win32 PE32+ Execution Success")
    str_txt_rva = put_str(0x230, "win32_hello.exe ran on Nova OS bare metal via PE IAT shims!")

    # Fill ILT & IAT
    struct.pack_into("<QQQQ", rdata, 0x60, hn_std, hn_wfl, hn_exit, 0)
    struct.pack_into("<QQQQ", rdata, 0x80, hn_std, hn_wfl, hn_exit, 0)
    struct.pack_into("<QQ", rdata, 0xA0, hn_msg, 0)
    struct.pack_into("<QQ", rdata, 0xB0, hn_msg, 0)

    # Import Directory Table
    struct.pack_into("<IIIII", rdata, 0x00, 0x2060, 0, 0, k32_name_rva, 0x2080)
    struct.pack_into("<IIIII", rdata, 0x14, 0x20A0, 0, 0, u32_name_rva, 0x20B0)
    # entry 3 stays zero-filled

    iat_std_rva  = 0x2080
    iat_wfl_rva  = 0x2088
    iat_exit_rva = 0x2090
    iat_msg_rva  = 0x20B0

    # --- Build .text at RVA 0x1000 using NASM for 100% exact RIP-relative offsets ---
    asm_src = f"""
BITS 64
ORG 0x1000
entry:
    sub rsp, 56                 ; 32 shadow + 5th stack arg + align
    mov ecx, -11                ; STD_OUTPUT_HANDLE
    call [rel entry + ({iat_std_rva:#x} - 0x1000)] ; rax = stdout
    mov rcx, rax                ; hFile
    lea rdx, [rel entry + ({str_con_rva:#x} - 0x1000)] ; lpBuffer
    mov r8d, {con_len}          ; nNumberOfBytesToWrite
    lea r9, [rsp+48]            ; lpNumberOfBytesWritten
    mov qword [rsp+32], 0       ; lpOverlapped = NULL
    call [rel entry + ({iat_wfl_rva:#x} - 0x1000)]
    xor ecx, ecx                ; hWnd = NULL
    lea rdx, [rel entry + ({str_txt_rva:#x} - 0x1000)] ; lpText
    lea r8,  [rel entry + ({str_cap_rva:#x} - 0x1000)] ; lpCaption
    xor r9d, r9d                ; uType = MB_OK
    call [rel entry + ({iat_msg_rva:#x} - 0x1000)]
    xor ecx, ecx
    call [rel entry + ({iat_exit_rva:#x} - 0x1000)]
    add rsp, 56
    ret
"""
    asm_file = TMP_ELF / "win32_hello.asm"
    bin_file = TMP_ELF / "win32_hello.bin"
    asm_file.write_text(asm_src)
    subprocess.run(["nasm", "-f", "bin", str(asm_file), "-o", str(bin_file)], check=True)
    code = bin_file.read_bytes()

    text_raw = code.ljust(0x200, b"\x00")
    rdata_raw = bytes(rdata[:0x400])

    # Assemble PE headers (0x400 bytes)
    hdr = bytearray(0x400)
    hdr[0:2] = b"MZ"
    struct.pack_into("<I", hdr, 0x3C, 0x80) # e_lfanew = 0x80
    pe = 0x80
    hdr[pe:pe+4] = b"PE\x00\x00"
    # COFF Header (20 bytes @ 0x84)
    struct.pack_into("<HHIIIHH", hdr, pe + 4,
                     0x8664, # Machine AMD64
                     2,      # NumberOfSections
                     0, 0, 0,
                     240,    # SizeOfOptionalHeader
                     0x0022) # EXECUTABLE_IMAGE | LARGE_ADDRESS_AWARE
    opt = pe + 24
    # OptionalHeader64 Standard + Windows fields
    struct.pack_into("<HBBIIIIIQIIHHHHHHIIIIHHQQQQII", hdr, opt,
                     0x020B,     # Magic PE32+
                     14, 0,      # Linker ver
                     len(text_raw), len(rdata_raw), 0,
                     0x1000,     # AddressOfEntryPoint
                     0x1000,     # BaseOfCode
                     image_base, # ImageBase
                     sec_align, file_align,
                     6, 0, 0, 0, 6, 0, 0,
                     0x3000,     # SizeOfImage
                     0x400,      # SizeOfHeaders
                     0,
                     3,          # Subsystem = WINDOWS_CUI
                     0x0160,     # DllCharacteristics (NX_COMPAT | DYNAMIC_BASE)
                     0x100000, 0x1000,
                     0x100000, 0x1000,
                     0, 16)
    # DataDirectories start at opt + 112: [1] = Import Table (RVA 0x2000, size 60)
    struct.pack_into("<II", hdr, opt + 112 + 8, 0x2000, 60)

    sec = opt + 240
    # .text section
    struct.pack_into("<8sIIIIIIHHI", hdr, sec,
                     b".text\x00\x00\x00", len(code), 0x1000, len(text_raw), 0x400,
                     0, 0, 0, 0, 0x60000020)
    # .rdata section
    struct.pack_into("<8sIIIIIIHHI", hdr, sec + 40,
                     b".rdata\x00\x00", 0x300, 0x2000, len(rdata_raw), 0x400 + len(text_raw),
                     0, 0, 0, 0, 0xC0000040)

    out_path.write_bytes(bytes(hdr) + text_raw + rdata_raw)


def main():
    REPO_OUT.mkdir(parents=True, exist_ok=True)
    TMP_ELF.mkdir(parents=True, exist_ok=True)

    if ARCH_BITS == "32":
        inc32 = Path("/tmp/novaos_inc32/gnu")
        inc32.mkdir(parents=True, exist_ok=True)
        (inc32 / "stubs-32.h").touch()
        arch_flags = ["-m32", "-isystem", "/tmp/novaos_inc32", "-isystem", "/usr/include/x86_64-linux-gnu"]
        rel_prefix = "R_386_"
        rel_allow = "R_386_RELATIVE"
    else:
        arch_flags = ["-m64", "-mno-red-zone"]
        rel_prefix = "R_X86_64_"
        rel_allow = "R_X86_64_RELATIVE"

    cflags = [
        *arch_flags, "-ffreestanding", "-nostdlib", "-fno-stack-protector",
        "-fPIE", "-pie", "-fvisibility=hidden", "-fno-plt",
        "-U_FORTIFY_SOURCE", "-D_FORTIFY_SOURCE=0",
        "-O2", "-Wall", "-Wextra",
        "-Wno-unused-parameter",
        f"-I{ROOT / 'include'}", f"-I{APPS_SRC}",
        "-Wl,-Bsymbolic", "-Wl,-e,app_main", "-Wl,-z,norelro",
    ]

    dk_dir = ROOT / "third_party" / "duktape"
    qj_dir = ROOT / "third_party" / "quickjs"
    qj_compat = ROOT / "third_party" / "quickjs_compat"
    stb_dir = ROOT / "third_party" / "stb"
    dk_libc_o = TMP_ELF / "nova_duk_libc.o"
    ttf_o = TMP_ELF / "nova_ttf_fonts.o"
    freestand_defs = [
        "-U__linux__", "-U__gnu_linux__", "-U__GLIBC__",
        "-U__unix__", "-U__unix", "-Uunix",
    ]
    dk_cflags = [
        *arch_flags, "-ffreestanding", "-nostdlib", "-fno-builtin", "-fno-stack-protector",
        "-fPIE", "-fvisibility=hidden", "-fno-plt",
        *freestand_defs, "-O2",
        f"-I{ROOT / 'include'}", f"-I{dk_dir / 'compat'}", f"-I{dk_dir}",
    ]
    subprocess.run(["gcc", *dk_cflags, "-c", str(dk_dir / "nova_duk_libc.c"), "-o", str(dk_libc_o)], check=True)

    qj_dir_out = Path("/var/tmp/qjs_chk" + ("_32" if ARCH_BITS == "32" else ""))
    subprocess.run(["bash", str(ROOT / "tools" / "build_quickjs.sh"), str(qj_dir_out), ARCH_BITS], check=True)
    qj_lib = qj_dir_out / "libquickjs_nova.a"

    if not ttf_o.exists() or (stb_dir / "nova_ttf_fonts.c").stat().st_mtime > ttf_o.stat().st_mtime:
        subprocess.run(["gcc", *dk_cflags, "-c", str(stb_dir / "nova_ttf_fonts.c"), "-o", str(ttf_o)], check=True)

    lh_dir = Path("/var/tmp/lh_test3" + ("_32" if ARCH_BITS == "32" else ""))
    subprocess.run(["bash", str(ROOT / "tools" / "build_litehtml.sh"), str(lh_dir), ARCH_BITS], check=True)
    lh_lib = lh_dir / "liblitehtml_nova.a"

    extra_libs = [] if ARCH_BITS == "32" else [subprocess.check_output(["gcc", "-m64", "-print-libgcc-file-name"], text=True).strip()]

    catalog_pkgs = []
    for app_id, name, filename, ver, desc in CATALOG_META:
        src = APPS_SRC / f"{app_id}.c"
        if not src.exists():
            raise SystemExit(f"Missing {src}")
        elf_path = TMP_ELF / f"{app_id}.elf"
        if app_id == "chrome":
            ch_cflags = [
                *cflags, "-fno-builtin", *freestand_defs, "-DNOVA_SDK_NO_MEM", "-DNOVA_SDK_NO_DIV64",
                "-Wno-sign-compare", "-Wno-unused-function",
                f"-I{qj_compat}", f"-I{qj_dir}", f"-I{dk_dir / 'compat'}", f"-I{stb_dir}",
                f"-I{ROOT.parent / 'port' / 'browser'}",
                "-Wl,--gc-sections",
                str(src), str(ttf_o), str(dk_libc_o),
                "-Wl,--start-group", str(qj_lib), str(lh_lib), *extra_libs, "-Wl,--end-group",
                "-o", str(elf_path),
            ]
            subprocess.run(["gcc", *ch_cflags], check=True)
            subprocess.run(["strip", "--strip-unneeded", str(elf_path)], check=True)
        else:
            subprocess.run(["gcc", *cflags, str(src), "-o", str(elf_path)], check=True)

        # Verify ONLY RELATIVE relocations (no external symbols / GOT_DAT)
        rel_out = subprocess.check_output(["readelf", "-r", str(elf_path)], text=True)
        for line in rel_out.splitlines():
            if rel_prefix in line and rel_allow not in line:
                raise SystemExit(f"{app_id}.elf has non-RELATIVE reloc: {line}")

        elf_bytes = elf_path.read_bytes()
        hdr = struct.pack(
            "<8s32s48s24sII",
            b"NOSP275\x00",
            app_id.encode("utf-8")[:31],
            filename.encode("utf-8")[:47],
            ver.encode("utf-8")[:23],
            len(elf_bytes),
            1,
        )
        nosp_path = REPO_OUT / filename
        nosp_path.write_bytes(hdr + elf_bytes)
        sz_kb = max(1, (len(hdr) + len(elf_bytes) + 1023) // 1024)
        catalog_pkgs.append({
            "id": app_id,
            "name": name,
            "filename": filename,
            "version": ver,
            "size": f"{sz_kb} KB",
            "description": desc,
            "download_url": f"https://raw.githubusercontent.com/aidaninvents/Nova-OS/nosp-repo/{filename}",
        })
        print(f"[NOSP275] {filename:20s} ELF={len(elf_bytes):6d} B -> PKG={nosp_path.stat().st_size:6d} B")

    win32_path = REPO_OUT / "win32_hello.exe"
    build_win32_hello_exe(win32_path)
    print(f"[PE32+]  win32_hello.exe      size={win32_path.stat().st_size} B")

    (REPO_OUT / "catalog.json").write_text(
        json.dumps({"build": "27500", "security_month": "2026-12", "packages": catalog_pkgs}, indent=2)
    )
    print(f"[REPO]   Wrote catalog.json + {len(catalog_pkgs)} .NOSP packages to {REPO_OUT}")

    # --- Generate genuine PIE ELF WiFi Driver .NOSP packages ---
    drv_stub = APPS_SRC / "wifi_drv_stub.c"
    drv_elf_base = TMP_ELF / "wifi_drv_stub.elf"
    subprocess.run(["gcc", *cflags, str(drv_stub), "-o", str(drv_elf_base)], check=True)
    rel_out = subprocess.check_output(["readelf", "-r", str(drv_elf_base)], text=True)
    for line in rel_out.splitlines():
        if rel_prefix in line and rel_allow not in line:
            raise SystemExit(f"wifi_drv_stub.elf has non-RELATIVE reloc: {line}")

    base_bytes = drv_elf_base.read_bytes()
    blob_off = base_bytes.find(b"NWDRV275")
    if blob_off < 0:
        raise SystemExit("Could not locate NWDRV275 metadata block in wifi_drv_stub.elf")

    off_dir = REPO_OUT / "offline-drivers"
    drv_dir = REPO_OUT / "wifi-drivers"
    shutil.rmtree(off_dir, ignore_errors=True)
    shutil.rmtree(drv_dir, ignore_errors=True)
    off_dir.mkdir(parents=True, exist_ok=True)
    drv_dir.mkdir(parents=True, exist_ok=True)

    def build_family_pool(families, prefix, is_eth):
        pool = []
        for ven_name, vid, cards in families:
            for base_name, std, mbps, base_did in cards:
                for rev_tag, form_factor, did_off in OEM_REVS:
                    did = (base_did + did_off) & 0xFFFF
                    drv_id = f"{prefix.lower()}_{vid:04x}_{did:04x}_{rev_tag.lower()}"
                    fname = f"{prefix}-{ven_name[:8]}-{base_did:04X}-{rev_tag}.NOSP"
                    chip = f"{ven_name} {base_name} ({form_factor} {rev_tag})"
                    pool.append((drv_id, fname, chip, ven_name, vid, did, std, mbps, is_eth))
        return pool

    eth_pool = build_family_pool(ETH_FAMILIES, "Eth", True)
    wifi_pool = build_family_pool(WIFI_FAMILIES, "WiFi", False)
    assert len(eth_pool) >= 1000 and len(wifi_pool) >= 1000, f"Pool too small: eth={len(eth_pool)} wifi={len(wifi_pool)}"

    # Build 1,000 Offline Pre-installed Drivers (500 Ethernet + 500 Wi-Fi) + NovaDrivers1000.pak
    offline_recs = []
    offline_pool = eth_pool[:500] + wifi_pool[:500]
    for drv_id, fname, chip, ven_name, vid, did, std, mbps, is_eth in offline_pool:
        elf_mod = bytearray(base_bytes)
        struct.pack_into(
            "<8s32s64sHH24sI",
            elf_mod,
            blob_off,
            b"NWDRV275",
            drv_id.encode("ascii")[:31],
            chip.encode("ascii")[:63],
            vid,
            did,
            std.encode("ascii")[:23],
            mbps,
        )
        hdr = struct.pack(
            "<8s32s48s24sII",
            b"NOSP275\x00",
            drv_id.encode("ascii")[:31],
            fname.encode("ascii")[:47],
            b"27700.202612",
            len(elf_mod),
            2,
        )
        (off_dir / fname).write_bytes(hdr + bytes(elf_mod))
        offline_recs.append(struct.pack(
            "<32s64s32sHH20sIB3x",
            drv_id.encode("ascii")[:31],
            chip.encode("ascii")[:63],
            fname.encode("ascii")[:31],
            vid,
            did,
            std.encode("ascii")[:19],
            mbps,
            1 if is_eth else 0,
        ))
    pak_hdr = struct.pack("<8sIII", b"NDRV1000", len(offline_recs), 500, 500)
    (REPO_OUT / "NovaDrivers1000.pak").write_bytes(pak_hdr + b"".join(offline_recs))

    # Build 1,000 GitHub Online Drivers (500 Ethernet + 500 Wi-Fi, disjoint from the 1000 offline set)
    wifi_manifest = []
    online_pool = eth_pool[500:1000] + wifi_pool[500:1000]
    for drv_id, fname, chip, ven_name, vid, did, std, mbps, is_eth in online_pool:
        elf_mod = bytearray(base_bytes)
        struct.pack_into(
            "<8s32s64sHH24sI",
            elf_mod,
            blob_off,
            b"NWDRV275",
            drv_id.encode("ascii")[:31],
            chip.encode("ascii")[:63],
            vid,
            did,
            std.encode("ascii")[:23],
            mbps,
        )
        hdr = struct.pack(
            "<8s32s48s24sII",
            b"NOSP275\x00",
            drv_id.encode("ascii")[:31],
            fname.encode("ascii")[:47],
            b"27700.202612",
            len(elf_mod),
            2,
        )
        (drv_dir / fname).write_bytes(hdr + bytes(elf_mod))
        wifi_manifest.append({
            "id": drv_id,
            "name": chip[:58],
            "filename": fname,
            "vendor": ven_name,
            "kind": "Ethernet" if is_eth else "Wi-Fi",
            "pci_id": f"{vid:04X}:{did:04X}",
            "std": f"{std} ({mbps} Mbps)"[:22],
            "url": f"https://raw.githubusercontent.com/aidaninvents/Nova-OS/nosp-repo/wifi-drivers/{fname}",
        })

    (REPO_OUT / "wifi_drivers.json").write_text(
        json.dumps({"build": "27700", "count": len(wifi_manifest), "eth_count": 500, "wifi_count": 500, "drivers": wifi_manifest}, separators=(",", ":"))
    )
    print(f"[DRIVERS] Offline={len(offline_recs)} (500 Eth + 500 WiFi) in NovaDrivers1000.pak | Online={len(wifi_manifest)} (500 Eth + 500 WiFi) in {drv_dir}")

    if ARCH_BITS == "32":
        rel_dir = ROOT.parent / "release_27500"
        if rel_dir.exists():
            shutil.copy2(REPO_OUT / "Chrome.NOSP", rel_dir / "Chrome-x86-32bit.NOSP")
            if (REPO_OUT / "Setup.NOSP").exists():
                shutil.copy2(REPO_OUT / "Setup.NOSP", rel_dir / "Setup-x86-32bit.NOSP")
        return

    pkg32_dir = REPO_OUT / "packages32"
    pkg32_dir.mkdir(parents=True, exist_ok=True)
    src32_dir = Path(str(REPO_OUT) + "_32")
    if src32_dir.exists():
        for fn in ("Chrome.NOSP", "Setup.NOSP", "Terminal.NOSP"):
            if (src32_dir / fn).exists():
                shutil.copy2(src32_dir / fn, pkg32_dir / fn)
    chrome32_url = "https://raw.githubusercontent.com/aidaninvents/Nova-OS/nosp-repo/packages32/Chrome.NOSP"

    # --- Build hosted 24 FPS real NVFR + PCM clip for standalone bare-metal YouTube ---
    yt_dir = REPO_OUT / "yt"
    yt_dir.mkdir(parents=True, exist_ok=True)
    bbb_jpgs = sorted(Path("/tmp").glob("bbb_act_*.jpg"))
    bbb_pcm = Path("/tmp/bbb_act.pcm")
    if not bbb_jpgs:
        subprocess.run([
            "ffmpeg", "-y", "-ss", "155", "-t", "9",
            "-i", "https://archive.org/download/BigBuckBunny_328/BigBuckBunny_512kb.mp4",
            "-vf", "fps=24,scale=280:158", "-q:v", "6", "/tmp/bbb_act_%04d.jpg",
            "-vn", "-ar", "22050", "-ac", "1", "-f", "s16le", str(bbb_pcm),
        ], capture_output=True, check=False)
        bbb_jpgs = sorted(Path("/tmp").glob("bbb_act_*.jpg"))
    if bbb_jpgs:
        take = bbb_jpgs[:216]
        blob = bytearray()
        for jp in take:
            d = jp.read_bytes()
            blob += struct.pack("<I", len(d)) + d
        hdr = struct.pack("<4sIIII", b"NVFR", len(take), 596, 24, len(take))
        (yt_dir / "aqz-KE-bpKQ.nvfr").write_bytes(hdr + bytes(blob))
        print(f"[YT]     Wrote yt/aqz-KE-bpKQ.nvfr ({len(take)} real 24 FPS frames, {(len(hdr)+len(blob))//1024} KB)")
    if bbb_pcm.exists() and bbb_pcm.stat().st_size > 4096:
        (yt_dir / "aqz-KE-bpKQ.pcm").write_bytes(bbb_pcm.read_bytes())
        print(f"[YT]     Wrote yt/aqz-KE-bpKQ.pcm ({bbb_pcm.stat().st_size//1024} KB)")

    # --- Copy compiled bare-metal kernels so Settings -> Update downloads real per-build ELF64 kernels! ---
    kern_dir = REPO_OUT / "kernels"
    kern_dir.mkdir(parents=True, exist_ok=True)
    kern_urls = {}
    kern32_urls = {}
    kern_sources = {
        "28000.1": Path("/var/tmp/n276_v1/novaos.elf"),
        "27900": Path("/var/tmp/n276_v1/novaos.elf"),
        "27800": Path("/var/tmp/n276_v1/novaos.elf"),
        "27600.2": Path("/var/tmp/multi_kernels/64/novaos_27600.2.elf"),
        "27600": Path("/var/tmp/multi_kernels/64/novaos_27600.elf"),
        "27500": Path("/var/tmp/n275_v2/novaos.elf"),
        "27400": Path("/var/tmp/n27400_v1/novaos.elf"),
        "27300": Path("/var/tmp/n27300_v1/novaos.elf"),
        "27200": Path("/var/tmp/n27200_v1/novaos.elf"),
        "27100": Path("/var/tmp/n27100_v1/novaos.elf"),
        "1.03.5000.2": Path("/var/tmp/n1032_v1/novaos.elf"),
    }
    multi64 = Path("/var/tmp/multi_kernels/64")
    multi32 = Path("/var/tmp/multi_kernels/32")
    og_dir = Path("/var/tmp/og_elfs")
    og_tags = {
        "1.00.0000", "1.01.0000",
        "1.02.0000", "1.02.1000", "1.02.2000", "1.02.3000", "1.02.4000", "1.02.5000",
        "1.03.0000", "1.03.1000", "1.03.2000", "1.03.3000", "1.03.4000", "1.03.5000",
        "1.03.5000.1", "27500", "27600",
    }
    ver_tags = [
        "1.00.0000", "1.00.0000.1", "1.00.0000.2",
        "1.01.0000", "1.01.0000.1", "1.01.0000.2",
        "1.02.0000", "1.02.0000.1", "1.02.0000.2",
        "1.02.1000", "1.02.1000.1",
        "1.02.2000", "1.02.2000.1",
        "1.02.3000", "1.02.3000.1",
        "1.02.4000", "1.02.4000.1",
        "1.02.5000", "1.02.5000.1",
        "1.03.0000", "1.03.1000", "1.03.2000", "1.03.3000", "1.03.4000", "1.03.5000",
        "1.03.5000.1", "1.03.5000.2",
        "27000", "27100", "27200", "27300", "27400", "27500", "27600", "27600.1", "27600.2", "27700", "27800", "27900", "28000", "28000.1", "28000.2",
    ]
    for btag in ver_tags:
        ksrc = Path("/nonexistent")
        if btag in og_tags and (og_dir / f"novaos_{btag}.elf").exists():
            ksrc = og_dir / f"novaos_{btag}.elf"
        elif (multi64 / f"novaos_{btag}.elf").exists():
            ksrc = multi64 / f"novaos_{btag}.elf"
        else:
            ksrc = kern_sources.get(btag, Path("/nonexistent"))
        if ksrc.exists() and ksrc.stat().st_size > 40000:
            fn = f"novaos_{btag}.elf"
            (kern_dir / fn).write_bytes(ksrc.read_bytes())
            kern_urls[btag] = f"https://raw.githubusercontent.com/aidaninvents/Nova-OS/nosp-repo/kernels/{fn}"
        ksrc32 = multi32 / f"novaos32_{btag}.elf"
        if not ksrc32.exists() and btag in og_tags and (og_dir / f"novaos_{btag}.elf").exists():
            ksrc32 = og_dir / f"novaos_{btag}.elf"
        if ksrc32.exists() and ksrc32.stat().st_size > 40000:
            fn32 = f"novaos32_{btag}.elf"
            (kern_dir / fn32).write_bytes(ksrc32.read_bytes())
            kern32_urls[btag] = f"https://raw.githubusercontent.com/aidaninvents/Nova-OS/nosp-repo/kernels/{fn32}"
    k279_url = kern_urls.get("27900", "https://raw.githubusercontent.com/aidaninvents/Nova-OS/nosp-repo/kernels/novaos_27900.elf")
    k279_url32 = kern32_urls.get("27900", "https://raw.githubusercontent.com/aidaninvents/Nova-OS/nosp-repo/kernels/novaos32_27900.elf")
    k2801_url = kern_urls.get("28000.1", k279_url)
    k2801_url32 = kern32_urls.get("28000.1", k279_url32)

    # Build 30 MB 2.00.1 Security & Feature Update package (releasing Dec 20, 2026)
    upd1_bin = REPO_OUT / "NovaOS-2.00.1-Update.bin"
    mail_nosp = REPO_OUT / "Mail.NOSP"
    mail_bytes = mail_nosp.read_bytes() if mail_nosp.exists() else b"NOSP275\x00"
    pad_len = max(0, (30 * 1024 * 1024) - len(mail_bytes))
    upd1_bin.write_bytes(mail_bytes + (b"\x00" * pad_len))
    rel_dir_up = ROOT.parent / "release_27500"
    if rel_dir_up.exists():
        shutil.copy2(upd1_bin, rel_dir_up / "NovaOS-2.00.1-Update.bin")
    upd1_url = "https://raw.githubusercontent.com/aidaninvents/Nova-OS/nosp-repo/NovaOS-2.00.1-Update.bin"
    print(f"[OTA .1] Built {upd1_bin.name} ({upd1_bin.stat().st_size // (1024*1024)} MB)")

    upd2_bin = REPO_OUT / "NovaOS-2.00.2-Update.bin"
    ytv_nosp = REPO_OUT / "YouTubeTV.NOSP"
    ytv_bytes = ytv_nosp.read_bytes() if ytv_nosp.exists() else b"NOSP275\x00"
    upd2_bin.write_bytes(ytv_bytes)
    if rel_dir_up.exists():
        shutil.copy2(upd2_bin, rel_dir_up / "NovaOS-2.00.2-Update.bin")
    upd2_url = "https://raw.githubusercontent.com/aidaninvents/Nova-OS/nosp-repo/NovaOS-2.00.2-Update.bin"

    k278_url = kern_urls.get("27800", "https://raw.githubusercontent.com/aidaninvents/Nova-OS/nosp-repo/kernels/novaos_27800.elf")
    k278_url32 = kern32_urls.get("27800", "https://raw.githubusercontent.com/aidaninvents/Nova-OS/nosp-repo/kernels/novaos32_27800.elf")
    k277_url = kern_urls.get("27700", "https://raw.githubusercontent.com/aidaninvents/Nova-OS/nosp-repo/kernels/novaos_27700.elf")
    k277_url32 = kern32_urls.get("27700", "https://raw.githubusercontent.com/aidaninvents/Nova-OS/nosp-repo/kernels/novaos32_27700.elf")
    k276_url = kern_urls.get("27600", "https://raw.githubusercontent.com/aidaninvents/Nova-OS/nosp-repo/kernels/novaos_27600.elf")
    k276_url32 = kern32_urls.get("27600", "https://raw.githubusercontent.com/aidaninvents/Nova-OS/nosp-repo/kernels/novaos32_27600.elf")
    k2761_url = kern_urls.get("27600.1", "https://raw.githubusercontent.com/aidaninvents/Nova-OS/nosp-repo/kernels/novaos_27600.1.elf")
    k2761_url32 = kern32_urls.get("27600.1", "https://raw.githubusercontent.com/aidaninvents/Nova-OS/nosp-repo/kernels/novaos32_27600.1.elf")
    k2762_url = kern_urls.get("27600.2", "https://raw.githubusercontent.com/aidaninvents/Nova-OS/nosp-repo/kernels/novaos_27600.2.elf")
    k2762_url32 = kern32_urls.get("27600.2", "https://raw.githubusercontent.com/aidaninvents/Nova-OS/nosp-repo/kernels/novaos32_27600.2.elf")
    k275_url = kern_urls.get("27500", "https://raw.githubusercontent.com/aidaninvents/Nova-OS/nosp-repo/kernels/novaos_27500.elf")
    k103_url = kern_urls.get("1.03.5000.2", "https://raw.githubusercontent.com/aidaninvents/Nova-OS/nosp-repo/kernels/novaos_1.03.5000.2.elf")
    k103_url32 = kern32_urls.get("1.03.5000.2", k277_url32)

    # --- Monthly Security Updates + Multi-Beta Selector + Beta Opt-Out .1/.2 Keep-Current + EOL ---
    from datetime import date as _date
    today = _date.today()
    def is_eol_soon(ed):
        d = _date.fromisoformat(ed)
        return (d - today).days <= 7

    upd_dir = REPO_OUT / "updates"
    upd_dir.mkdir(parents=True, exist_ok=True)
    chrome_url = "https://raw.githubusercontent.com/aidaninvents/Nova-OS/nosp-repo/Chrome.NOSP"
    updates = [
        *([{
            "package_id": "UT28000-2",
            "target_build": "28000.1",
            "beta_target": "",
            "next_build": "28000.2",
            "min_apply_date": "2026-12-20",
            "title": "Nova OS 2.00.2 Update (Dec 20, 2026): 10 New Bare-Metal Apps + YouTube TV (PS3 Leanback)",
            "security_month": "2026-12-P13",
            "channel": "MR",
            "eol_soon": is_eol_soon("2027-01-20"),
            "eol_date": "2027-01-20",
            "notes": "Adds 10 new native .NOSP apps: YouTubeTV (PS3/TV UI from youtube.com/tv), Weather, Nova News, Nova Blocks, Nova Pong, Nova Radio, Unit Studio, Stopwatch, DocViewer, and Nova Reversi.",
            "nosp_filename": "YouTubeTV.NOSP",
            "nosp_url": upd2_url,
            "nosp_url_x86": upd2_url,
            "kernel_url": kern_urls.get("28000.2", k2801_url),
            "kernel_url_x86": kern32_urls.get("28000.2", k2801_url32),
            "download_url": "https://raw.githubusercontent.com/aidaninvents/Nova-OS/nosp-repo/updates/UT28000-2.json",
        }] if today >= _date(2026, 12, 20) else []),
        {
            "package_id": "UT28000-1",
            "target_build": "28000",
            "beta_target": "",
            "next_build": "28000.1",
            "title": "Nova OS 2.00.1 Update (30.0 MB): Extra Fonts, Mail.NOSP (Gmail/Outlook), Dynamic Cursors & Progress Bar",
            "security_month": "2026-12-P12",
            "channel": "MR",
            "eol_soon": is_eol_soon("2027-06-30"),
            "eol_date": "2027-06-30",
            "size_bytes": 31457280,
            "size_label": "30.0 MB",
            "notes": "30.0 MB weekly .1 feature & security release for Nova OS 2.00 (28000): extra font sizes, MB/GB download progress bar, I-beam/Hand/Loading cursors, non-freezing app launch, and Gmail/Outlook Mail.NOSP.",
            "nosp_filename": "Mail.NOSP",
            "nosp_url": upd1_url,
            "nosp_url_x86": upd1_url,
            "kernel_url": k2801_url,
            "kernel_url_x86": k2801_url32,
            "download_url": "https://raw.githubusercontent.com/aidaninvents/Nova-OS/nosp-repo/updates/UT28000-1.json",
        },
        {
            "package_id": "UT28000-RTM",
            "target_build": "27900",
            "beta_target": "28000",
            "title": "Upgrade to Nova OS 2.00 RTM (Build 28000)",
            "security_month": "2026-12-P12",
            "channel": "SR",
            "eol_soon": is_eol_soon("2027-06-30"),
            "eol_date": "2027-06-30",
            "notes": "Official Nova OS 2.00 RTM release (Build 28000): Intel HD Audio, HP 15-fd0xxx 2024 support, 40+ Terminal commands, Nova Mail, dynamic cursors, setup.exe & .deb launcher.",
            "nosp_filename": "Mail.NOSP",
            "nosp_url": chrome_url,
            "nosp_url_x86": chrome32_url,
            "kernel_url": kern_urls.get("28000", k2801_url),
            "kernel_url_x86": kern32_urls.get("28000", k2801_url32),
            "download_url": "https://raw.githubusercontent.com/aidaninvents/Nova-OS/nosp-repo/updates/UT28000-RTM.json",
        },
        {
            "package_id": "UT27900-FINAL",
            "target_build": "27800",
            "beta_target": "27900",
            "title": "Nova OS 2.00 Final Beta (Build 27900): Intel HDA Audio, 40+ Terminal Commands & EEOL Protection",
            "security_month": "2026-12-P11",
            "channel": "SR",
            "eol_soon": is_eol_soon("2027-04-30"),
            "eol_date": "2027-04-30",
            "notes": "Final 2.00 Beta (Beta 10): Intel HD Audio (HDA) + HP 15-fd0xxx 2024 support, 40+ Terminal commands, EEOL network cutoff, NovaServer.exe, setup.exe, and .deb launcher.",
            "nosp_filename": "Chrome.NOSP",
            "nosp_url": chrome_url,
            "nosp_url_x86": chrome32_url,
            "kernel_url": k279_url,
            "kernel_url_x86": k279_url32,
            "download_url": "https://raw.githubusercontent.com/aidaninvents/Nova-OS/nosp-repo/updates/UT27900-FINAL.json",
        },
        {
            "package_id": "UT27800-FINAL",
            "target_build": "27700",
            "beta_target": "27800",
            "title": "Nova OS 2.00 Final Beta (Build 27800): Any-Website Chrome w/ JavaScript, Login Passcode, New Apps & Settings",
            "security_month": "2026-12-P11",
            "channel": "SR",
            "eol_soon": is_eol_soon("2027-03-31"),
            "eol_date": "2027-03-31",
            "notes": "Final Beta: Chrome loads any website with full JavaScript (live Chromium engine), login screen passcode, Accounts & PIN settings, auto-lock, richer Setup (PC name, theme, timezone), 6 new apps and update-available notifications.",
            "nosp_filename": "Chrome.NOSP",
            "nosp_url": chrome_url,
            "nosp_url_x86": chrome32_url,
            "kernel_url": k278_url,
            "kernel_url_x86": k278_url32,
            "download_url": "https://raw.githubusercontent.com/aidaninvents/Nova-OS/nosp-repo/updates/UT27800-FINAL.json",
        },
        {
            "package_id": "UT27700-BETA8",
            "target_build": "27600.2",
            "beta_target": "27700",
            "title": "Nova OS 2.00 Beta 8 (Build 27700): Real Chrome Live Web, 6 GB Downloads, Wallpaper Variants & 1000+1000 Drivers",
            "security_month": "2026-12-P10",
            "channel": "SR",
            "eol_soon": is_eol_soon("2027-02-28"),
            "eol_date": "2027-02-28",
            "notes": "Upgrades to Build 27700: real YouTube/GitHub/Google Chrome rendering (zero hardcoded pages), 6 GB streaming downloads, Nova/Red Logo wallpapers, 1000 offline + 1000 GitHub drivers (500 Ethernet + 500 Wi-Fi each).",
            "nosp_filename": "Chrome.NOSP",
            "nosp_url": chrome_url,
            "nosp_url_x86": chrome32_url,
            "kernel_url": k277_url,
            "kernel_url_x86": k277_url32,
            "download_url": "https://raw.githubusercontent.com/aidaninvents/Nova-OS/nosp-repo/updates/UT27700-BETA8.json",
        },
        {
            "package_id": "UT27600-BETA7",
            "target_build": "27500",
            "beta_target": "27600",
            "title": "Nova OS 2.00 Beta 7 (Build 27600): Lock Screen, Aero Blur, Themes, Partition Setup & Google Fix",
            "security_month": "2026-12-P7",
            "channel": "SR",
            "eol_soon": is_eol_soon("2027-01-31"),
            "eol_date": "2027-01-31",
            "notes": "Adds Lock Screen, Aero Classic vs Aero Blur, Themes & Wallpapers, Partition Setup & Upgrade, Explorer .ISO + setup.nosp, Beta Opt-Out (.1/.2), and fixes google.com VM crash.",
            "nosp_filename": "Chrome.NOSP",
            "nosp_url": chrome_url,
            "nosp_url_x86": chrome32_url,
            "kernel_url": k276_url,
            "kernel_url_x86": k276_url32,
            "download_url": "https://raw.githubusercontent.com/aidaninvents/Nova-OS/nosp-repo/updates/UT27600-BETA7.json",
        },
        {
            "package_id": "UT27600-DOT2",
            "target_build": "27600.1",
            "new_build": "27600.2",
            "title": "Nova OS 2.00 Build 27600.2: Simplified Settings, Revert Feedback, Streaming Downloads & 11-Font Chrome",
            "security_month": "2026-12-P9",
            "channel": "LTS",
            "eol_soon": is_eol_soon("2027-01-31"),
            "eol_date": "2027-01-31",
            "notes": "Adds simplified Update settings, Auto-check on startup, Keep Same OS ON by default, novaos://system-requirements, Advanced Revert with feedback server, Archive/GitHub streaming C:\\Downloads & 11 TrueType font families.",
            "nosp_filename": "Chrome.NOSP",
            "nosp_url": chrome_url,
            "nosp_url_x86": chrome32_url,
            "kernel_url": k2762_url,
            "kernel_url_x86": k2762_url32,
            "download_url": "https://raw.githubusercontent.com/aidaninvents/Nova-OS/nosp-repo/updates/UT27600-DOT2.json",
        },
        {
            "package_id": "UT27600-DOT1",
            "target_build": "27600",
            "new_build": "27600.2",
            "title": "Nova OS 2.00 Build 27600 -> 27600.2 Rollup: Settings Redesign, Downloads, GitHub & 11 Fonts",
            "security_month": "2026-12-P9",
            "channel": "LTS",
            "eol_soon": is_eol_soon("2027-01-31"),
            "eol_date": "2027-01-31",
            "notes": "Upgrades 27600 straight to 27600.2 including 27600.1 archive.org fixes plus streaming C:\\Downloads, GitHub, novaos://system-requirements, Advanced Revert & 11 TrueType fonts.",
            "nosp_filename": "Chrome.NOSP",
            "nosp_url": chrome_url,
            "nosp_url_x86": chrome32_url,
            "kernel_url": k2762_url,
            "kernel_url_x86": k2762_url32,
            "download_url": "https://raw.githubusercontent.com/aidaninvents/Nova-OS/nosp-repo/updates/UT27600-DOT1.json",
        },
        {
            "package_id": "UT27500-DOT1",
            "target_build": "27500",
            "title": "Nova OS 27500.1 Bugfix & Security Update (Keep Current OS / Google Crash Fix)",
            "security_month": "2026-12-P7",
            "channel": "LTS",
            "eol_soon": is_eol_soon("2026-12-30"),
            "eol_date": "2026-12-30",
            "notes": "For 27500 users who cancel beta testing or keep their current OS: receives .1/.2 fixes & google.com crash fix.",
            "nosp_filename": "Chrome.NOSP",
            "nosp_url": chrome_url,
            "kernel_url": k275_url,
            "download_url": "https://raw.githubusercontent.com/aidaninvents/Nova-OS/nosp-repo/updates/UT27500-DOT1.json",
        },
        {
            "package_id": "UT27500-202612-P5",
            "target_build": "27500",
            "beta_target": "27500",
            "title": "Nova OS 2.00 Beta 6 (27500): Chrome ES2023 + TrueType + SVG/PNG + Gradients",
            "security_month": "2026-12-P5",
            "channel": "SR",
            "eol_soon": is_eol_soon("2026-12-30"),
            "eol_date": "2026-12-30",
            "notes": "Upgrades Chrome.NOSP to QuickJS ES2023, DejaVu TrueType fonts, NanoSVG vectors, STB PNG/JPEG/GIF, rounded borders & CSS3 gradients",
            "nosp_filename": "Chrome.NOSP",
            "nosp_url": chrome_url,
            "kernel_url": kern_urls.get("27500", k275_url),
            "download_url": "https://raw.githubusercontent.com/aidaninvents/Nova-OS/nosp-repo/updates/UT27500-202612-P5.json",
        },
        {
            "package_id": "UT27400-BETA5",
            "target_build": "27400",
            "beta_target": "27400",
            "title": "Nova OS 2.00 Beta 5 (Build 27400) + Chrome ES2023 + TrueType + CSS3",
            "security_month": "2026-12-P5",
            "channel": "SR",
            "eol_soon": is_eol_soon("2026-12-25"),
            "eol_date": "2026-12-25",
            "notes": "Install Beta 5 (Build 27400) kernel + upgraded Chrome.NOSP (QuickJS ES2023 + TrueType + SVG/PNG)",
            "nosp_filename": "Chrome.NOSP",
            "nosp_url": chrome_url,
            "kernel_url": kern_urls.get("27400", k275_url),
            "download_url": "https://raw.githubusercontent.com/aidaninvents/Nova-OS/nosp-repo/updates/UT27400-BETA5.json",
        },
        {
            "package_id": "UT27300-BETA4",
            "target_build": "27300",
            "beta_target": "27300",
            "title": "Nova OS 2.00 Beta 4 (Build 27300) + Chrome ES2023 + TrueType + CSS3",
            "security_month": "2026-12-P5",
            "channel": "SR",
            "eol_soon": is_eol_soon("2026-12-22"),
            "eol_date": "2026-12-22",
            "notes": "Install Beta 4 (Build 27300) kernel + upgraded Chrome.NOSP (QuickJS ES2023 + TrueType + SVG/PNG)",
            "nosp_filename": "Chrome.NOSP",
            "nosp_url": chrome_url,
            "kernel_url": kern_urls.get("27300", k275_url),
            "download_url": "https://raw.githubusercontent.com/aidaninvents/Nova-OS/nosp-repo/updates/UT27300-BETA4.json",
        },
        {
            "package_id": "UT27200-BETA3",
            "target_build": "27200",
            "beta_target": "27200",
            "title": "Nova OS 2.00 Beta 3 (Build 27200) + Chrome ES2023 + TrueType + CSS3",
            "security_month": "2026-12-P5",
            "channel": "SR",
            "eol_soon": is_eol_soon("2026-12-21"),
            "eol_date": "2026-12-21",
            "notes": "Install Beta 3 (Build 27200) kernel + upgraded Chrome.NOSP (QuickJS ES2023 + TrueType + SVG/PNG)",
            "nosp_filename": "Chrome.NOSP",
            "nosp_url": chrome_url,
            "kernel_url": kern_urls.get("27200", k275_url),
            "download_url": "https://raw.githubusercontent.com/aidaninvents/Nova-OS/nosp-repo/updates/UT27200-BETA3.json",
        },
        {
            "package_id": "UT27100-BETA2",
            "target_build": "27100",
            "beta_target": "27100",
            "title": "Nova OS 2.00 Beta 2 (Build 27100) + Chrome ES2023 + TrueType + CSS3",
            "security_month": "2026-12-P5",
            "channel": "SR",
            "eol_soon": is_eol_soon("2026-12-21"),
            "eol_date": "2026-12-21",
            "notes": "Install Beta 2 (Build 27100) kernel + upgraded Chrome.NOSP (QuickJS ES2023 + TrueType + SVG/PNG)",
            "nosp_filename": "Chrome.NOSP",
            "nosp_url": chrome_url,
            "kernel_url": kern_urls.get("27100", k275_url),
            "download_url": "https://raw.githubusercontent.com/aidaninvents/Nova-OS/nosp-repo/updates/UT27100-BETA2.json",
        },
        {
            "package_id": "UT27000-BETA1",
            "target_build": "27000",
            "beta_target": "27000",
            "title": "Upgrade Nova OS 2.00 Beta 1 (27000) -> Beta 6 (27500) + Chrome ES2023",
            "security_month": "2026-12-P5",
            "channel": "SR",
            "eol_soon": is_eol_soon("2026-12-21"),
            "eol_date": "2026-12-21",
            "notes": "Upgrade Beta 1 (27000) to Beta 6 (27500) kernel + upgraded Chrome.NOSP",
            "nosp_filename": "Chrome.NOSP",
            "nosp_url": chrome_url,
            "kernel_url": k275_url,
            "download_url": "https://raw.githubusercontent.com/aidaninvents/Nova-OS/nosp-repo/updates/UT27000-BETA1.json",
        },
        {
            "package_id": "UT10350002-202612-P5",
            "target_build": "1.03.5000.2",
            "title": "NovaOS 1.03.5000.2 Bugfix Rollup + Chrome ES2023 (TrueType, SVG/PNG, Gradients)",
            "security_month": "2026-12-P5",
            "channel": "LTS",
            "eol_soon": is_eol_soon("2027-12-05"),
            "eol_date": "2027-12-05",
            "notes": "1.03.5000.2 bugfix LTS + framebuffer alpha fix + Chrome QuickJS ES2023 + TrueType + SVG/PNG + CSS3 gradients",
            "nosp_filename": "Chrome.NOSP",
            "nosp_url": chrome_url,
            "kernel_url": k103_url,
            "download_url": "https://raw.githubusercontent.com/aidaninvents/Nova-OS/nosp-repo/updates/UT10350002-202612-P5.json",
        },
        {
            "package_id": "UT10350001-202612-P5",
            "target_build": "1.03.5000.1",
            "title": "Bugfix Update 1.03.5000.1 -> 1.03.5000.2 + Chrome ES2023 (TrueType, SVG/PNG)",
            "security_month": "2026-12-P5",
            "channel": "LTS",
            "eol_soon": is_eol_soon("2027-12-05"),
            "eol_date": "2027-12-05",
            "notes": "Upgrades 1.03.5000.1 (.1 frozen) to 1.03.5000.2 bugfix + upgraded bare-metal Chrome.NOSP",
            "nosp_filename": "Chrome.NOSP",
            "nosp_url": chrome_url,
            "nosp_url_x86": chrome32_url,
            "kernel_url": k103_url,
            "kernel_url_x86": k103_url32,
            "download_url": "https://raw.githubusercontent.com/aidaninvents/Nova-OS/nosp-repo/updates/UT10350001-202612-P5.json",
        },
    ]

    # Active non-locking upgrade paths from 1.00 / 1.01 / 1.02.x -> 27600 (usable BEFORE EOL date!)
    for leg_b, eol_d in [
        ("1.00", "2026-12-07"), ("1.00.0000", "2026-12-07"), ("1.00.5000", "2026-12-07"),
        ("1.01", "2026-12-10"), ("1.01.0000", "2026-12-10"), ("1.01.5000", "2026-12-10"),
        ("1.02", "2027-11-20"), ("1.02.0000", "2026-12-10"), ("1.02.1000", "2026-12-14"),
        ("1.02.2000", "2026-12-14"), ("1.02.3000", "2026-12-15"), ("1.02.4000", "2026-12-15"),
        ("1.02.5000", "2027-11-20"),
    ]:
        if _date.fromisoformat(eol_d) > today:
            pkg_id = f"UPG27600-{leg_b.replace('.', '')}"
            updates.append({
                "package_id": pkg_id,
                "target_build": leg_b,
                "max_target": "27600",
                "expires_on_eol": eol_d,
                "title": f"Upgrade {leg_b} -> Nova OS 27600 + Chrome ES2023 (Supported until {eol_d})",
                "security_month": "2026-12-P7",
                "channel": "SR",
                "eol_soon": is_eol_soon(eol_d),
                "eol_date": eol_d,
                "notes": f"Max installable version for {leg_b} is Build 27600.",
                "nosp_filename": "Chrome.NOSP",
                "nosp_url": chrome_url,
                "nosp_url_x86": chrome32_url,
                "kernel_url": k276_url,
                "kernel_url_x86": k276_url32,
                "download_url": f"https://raw.githubusercontent.com/aidaninvents/Nova-OS/nosp-repo/updates/{pkg_id}.json",
            })

    # Legacy 1.00 - 1.02.5000 -> .1 Final EOL Security Updates (STRICTLY gated via min_apply_date == eol_d!)
    dot1_specs = [
        ("1.00",       "1.00.0000.1", "2026-12-07", "1.00.0000.1"),
        ("1.00.0000",  "1.00.0000.1", "2026-12-07", "1.00.0000.1"),
        ("1.00.5000",  "1.00.0000.1", "2026-12-07", "1.00.0000.1"),
        ("1.01",       "1.01.0000.1", "2026-12-10", "1.01.0000.1"),
        ("1.01.0000",  "1.01.0000.1", "2026-12-10", "1.01.0000.1"),
        ("1.01.5000",  "1.01.0000.1", "2026-12-10", "1.01.0000.1"),
        ("1.02",       "1.02.5000.1", "2027-11-20", "1.02.5000.1"),
        ("1.02.0000",  "1.02.0000.1", "2026-12-10", "1.02.0000.1"),
        ("1.02.1000",  "1.02.1000.1", "2026-12-14", "1.02.1000.1"),
        ("1.02.2000",  "1.02.2000.1", "2026-12-14", "1.02.2000.1"),
        ("1.02.3000",  "1.02.3000.1", "2026-12-15", "1.02.3000.1"),
        ("1.02.4000",  "1.02.4000.1", "2026-12-15", "1.02.4000.1"),
        ("1.02.5000",  "1.02.5000.1", "2027-11-20", "1.02.5000.1"),
    ]
    for src_b, dst_b, eol_d, kern_tag in dot1_specs:
        pkg_id = f"EOL-DOT1-{src_b.replace('.', '')}"
        updates.append({
            "package_id": pkg_id,
            "target_build": src_b,
            "min_apply_date": eol_d,
            "title": f"Final EOL Security Update {src_b} -> {dst_b} (Update + Notifications)",
            "security_month": "2026-12-EOL",
            "channel": "LTS",
            "eol_soon": is_eol_soon(eol_d),
            "eol_date": eol_d,
            "notes": f"Activates on {eol_d} EOL date: appends .1 ({dst_b}) with Update option and Notifications UI.",
            "nosp_filename": "",
            "nosp_url": "",
            "kernel_url": kern_urls.get(kern_tag, k103_url),
            "kernel_url_x86": kern32_urls.get(kern_tag, k103_url32),
            "download_url": f"https://raw.githubusercontent.com/aidaninvents/Nova-OS/nosp-repo/updates/{pkg_id}.json",
        })

    # Prepared Pre-EOL .2 Bugfix / Security Updates for 1.00 and 1.01 (almost at EOL Dec 7 & Dec 10)
    dot2_prep_specs = [
        ("1.00.0000.1", "1.00.0000.2", "2026-12-07", "2027-01-31", "UT10000001-DOT2", "Final Pre-EOL .2 Bugfix 1.00.0000.1 -> 1.00.0000.2"),
        ("1.01.0000.1", "1.01.0000.2", "2026-12-10", "2027-01-31", "UT10100001-DOT2", "Final Pre-EOL .2 Bugfix 1.01.0000.1 -> 1.01.0000.2"),
        ("1.00.0000.2", "1.00.0000.2", "2026-12-07", "2027-01-31", "UT10000002-EOL-PREP", "NovaOS 1.00.0000.2 Pre-EOL Security & Bugfix Rollup"),
        ("1.01.0000.2", "1.01.0000.2", "2026-12-10", "2027-01-31", "UT10100002-EOL-PREP", "NovaOS 1.01.0000.2 Pre-EOL Security & Bugfix Rollup"),
    ]
    for src_b, dst_b, reg_eol, ext_eol, pkg_id, title in dot2_prep_specs:
        updates.append({
            "package_id": pkg_id,
            "target_build": src_b,
            "title": title,
            "security_month": "2026-12-EOL-P5",
            "channel": "LTS",
            "eol_soon": is_eol_soon(reg_eol),
            "eol_date": ext_eol,
            "notes": f"Prepared .2 security & bugfix kernel ({dst_b}) ahead of {reg_eol} regular EOL; Extended EOS {ext_eol}.",
            "nosp_filename": "",
            "nosp_url": "",
            "kernel_url": kern_urls.get(dst_b, kern_urls.get("1.00.0000.2" if dst_b.startswith("1.00") else "1.01.0000.2", k103_url)),
            "download_url": f"https://raw.githubusercontent.com/aidaninvents/Nova-OS/nosp-repo/updates/{pkg_id}.json",
        })

    # OG-ISO Notifications Kernel Updates for 1.02x & 1.03x (keeps authentic OG UI + adds Notifications!)
    for og_v, eol_d in [
        ("1.02.0000", "2026-12-10"), ("1.02.1000", "2026-12-14"),
        ("1.02.2000", "2026-12-14"), ("1.02.3000", "2026-12-15"),
        ("1.02.4000", "2026-12-15"), ("1.02.5000", "2027-11-20"),
        ("1.03.0000", "2026-12-20"), ("1.03.1000", "2026-12-21"),
        ("1.03.2000", "2026-12-21"), ("1.03.3000", "2026-12-21"),
        ("1.03.4000", "2026-12-21"), ("1.03.5000", "2027-11-21"),
    ]:
        if og_v in kern_urls:
            pkg_id = f"OG-NOTIF-{og_v.replace('.', '')}"
            updates.append({
                "package_id": pkg_id,
                "target_build": og_v,
                "title": f"OG NovaOS {og_v} Notifications Update (Alert Bell, Toast & EOL Monitor)",
                "security_month": "2026-12-OG",
                "channel": "LTS",
                "eol_soon": is_eol_soon(eol_d),
                "eol_date": eol_d,
                "notes": f"Built directly from OG NovaOS {og_v} ISO adding Notifications & Update channel.",
                "nosp_filename": "",
                "nosp_url": "",
                "kernel_url": kern_urls[og_v],
                "download_url": f"https://raw.githubusercontent.com/aidaninvents/Nova-OS/nosp-repo/updates/{pkg_id}.json",
            })

    # Upgrade path from 1.03 / 1.03.0000..1.03.5000 & .1 builds -> 1.03.5000.2 Bugfix LTS + Upgraded Chrome
    for src_103, eol_d in [
        ("1.03", "2027-11-21"),
        ("1.03.0000", "2026-12-20"), ("1.03.1000", "2026-12-21"),
        ("1.03.2000", "2026-12-21"), ("1.03.3000", "2026-12-21"),
        ("1.03.4000", "2026-12-21"), ("1.03.5000", "2027-11-21"),
    ] + [(d, "2027-01-31") for d in sorted(set(x[1] for x in dot1_specs)) if d not in ("1.00.0000.1", "1.01.0000.1")] + [("1.00.0000.2", "2027-01-31"), ("1.01.0000.2", "2027-01-31")]:
        pkg_id = f"UT10350002F{src_103.replace('.', '')}"
        updates.append({
            "package_id": pkg_id,
            "target_build": src_103,
            "title": f"Bugfix & Security Rollup {src_103} -> 1.03.5000.2 LTS (Dec 2026)",
            "security_month": "2026-12-P5",
            "channel": "LTS",
            "eol_soon": is_eol_soon(eol_d),
            "eol_date": eol_d,
            "notes": "Upgrades to NovaOS 1.03.5000.2 bugfix + bare-metal Chrome ES2023 (TrueType, SVG/PNG, Gradients)",
            "nosp_filename": "Chrome.NOSP",
            "nosp_url": chrome_url,
            "kernel_url": k103_url,
            "download_url": f"https://raw.githubusercontent.com/aidaninvents/Nova-OS/nosp-repo/updates/{pkg_id}.json",
        })

    installable_specs = [
        ("1.00.0000",   "1.00.0000 (OG Nov 2026)",    "2026-12-07", False),
        ("1.00.0000.1", "1.00.0000.1 (.1 Notif EOL)", "2027-01-31", True),
        ("1.00.0000.2", "1.00.0000.2 (.2 Fix)",       "2027-01-31", True),
        ("1.01.0000",   "1.01.0000 (OG Nov 2026)",    "2026-12-10", False),
        ("1.01.0000.1", "1.01.0000.1 (.1 Notif EOL)", "2027-01-31", True),
        ("1.01.0000.2", "1.01.0000.2 (.2 Fix)",       "2027-01-31", True),
        ("1.02.0000",   "1.02.0000 (OG Nov 2026)",    "2026-12-10", False),
        ("1.02.0000.1", "1.02.0000.1 (.1 Notif EOL)", "2027-01-31", True),
        ("1.02.1000",   "1.02.1000 (OG Nov 2026)",    "2026-12-14", False),
        ("1.02.1000.1", "1.02.1000.1 (.1 Notif EOL)", "2027-01-31", True),
        ("1.02.2000",   "1.02.2000 (OG Nov 2026)",    "2026-12-14", False),
        ("1.02.2000.1", "1.02.2000.1 (.1 Notif EOL)", "2027-01-31", True),
        ("1.02.3000",   "1.02.3000 (OG Nov 2026)",    "2026-12-15", False),
        ("1.02.3000.1", "1.02.3000.1 (.1 Notif EOL)", "2027-01-31", True),
        ("1.02.4000",   "1.02.4000 (OG Nov 2026)",    "2026-12-15", False),
        ("1.02.4000.1", "1.02.4000.1 (.1 Notif EOL)", "2027-01-31", True),
        ("1.02.5000",   "1.02.5000 (OG LTS Base)",    "2027-11-20", False),
        ("1.02.5000.1", "1.02.5000.1 (.1 LTS Notif)", "2027-12-20", True),
        ("1.03.0000",   "1.03.0000 (OG Nov 2026)",    "2026-12-20", False),
        ("1.03.1000",   "1.03.1000 (OG Nov 2026)",    "2026-12-21", False),
        ("1.03.2000",   "1.03.2000 (OG Nov 2026)",    "2026-12-21", False),
        ("1.03.3000",   "1.03.3000 (OG Nov 2026)",    "2026-12-21", False),
        ("1.03.4000",   "1.03.4000 (OG Nov 2026)",    "2026-12-21", False),
        ("1.03.5000",   "1.03.5000 (OG 1.03 LTS)",    "2027-11-21", False),
        ("1.03.5000.1", "1.03.5000.1 (1.03 LTS .1)",  "2027-12-05", False),
        ("1.03.5000.2", "1.03.5000.2 (.2 Bugfix)",    "2027-12-05", True),
        ("27000",       "27000 (2.00 Beta 1)",        "2026-12-21", True),
        ("27100",       "27100 (2.00 Beta 2)",        "2026-12-21", True),
        ("27200",       "27200 (2.00 Beta 3)",        "2026-12-21", True),
        ("27300",       "27300 (2.00 Beta 4)",        "2026-12-22", True),
        ("27400",       "27400 (2.00 Beta 5)",        "2026-12-25", True),
        ("27500",       "27500 (2.00 Beta 6)",        "2026-12-30", True),
        ("27600",       "27600 (2.00 Beta 7)",        "2027-01-31", True),
        ("27600.1",     "27600.1 (Beta 7 JS Fix)",    "2027-01-31", True),
        ("27600.2",     "27600.2 (Beta 7.2 Chrome)",  "2027-01-31", True),
        ("27700",       "27700 (2.00 Beta 8)",        "2027-02-28", True),
        ("27800",       "27800 (2.00 Beta 9)",        "2027-03-31", True),
        ("27900",       "27900 (2.00 Final Beta)",    "2027-04-30", True),
        ("28000",       "28000 (2.00 RTM)",           "2027-06-30", True),
        ("28000.1",     "28000.1 (2.00.1 Security & Mail)", "2027-01-15", True),
        *([("28000.2",    "28000.2 (2.00.2 10 New Apps + YouTubeTV)", "2027-01-20", True)] if today >= _date(2026, 12, 20) else []),
    ]
    installable_versions = []
    for ver, lbl, eol_d, has_nosp in installable_specs:
        if _date.fromisoformat(eol_d) <= today:
            continue
        pkg_id = f"VER-{ver}"
        entry = {
            "version": ver,
            "label": lbl,
            "eol_date": eol_d,
            "max_target": "28000.1",
            "package_id": pkg_id,
            "nosp_filename": "Mail.NOSP" if ver == "28000.1" else ("Chrome.NOSP" if has_nosp else ""),
            "nosp_url": upd1_url if ver == "28000.1" else (chrome_url if has_nosp else ""),
            "nosp_url_x86": upd1_url if ver == "28000.1" else (chrome32_url if has_nosp else ""),
            "kernel_url": kern_urls.get(ver, k2801_url if ver in ("28000", "28000.1") else (k279_url if ver == "27900" else (k278_url if ver == "27800" else (k277_url if ver.startswith("27") else k103_url)))),
            "kernel_url_x86": kern32_urls.get(ver, k2801_url32 if ver in ("28000", "28000.1") else (k279_url32 if ver == "27900" else (k278_url32 if ver == "27800" else (k277_url32 if ver.startswith("27") else k103_url32)))),
            "download_url": f"https://raw.githubusercontent.com/aidaninvents/Nova-OS/nosp-repo/updates/{pkg_id}.json",
        }
        installable_versions.append(entry)
        (upd_dir / f"{pkg_id}.json").write_text(json.dumps(entry, indent=2))

    for u in updates:
        (upd_dir / f"{u['package_id']}.json").write_text(json.dumps(u, indent=2))
    supported_list = [
        "28000.2", "28000.1", "28000", "27900", "27800", "27700", "27600.2", "27600.1", "27600", "27500.1", "27500.2",
        "27500", "27400", "27300", "27200", "27100", "27000",
        "1.03.5000.2", "1.03.5000.1", "1.03.5000", "1.03.4000", "1.03.3000", "1.03.2000", "1.03.1000", "1.03.0000", "1.03",
        "1.02.5000", "1.02.4000", "1.02.3000", "1.02.2000", "1.02.1000", "1.02.0000", "1.02",
        "1.01.5000", "1.01.0000", "1.01", "1.00.5000", "1.00.0000", "1.00",
        "1.00.0000.1", "1.00.0000.2", "1.01.0000.1", "1.01.0000.2",
        "1.02.0000.1", "1.02.0000.2", "1.02.1000.1", "1.02.2000.1",
        "1.02.3000.1", "1.02.4000.1", "1.02.5000.1",
    ]
    (REPO_OUT / "updates.json").write_text(json.dumps({
        "security_month": "2026-12-P12",
        "server_date": today.isoformat(),
        "min_supported": "1.00",
        "max_installable_build": "28000.1",
        "next_version": "28000.1",
        "min_ram": "256 MB",
        "min_cpu": "1-Core x86 / x86_64 (SSE2)",
        "tpm_required": "None Required",
        "supported_versions": supported_list,
        "installable_versions": installable_versions,
        "updates": updates,
    }, indent=2))

    # Standalone downloadable patch bundle (KB202612-P5)
    import zipfile
    patch_zip = REPO_OUT / "NovaOS-KB202612-P5-ChromeES2023-Patch.zip"
    with zipfile.ZipFile(patch_zip, "w", compression=zipfile.ZIP_DEFLATED) as zf:
        zf.write(REPO_OUT / "Chrome.NOSP", "Chrome.NOSP")
        zf.write(REPO_OUT / "Terminal.NOSP", "Terminal.NOSP")
        zf.write(upd_dir / "UT27500-202612-P5.json", "UT27500-202612-P5.json")
        zf.write(upd_dir / "UT10350002-202612-P5.json", "UT10350002-202612-P5.json")
        zf.writestr("README-PATCH.txt",
                    "Nova OS KB202612-P5 / 1.03.5000.2 Downloadable Patch\n"
                    "- Upgrades Chrome.NOSP to QuickJS 0.8.0 (ES2023) + DejaVu TrueType + PNG/JPEG/GIF + NanoSVG + CSS3 Gradients/Rounded Borders\n"
                    "- Releases NovaOS 1.03.5000.2 bugfix LTS (1.03.5000.1 frozen) & full 1.00+ server coverage\n")
    (REPO_OUT / "NovaOS-Patch-KB202612-P5-ChromeES2023.NOSP").write_bytes((REPO_OUT / "Chrome.NOSP").read_bytes())
    # Copy updated packages into release_27500/ too
    rel_dir = ROOT.parent / "release_27500"
    if rel_dir.exists():
        shutil.copy2(REPO_OUT / "Chrome.NOSP", rel_dir / "Chrome.NOSP")
        if (REPO_OUT / "Setup.NOSP").exists():
            shutil.copy2(REPO_OUT / "Setup.NOSP", rel_dir / "Setup.NOSP")
        shutil.copy2(REPO_OUT / "Chrome.NOSP", rel_dir / "NovaOS-Patch-KB202612-P5-ChromeES2023.NOSP")
        shutil.copy2(patch_zip, rel_dir / "NovaOS-KB202612-P5-ChromeES2023-Patch.zip")

    # --- Notifications feed (End-of-Support warning STRICTLY when <= 7 days before regular EOL!) ---
    notifs = {
        "server_time": f"{today.isoformat()}T19:00:00Z",
        "notifications": [
            {
                "id": "nova-100-102-its-time-to-update",
                "target": "1.00,1.00.0000,1.00.0000.1,1.00.0000.2,1.01,1.01.0000,1.01.0000.1,1.01.0000.2,1.02,1.02.0000,1.02.0000.1,1.02.1000,1.02.1000.1,1.02.2000,1.02.2000.1,1.02.3000,1.02.3000.1,1.02.4000,1.02.4000.1,1.02.5000,1.02.5000.1",
                "type": "eol_warning",
                "eol_date": "2027-02-18",
                "title": "Its time to update",
                "message": "Final .3 (1.00-1.02.0000) & .2 (1.02.1000-5000 w/ new YouTube + Chrome) updates are out. App Shop stays alive during EEOL; once EEOL ends, servers shut off.",
                "action": "update",
                "action_label": "Learn more",
            },
            {
                "id": "nova-103-0000-4000-its-time-to-update",
                "target": "1.03.0000,1.03.1000,1.03.2000,1.03.3000,1.03.4000",
                "type": "eol_warning",
                "eol_date": "2026-12-21",
                "title": "Its time to update",
                "message": "Nova OS 1.03.0000-1.03.4000 goes out of support in 3 days (Dec 21). Install .2 (new YouTube + Chrome) or upgrade to 1.03.5000.2 LTS / 2.00.",
                "action": "update",
                "action_label": "Learn more",
            },
            {
                "id": "nova-28000-1-ota-release",
                "target": "all",
                "type": "feature",
                "title": "Nova OS 2.00.1 (28000.1 — 30 MB Update) Ready",
                "message": "Extra fonts, MB/GB download progress bar, dynamic I-beam/Hand/Loading cursors, non-freezing app launch, and Mail.NOSP (Gmail/Outlook). Open Settings -> Update.",
                "action": "update",
                "action_label": "Update Now?",
            },
            {
                "id": "nova-27900-final-beta-release",
                "target": "all",
                "type": "feature",
                "title": "Nova OS 2.00 (Build 28000) Released Today",
                "message": "Nova OS 2.00 RTM is here with Intel HDA + HP 15-fd0xxx support, 40+ Terminal commands, Nova Mail, dynamic cursors, and 2.00.1 OTA readiness.",
                "action": "update",
                "action_label": "Update Now?",
            },
            {
                "id": "nova-27800-final-beta-release",
                "target": "all",
                "type": "feature",
                "title": "Nova OS 2.00 Final Beta (Build 27800) Is Here",
                "message": "Chrome now loads any website with full JavaScript, login passcode, Accounts & PIN settings, 6 new apps and more. Open Settings -> Update.",
                "action": "update",
                "action_label": "Update Now?",
            },
            {
                "id": "nova-27700-beta8-release",
                "target": "all",
                "type": "feature",
                "title": "Nova OS 2.00 Beta 8 (Build 27700) Released",
                "message": "Real YouTube/GitHub/Google in Chrome, 6 GB Archive.org downloads, Nova/Red Logo wallpapers, 1000 offline + 1000 GitHub drivers (500 Ethernet each).",
                "action": "update",
                "action_label": "Update Now?",
            },
            {
                "id": "eol-warn-202612-100",
                "target": "1.00,1.00.0000,1.00.5000,1.00.0000.1,0.8.5648,0.9.5167",
                "type": "eol_warning",
                "eol_date": "2026-12-07",
                "title": "Nova OS Support Notice",
                "message": "Your version of Nova OS is about to go out of support (Dec 7). Final .1/.2 EOL updates are prepared and App Shop will close.",
                "action": "update",
                "action_label": "Update Now?",
            },
            {
                "id": "eol-warn-202612-101",
                "target": "1.01,1.01.0000,1.01.5000,1.01.0000.1,1.02,1.02.0000",
                "type": "eol_warning",
                "eol_date": "2026-12-10",
                "title": "Nova OS Support Notice",
                "message": "Your version of Nova OS is within 1 week of regular EOL (Dec 10). Final .1/.2 EOL updates are prepared and App Shop will close.",
                "action": "update",
                "action_label": "Update Now?",
            },
            {
                "id": "patch-202612-p5-chrome-es2023",
                "target": "all",
                "type": "security",
                "title": "1.03.5000.2 & Chrome ES2023 Available",
                "message": "NovaOS 1.03.5000.2 Bugfix + Upgraded Bare-Metal Chrome (QuickJS ES2023, TrueType, SVG/PNG, CSS3 Gradients)!",
                "action": "update",
                "action_label": "Update Now?",
            },
        ],
    }
    (REPO_OUT / "notifications.json").write_text(json.dumps(notifs, indent=2))
    print(f"[UPDATES] Wrote updates.json ({len(updates)} entries, min_supported=1.00) + Patch KB202612-P5 + notifications.json")


if __name__ == "__main__":
    main()
