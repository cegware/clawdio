# Architecture

ClawdIO is a physical desk companion (mascot) based on the ESP32-C3 Super Mini microcontroller paired with a 1.28" round GC9A01 display. Its purpose is to reflect the status, activity, and token/API usage of an AI assistant (Claude) through expressive animations and hardware indicators.

---

## 1. Components

### Hardware
* **Microcontroller:** ESP32-C3 Super Mini (32-bit RISC-V).
* **Display:** GC9A01 TFT LCD, 1.28" (240×240 px, SPI interface).
* **Connectivity:** built-in WiFi for communication with the local network.

### Firmware
* **Framework:** PlatformIO + Arduino Core for ESP32.
* **Display engine:** built from scratch with double-buffering and a dirty-region compositor to keep performance high (60+ FPS). Renders the gauge, RLE sprites, text, and status indicators.
* **Animation engine:** manages sprites (128×128), using real-time RLE decompression straight from flash memory.
* **State machine:** reactive architecture driven by API events and token metrics.

---

## 2. UI/UX

* **Boot animation:** custom logo (ANTHRIVE) with fade-in/fade-out transition on startup.
* **Token gauge:** a progressive arc around the screen, shifting green → yellow → red as LLM usage quota approaches the limit.
* **Usage metrics:** current consumption percentage (e.g. 20%) and a countdown timer to the next quota reset.
* **Focus mode:** an intelligent UI system that detects errors, WiFi issues, or a pending connection. In these scenarios the UI hides the usage gauge and secondary text, expanding focus to just the mascot at the center with vivid status alerts (e.g. "CONNECTING...", "API ERROR").
* **Smart bounding box on sprites:** the firmware is fed by AI-generated images that go through a Python processing pipeline which mathematically crops around the character's center of gravity, removing white borders, AI-generation grid lines, and size jitter — keeping animations pixel-perfect and aligned.

---

## 3. State machine and expressions

The system has exactly **20 unique states**, each mapped to a specific animation (with entry transitions) and screen brightness level. Based on `src/state/app_state.cpp`:

| State (`app_state_t`) | Main animation | Entry animation | Brightness | Trigger |
| :--- | :--- | :--- | :--- | :--- |
| **`STATE_BOOT`** | `ANIM_IDLE` | - | Max | Hardware initialization. |
| **`STATE_CONNECTING_WIFI`** | `ANIM_THINKING` | - | Max | Attempting to connect to the network. (Triggers Focus mode.) |
| **`STATE_WIFI_FAILED`** | `ANIM_SAD` | - | Max | Connection failed or no network (offline). (Triggers Focus mode.) |
| **`STATE_IDLE`** | `ANIM_IDLE` | - | Max | Default state, no activity, usage is normal. |
| **`STATE_THINKING`** | `ANIM_THINKING` | - | Max | Local API reports `thinking` activity (AI reasoning). |
| **`STATE_READING`** | `ANIM_READING` | - | Max | Local API reports `reading` activity (reading long files). |
| **`STATE_WORKING`** | `ANIM_WORKING` | - | Max | Local API reports `writing` activity (generating text/code). |
| **`STATE_COMPILING`** | `ANIM_COMPILING` | - | Max | Local API reports `building` activity (compiling/testing). |
| **`STATE_ANSWER_FINISHED`** | `ANIM_HAPPY_EYES` | `ANIM_SURPRISED` | Max | Activity switched to `done` (AI finished responding). It's surprised, then happy-eyed for 3s. |
| **`STATE_LOW_TOKENS`** | `ANIM_LOW_TOKENS` | - | Max | Token quota reaches the warning threshold. Cautious posture. |
| **`STATE_SAD`** | `ANIM_SAD` | - | Max | Token quota running low. The mascot gets sad. |
| **`STATE_ENDING`** | `ANIM_ENDING` | - | Max | Token quota reaches critical level. |
| **`STATE_OVERLOADED`** | `ANIM_OVERLOADED` | - | Max | Quota reached or exceeded 100%. Mascot is overloaded. |
| **`STATE_ERROR`** | `ANIM_ERROR` | - | Max | API returned an error (`activity = error`) or the JSON payload is malformed. |
| **`STATE_YAWNING`** | `ANIM_YAWNING` | - | Max | Auto-triggered after a few minutes with no new activity. |
| **`STATE_SLEEPING`** | `ANIM_SLEEPING` | - | **Dimmed** | Triggered after yawning if inactivity continues. Screen dims to save power. |
| **`STATE_CELEBRATION`** | `ANIM_CELEBRATION` | `ANIM_JUMPING_JOY` | Max | Triggered on a weekly quota reset. Jumps for joy, then celebrates. |
| **`STATE_LOVE`** | `ANIM_LOVE` | - | Max | Triggered on the **first message of the day** (`first_message_today` flag). Shows hearts. |
| **`STATE_HAPPY`** | `ANIM_HAPPY` | - | Max | Post-celebration happy condition. |
| **`STATE_COOL`** | `ANIM_COOL` | - | Max | Easter egg: happens randomly when the user has plenty of free quota left. Puts on sunglasses. |

---

## 4. Backend integration

* **Local daemon (Python):** runs a local server that queries the LLM service/platform to extract usage data. See [daemon/README.md](../daemon/README.md).
* **JSON protocol:** the ESP32 board continuously polls the local API and receives a lightweight JSON payload:
  * `s` and `w`: session and weekly usage (%)
  * `sr` and `wr`: session and weekly reset countdown (minutes)
  * `act`: current activity
* The ESP32 deserializes the payload and feeds those events into the state machine to evaluate the next behavior.

---

## 5. Installable app (ClawdIO Desktop)

The Python daemon originally only ran from a terminal (`cli.py`), which is fine for technical use but adds friction for anyone who just wants to plug the mascot in and leave it running. To lower that barrier, the project has a second front-end for the same daemon: a desktop GUI called **ClawdIO**, aimed at making the daemon accessible to non-technical users, without a terminal, manual `pip install`, or command-line knowledge.

### GUI structure

The interface is built with **PyQt6** (`daemon/gui/app_gui.py`) and runs as a system tray app, with a dark theme, mirroring the same three modes already present in the CLI:

| Mode | Behavior |
| :--- | :--- |
| **Automatic** | Real usage: watches the local Claude Code JSONL file and periodically polls the Anthropic API. This is the default mode, started automatically when the app opens. |
| **Gallery** | Lets you browse and manually send any of the 22 mascot expressions to the device, for testing/demos. |
| **Custom** | Locks a single fixed expression, or builds a timed loop cycling through several chosen expressions. |

Closing the window minimizes the app to the system tray instead of terminating the process — the daemon (HTTP server + UDP discovery) keeps running in the background. The app also accepts a `--minimized` flag, used to open silently already minimized in the tray, without showing the main window.

### Distribution

The app is distributed as a **Windows installer** (packaged with PyInstaller and Inno Setup), published as a **GitHub Release** asset. The installer runs per-user (no admin permission required), installs to `%LOCALAPPDATA%\Programs\ClawdIO`, creates a Start Menu shortcut, and offers — checked by default — the "Start with Windows" option, which registers the app to open minimized alongside the OS. The installer build is automated via GitHub Actions, triggered on version tags, removing the need to build the package manually for each release.
