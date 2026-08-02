# ClawdIO Daemon

The daemon is the piece of software that connects Claude Code (running on your PC) to the physical ESP32 mascot. It runs locally, reads your Claude session's activity and token usage, and exposes all of that through a small HTTP server that the ESP32 polls continuously to decide which animation/expression to show on the display.

In short, the daemon does three things:

* **Collects** — watches the local Claude Code activity JSONL file (`jsonl_watcher.py`) and, optionally, queries the Anthropic API (`collector.py`) to get real session/weekly token usage.
* **Serves** — exposes that state over HTTP (`server.py`) at `/api/status`, in the lightweight JSON format the ESP32 firmware expects.
* **Announces itself** — responds to a UDP discovery broadcast (`discovery.py`) so the ESP32 can find the daemon's IP on the local network automatically, with no manual configuration.

---

## How to run it

There are two ways to use the daemon day to day. For normal use, the first is recommended.

### 1. ClawdIO Desktop (recommended for most users)

A dark-themed system tray app called **ClawdIO** that replaces the terminal for everyday use.

1. Download the latest installer from the project's [GitHub Releases](../../releases) page.
2. Run the installer (`ClawdIOSetup.exe` or similar). It installs per-user, doesn't require admin rights, and installs to `%LOCALAPPDATA%\Programs\ClawdIO`.
3. During install, leave "Start with Windows" checked (checked by default) so ClawdIO comes up minimized every time you boot your PC.
4. Done — ClawdIO sits in the system tray, running in Automatic mode (real usage: local JSONL + Anthropic API polling) as soon as it opens. Click the tray icon to open the window and switch modes (Gallery, Custom) at any time. Closing the window minimizes to the tray instead of exiting the process.

### 2. Terminal CLI (Rich)

The original text-mode interface is still available for anyone who prefers a terminal, or is on a dev machine where they'd rather not install anything:

```
run_cli.bat
```

or, manually:

```
pip install -r requirements.txt
python cli.py
```

The CLI has the same three modes as ClawdIO Desktop (Automatic, Gallery, Custom), navigable from a terminal menu.

---

## Development setup

Inside the `daemon/` folder:

```
pip install -r requirements.txt
```

Then run either interface directly:

```
python cli.py             # Terminal CLI (Rich)
python gui/app_gui.py     # ClawdIO GUI (PyQt6)
```

### Building the installer yourself

The Windows installer is generated from the repository root:

```
pwsh installer/build.ps1
```

This packages the GUI with PyInstaller and builds the installer with Inno Setup. You need [Inno Setup](https://jrsoftware.org/isdl.php) installed separately on the build machine. The final installer executable is written to `installer/dist/`.

---

## Configuration

The daemon reads the following environment variables (can also use a `.env` file in the `daemon/` folder):

| Variable | Default | Description |
| :--- | :--- | :--- |
| `CLAWDIO_PORT` | `52943` | Port for the local HTTP server (`/api/status`) that the ESP32 polls. |
| `CLAWDIO_POLL_INTERVAL` | `300` (seconds) | Interval between Anthropic API queries to refresh real token usage. |

---

## How it works

* **HTTP server** — `/api/status`, on port `52943` by default, is polled repeatedly by the ESP32 and returns a lightweight JSON payload with session/weekly usage (`s`, `w`), time until reset (`sr`, `wr`), current activity (`act`), and a few other fields.
* **UDP discovery** — on port `52944`, the daemon listens for a broadcast (`CLAWDIO_DISCOVER`) sent by the ESP32 and replies with `CLAWDIO_HERE:<port>`, letting the device find the daemon's IP on the local network automatically, with no manual IP configuration needed.
* **Claude Code credentials** — the access token is read directly from Claude Code's own credential files, in this order (`credentials.py`):
  * `~/.claude/.credentials.json`
  * `%LOCALAPPDATA%\Claude\.credentials.json` (Windows)
  * `%APPDATA%\Claude\.credentials.json` (Windows)

  If no token is found, run `claude login` to authenticate Claude Code normally — the daemon reuses that same session.

---

## License

This project is open source. See [`LICENSE`](../LICENSE) in the repository root (MIT).
