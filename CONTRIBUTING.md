# Contributing to ClawdIO

Thanks for considering a contribution! ClawdIO has two independent halves — pick whichever matches what you're changing.

## Firmware (`src/`)

* Toolchain: [PlatformIO](https://platformio.org/), Arduino core for ESP32.
* Copy `src/config/secrets.example.h` to `src/config/secrets.h` and fill in your own WiFi/daemon settings before building — never commit `secrets.h`.
* Build/flash: `pio run -t upload`. Logs: `pio device monitor`.
* Keep the display engine's frame budget in mind (target 60+ FPS) — avoid blocking calls in the render/animation path.
* New mascot states go through: `src/state/app_state.h` (enum) → `src/state/state_machine.cpp` (transition logic) → `src/animation/anim_registry.cpp` (animation mapping). Update the state table in [docs/architecture.md](docs/architecture.md) too.

## Daemon / desktop app (`daemon/`)

* Python 3.12+. `pip install -r daemon/requirements.txt`.
* Run the CLI (`python cli.py`) or the GUI (`python gui/app_gui.py`) directly during development.
* The HTTP/UDP protocol (`server.py`, `discovery.py`) is consumed by the firmware — if you change the JSON payload shape or the discovery port, update the firmware side and [daemon/README.md](daemon/README.md) in the same PR.
* GUI changes: keep the three modes (Automatic, Gallery, Custom) behaving the same way in both the tray app and the CLI.

## Sprite pipeline (`assets/converter/`)

New expressions/animations start as AI-generated art, then go through `assets/converter/sprite_converter.py` to crop, align, and RLE-compress into a firmware-ready header in `assets/generated/`. See the script's docstring for the expected input format.

## Pull requests

* Keep PRs focused — firmware and daemon changes in the same PR are fine only when one genuinely depends on the other (e.g. a protocol change).
* Describe what you tested (which board, which OS) — this project spans embedded and desktop, so "works on my machine" needs the machine specified.

## Reporting issues

Open a GitHub issue with steps to reproduce. For firmware bugs, include the board variant and any serial monitor output; for daemon/GUI bugs, include your OS and Python version.
