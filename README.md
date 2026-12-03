<p align="center">
  <img src="assets/bt360_banner.jpg" alt="Blue360 — Bluetooth for Xbox 360" width="820" />
</p>

# Blue360

**Blue360** is a free, open-source plugin and companion app for **Xbox 360** (**ABadAvatar**, **RGH** and **JTAG**).
Plug a USB Bluetooth adapter into the console to use **Bluetooth controllers**, **wired USB controllers** (up to **4 players**) and **Bluetooth headphones or speakers**, all managed from a simple Xbox 360-style app.

> This is a fork of **[BT360 by Tupapa2712](https://github.com/Tupapa2712/bt360)**. All credit for the original project goes to its author; this fork focuses on reconnection reliability, feedback and polish.

---

## What this fork adds

- **Reliable reconnection:** controllers and headphones reconnect on their own when you turn them back on, even while audio is playing (fixes a Bluetooth stack issue where a continuous A2DP stream blocked new connections and searches).
- **Clear feedback while searching and connecting:** progress bar, countdown, "Connecting…", "Connected" / "No response" states with sounds.
- **Volume you can hear:** a short tone in the headphones on every volume step (its pitch rises with the level), plus an on-screen notice when muting.
- **Three languages:** Spanish, English and Portuguese, for the app and for the console notifications (Settings → Language).
- **Headphone options:** choose which headphones connect first at power-on, or turn automatic reconnection off.
- **Guide button like a real 360 pad:** press once to open the Guide; hold it for 2.5 s to turn the Bluetooth controller off.
- **Controller tester with a full Xbox 360 controller drawing**, battery level for PlayStation controllers (Bluetooth and wired), and a QR code to this repository in About.
- **No Microsoft assets:** menu sounds are synthesized, button sprites are drawn from scratch and the UI font is [Selawik](https://github.com/microsoft/Selawik) (SIL OFL 1.1).

## Controls

- **Volume:** open the Xbox Guide and move the **right stick up/down**; **press the right stick** to mute or unmute.
- **Turn a Bluetooth controller off:** hold the **Guide/PS button** for 2.5 seconds.

---

## How to install

You need two files: **`bt360.xex`** (the plugin, runs in the background) and **`bt360_manager.xex`** (the app).

> The app is now called **Blue360**, but the file names (`bt360.xex`, `bt360_manager.xex`) and the settings files on `Hdd1:\` keep their old `bt360` names, so existing `launch.ini` entries and saved pairings keep working.

1. Copy `bt360.xex` to `Hdd1:\bt360.xex` and add it to a free plugin slot in DashLaunch (`launch.ini`):
   ```ini
   [Plugins]
   plugin1 = Hdd1:\bt360.xex
   ```
2. Copy `bt360_manager.xex` to a folder such as `Hdd1:\Apps\Blue360\` and open it from Aurora or XeXMenu.
3. Plug in a USB Bluetooth adapter, open Blue360, put your controller or headphones in pairing mode and search.
   - *Original PS3 controllers:* plug it in with a USB cable for a couple of seconds, unplug it and press PS.

## Building

Requires the Xbox 360 SDK (XDK) on Windows and Python 3 with Pillow, NumPy, segno and PyMuPDF (only to regenerate UI assets).

```bat
build.bat                      :: plugin  -> build\bt360.xex
manager\build_manager.bat      :: app     -> build\bt360_manager.xex
python tools\bake_ui_atlas.py      :: fonts, icons, QR
python tools\bake_color_sprites.py :: A/B/X/Y, Guide sprites and the controller drawing
python tools\bake_sfx.py           :: menu sounds
```

---

## Tested hardware

- **Console:** Xbox 360 Slim RGH.
- **Bluetooth adapter:** CSR8510 A10 (Bluetooth 4.0). Some cheap clones of this adapter can drop off USB under heavy use.
- **Controllers:** Xbox Wireless Controller (Bluetooth LE), original PS3 DualShock 3 (Bluetooth and USB), GameSir (USB and 2.4 GHz dongle).
- **Audio:** Samsung Galaxy Buds Live and generic Bluetooth speakers/headphones.

Other controllers (DualShock 4, DualSense, Switch Pro…) are supported in code but not yet tested. Reports are welcome in [Issues](https://github.com/sebastian09781/bt360/issues).

---

## Credits

- **[Tupapa2712 — BT360](https://github.com/Tupapa2712/bt360)** — original project this fork is based on
- **Juan Sebastian Rodríguez Casas ([sebastian09781](https://github.com/sebastian09781))** — this fork
- **[BlueKitchen BTstack](https://github.com/bluekitchen/btstack)** — Bluetooth stack (see `third_party/btstack/LICENSE`)
- **Bluedroid SBC** — Bluetooth audio codec
- **BlueRetro** — CSR8510 link settings reference
- **[InvoxiPlayGames — UsbdSecPatch](https://github.com/InvoxiPlayGames/UsbdSecPatch)** — Xbox 360 USB research
- **[EinTim23 — hiddriver360](https://github.com/EinTim23/hiddriver360)** and **JoaoCarlosPereira/xbox360-bluetooth** — controller driver research
- **Trinculo54/XB360_DASH** — Settings menu layout reference
- **[Selawik](https://github.com/microsoft/Selawik)** (SIL OFL 1.1), **Material Design Icons** and **Simple Icons** — font and icons
- **Controller drawing: Grumbel ([Open Clip Art](https://openclipart.org/), CC0)** — the Xbox 360 controller in the tester (`tools/icons/xbox360_gamepad_cc0.svg`)

Xbox and Xbox 360 are trademarks of Microsoft. This project is not affiliated with or endorsed by Microsoft.
