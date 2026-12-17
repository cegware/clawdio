<div align="center">
  <img src="imgs/product_3.png" alt="Clawdio Banner" width="800"/>

  # Clawdio
  **Your Claude Code Desktop Companion**

  [![License: MIT](https://img.shields.io/badge/License-MIT-yellow.svg)](LICENSE)
  [![Platform: ESP32-C3](https://img.shields.io/badge/platform-ESP32--C3-blue)](#hardware)
  [![Made with PlatformIO](https://img.shields.io/badge/firmware-PlatformIO-orange)](https://platformio.org/)
</div>

Bring your desktop to life with **Clawdio**, an open-source animated companion that monitors your **Claude Code** usage in real time.

Powered by an **ESP32 SuperMini C3** and a **GC9A01 round display**, Clawdio reacts to your coding activity with expressive pixel-art animations, making your token usage fun and easy to monitor at a glance.

Whether you're coding for hours or waiting for your weekly reset, Clawdio always lets you know how your Claude session is doing.

No cloud account, no subscription, no app store. It's a local HTTP server talking to a $5 microcontroller over your own WiFi network.

---

## Features

<div align="center">
  <img src="imgs/product_4.png" alt="Clawdio Features" width="600"/>
</div>

* **24 unique animated expressions** reacting to your Claude Code activity.
* **Real-time usage monitoring**: A progress arc around the screen shows session (5h) and weekly (7d) quota usage.
* **Automatic monitoring mode** and **Custom mode**.
* **Windows desktop companion application** (Runs silently in the system tray).
* **Auto-start with Windows**.
* **Bilingual out of the box** (English and Portuguese support).
* **USB-C powered** (ESP32 SuperMini C3).
* **Safe local communication** between the PC application and the ESP32 (No cloud needed).
* **Beautiful pixel-art animations** running at 60+ FPS on a custom display engine.
* **Lightweight and easy to install**.
* **Fully Open Source**.

---

## Animated Expressions

Clawdio comes alive with **24 different reactions**, making it feel like a real desktop companion.

<div align="center">
  <img src="imgs/expressions_en.png" alt="Clawdio Expressions Reference Sheet" width="800"/>
</div>

---

## Privacy First

Clawdio communicates **locally** between your computer and the ESP32 over your WiFi/USB.
No external servers are required. No token usage data is uploaded anywhere.

---

## Hardware

<div align="center">
  <img src="imgs/product_1.jpg" alt="Clawdio Hardware" width="400"/>
  <img src="imgs/product_2.jpg" alt="Clawdio Assembly" width="400"/>
</div>

* **ESP32 SuperMini C3** (RISC-V 32-bit, WiFi built-in, USB-C)
* **GC9A01 Round LCD Display** (1.28", 240x240, SPI)
* **USB-C cable** (Power + flashing)
* **3D printed enclosure** (Download from [MakerWorld](https://makerworld.com/pt/models/3124939-clawdio-your-claude-code-companion#profileId-3525778))
* A few short wires (No resistors or level shifters needed, runs straight off 3.3V)

### Wiring Diagram

| GC9A01 pin | ESP32-C3 pin | Type |
|---|---|---|
| VDD | 3.3V | Power |
| GND | GND | Ground |
| SCL | GPIO 4 | SPI clock |
| SDA | GPIO 5 | SPI data (MOSI) |
| CS | GPIO 6 | Control |
| DC | GPIO 7 | Control |
| RST | GPIO 10 | Control |

---

## Easy Assembly & Installation

### 1. The Hardware
1. **Wire the display** to the ESP32-C3 following the table above.
2. **Flash the firmware** using PlatformIO or web flasher. (You can download the compiled `firmware.bin` from the [Releases](../../releases) page).
3. **Print the enclosure** (files available on [MakerWorld](https://makerworld.com/pt/models/3124939-clawdio-your-claude-code-companion#profileId-3525778)) and seat the components.

<div align="center">
  <img src="imgs/product_5.png" alt="Setup" width="600"/>
</div>

### 2. The Software (Windows)
Clawdio includes an easy-to-install Windows companion application.
1. Download the latest `Clawdio_Installer.exe` from the [Releases](../../releases) page.
2. Run it (no admin rights needed).
3. It starts automatically with Windows and sits in the system tray.

### 2b. The Software (macOS, from source)
The same companion app runs on macOS from source (Python 3.12 recommended). From the repository folder:
```bash
daemon/run.sh            # start in the background (sets up daemon/.venv on first run)
daemon/run.sh status     # or: stop, restart, logs, --fg (foreground)
```
On macOS, Claude Code keeps its login in the Keychain (item `Claude Code-credentials`); the app reads it from there, so just make sure you are logged in with `claude`. macOS may ask once to allow access to that Keychain item.

### 3. The WiFi Setup Portal
Clawdio has a self-hosted WiFi setup portal.
1. If it has no WiFi credentials, it broadcasts a network named **`ClawdIO-Setup`**.
2. Connect to it via phone or PC.
3. Pick your home network, enter the password, and you are good to go!

---

## For Developers

<div align="center">
  <img src="imgs/product_6.png" alt="Development" width="600"/>
</div>

### Building the Firmware
The firmware is built with [PlatformIO](https://platformio.org/).
```bash
# Build and flash
pio run -t upload
# Watch logs
pio device monitor
```

Before building, copy `src/config/secrets.example.h` to `src/config/secrets.h` (it is git-ignored). WiFi credentials there are optional, since the setup portal can provide them. Set `API_ENDPOINT` to your PC's address if the ESP32 and the PC are on different subnets or VLANs: automatic discovery uses UDP broadcast and cannot reach across them.

The clock used for the greetings defaults to GMT-3. Change `TIME_ZONE` in `src/config/config.h` to a [POSIX TZ string](https://github.com/nayarsystems/posix_tz_db/blob/master/zones.csv) for your region, e.g. `"CET-1CEST,M3.5.0,M10.5.0/3"` for Central Europe.

### Building the Windows Installer
If you want to build the `.exe` yourself instead of downloading from Releases:
```powershell
pwsh installer/build.ps1
```
*(Requires PyInstaller and Inno Setup installed).*

---

## Open Source & Credits

Both the firmware and the Windows application are completely open source. The firmware and desktop application were developed with the assistance of **Claude**, showcasing Claude Code in the creation of its own desktop companion.

Contributions, ideas, bug reports, and feature requests are always welcome!

### Credits
This project was inspired by several amazing community projects.

* **ESP32 SuperMini Holder**: The internal mounting system was designed using the excellent [Slim Case for ESP32-C3 Super Mini](https://makerworld.com/pt/models/1212573-slim-case-for-esp32-c3-super-mini) by **scross01**. Thank you for making this available!
* **Claude Usage Monitoring**: The desktop monitoring logic and GUI base was inspired by the [Claudial](https://github.com/Moge800/Claudial) project by **Moge800**. Special thanks for the inspiration!

---

## Why Clawdio?

<div align="center">
  <img src="imgs/product_7.png" alt="Clawdio Desk" width="800"/>
</div>

Clawdio transforms a simple token monitor into a fun desktop companion with personality.
Instead of checking usage statistics manually, you'll always know how your Claude Code session is doing through expressive animations, making your workspace a little more alive every day.

**Happy printing!**
