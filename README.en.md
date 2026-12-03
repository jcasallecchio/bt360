<p align="center">
  <img src="assets/blue360_banner.jpg" alt="Blue360 — Bluetooth controllers & headphones for Xbox 360" width="840" />
</p>

<p align="center">
  <a href="README.md">Español</a> · <strong>English</strong>
</p>

<p align="center">
  <a href="https://github.com/sebastian09781/bt360/releases/latest">
    <img src="https://img.shields.io/github/v/release/sebastian09781/bt360?label=Download%20Blue360&color=1F7AE0&style=for-the-badge" alt="Download Blue360" />
  </a>
  <img src="https://img.shields.io/badge/Xbox%20360-RGH%20%7C%20JTAG%20%7C%20ABadAvatar-7CC21E?style=for-the-badge" alt="Xbox 360 RGH JTAG ABadAvatar" />
  <a href="LICENSE.md">
    <img src="https://img.shields.io/badge/License-MIT%20%2F%20Non--Commercial-2B3137?style=for-the-badge" alt="License" />
  </a>
</p>

# Blue360

**Blue360** is a free, open-source plugin and companion app for homebrew **Xbox 360** consoles (**RGH**, **JTAG**, and **ABadAvatar**). Plug in a USB Bluetooth adapter to use **Bluetooth controllers** (up to 4 players), **wired USB controllers**, and **Bluetooth headphones or speakers** in any game and dashboard.

> Fork of **[BT360 by Tupapa2712](https://github.com/Tupapa2712/bt360)** maintained by **Juan Sebastian Rodríguez Casas** ([sebastian09781](https://github.com/sebastian09781)). Filenames (`bt360.xex`, `bt360_theme.cfg`, etc.) keep their original names so existing `launch.ini` configs and pairings continue working.

## Quick Install

1. Download `Blue360_v3.1.zip` from **[Releases](https://github.com/sebastian09781/bt360/releases/latest)**.
2. Copy `bt360.xex` to `Hdd1:\bt360.xex` and add it to `Hdd1:\launch.ini`:
   ```ini
   [Plugins]
   plugin1 = Hdd:\bt360.xex
   ```
3. Copy `Apps\Blue360\default.xex` to `Hdd1:\Apps\Blue360\default.xex`.
4. Reboot your console, plug in a USB Bluetooth adapter (e.g. **CSR8510 A10**), and launch **Blue360**.

## Daily Controls

- **Volume in any game:** press the **Xbox Guide** button and move the **right stick up/down**.
- **Mute / Unmute:** open the **Xbox Guide** and **press the right stick (R3)**.
- **Power off Bluetooth pad:** hold the **Guide / PS button for 2.5 seconds**.
- **PS3 DualShock 3 pairing:** plug in via USB cable for 2–3 seconds first, unplug, then press **PS**.
- **Logs (`Hdd1:\bt360.log`):** turn off Bluetooth headphones before copying the log over FTP.

## Licensing & Credits

See **[LICENSE.md](LICENSE.md)** and **[README.md](README.md#cr%C3%A9ditos-y-licencias)**: fork contributions are licensed under **MIT**; **BlueKitchen BTstack** (`third_party/btstack/LICENSE`) is free **for non-commercial use only**; the original `Tupapa2712/bt360` codebase has no license file and stays under its author's terms.
