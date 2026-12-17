#!/bin/bash
# Runs the Clawdio desktop app (daemon + menu bar icon) on macOS or Linux.
#
#   daemon/run.sh            start in the background (the terminal can be closed)
#   daemon/run.sh --fg       start in the foreground, logs in the terminal
#   daemon/run.sh stop       stop the app
#   daemon/run.sh restart    restart it (e.g. after updating the code)
#   daemon/run.sh status     tell whether it is running
#   daemon/run.sh logs       follow the log
#
# On first run it creates the Python environment (daemon/.venv) and installs
# the dependencies; it reinstalls them when requirements.txt changes.

set -euo pipefail

DAEMON_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
REPO_DIR="$(dirname "$DAEMON_DIR")"
VENV="$DAEMON_DIR/.venv"
PY="$VENV/bin/python"
APP="$DAEMON_DIR/gui/app_gui.py"
REQS="$DAEMON_DIR/requirements.txt"
STAMP="$VENV/.requirements-installed"
if [ "$(uname)" = "Darwin" ]; then
    LOG="$HOME/Library/Logs/clawdio.log"
else
    LOG="${XDG_STATE_HOME:-$HOME/.local/state}/clawdio/clawdio.log"
fi

pids() { pgrep -f "$APP" || true; }

ensure_venv() {
    if [ ! -x "$PY" ]; then
        echo "Creating the Python environment..."
        if command -v uv >/dev/null 2>&1; then
            uv venv --quiet --python 3.12 "$VENV"
        else
            python3 -m venv "$VENV"
        fi
    fi
    if [ ! -f "$STAMP" ] || [ "$REQS" -nt "$STAMP" ]; then
        echo "Installing dependencies..."
        if command -v uv >/dev/null 2>&1; then
            uv pip install --quiet --python "$PY" -r "$REQS"
        else
            "$PY" -m pip install --quiet -r "$REQS"
        fi
        touch "$STAMP"
    fi
}

start() {
    if [ -n "$(pids)" ]; then
        echo "Clawdio is already running (PID $(pids | tr '\n' ' '))."
        return 0
    fi
    ensure_venv
    cd "$REPO_DIR"
    if [ "${1:-}" = "--fg" ]; then
        exec "$PY" "$APP"
    fi
    mkdir -p "$(dirname "$LOG")"
    nohup "$PY" "$APP" >>"$LOG" 2>&1 </dev/null &
    disown
    sleep 2
    if [ -n "$(pids)" ]; then
        echo "Clawdio started (PID $(pids | tr '\n' ' ')). Log: $LOG"
    else
        echo "Clawdio exited on startup. End of the log:" >&2
        tail -n 20 "$LOG" >&2
        exit 1
    fi
}

stop() {
    local p
    p="$(pids)"
    if [ -z "$p" ]; then
        echo "Clawdio is not running."
        return 0
    fi
    kill $p
    for _ in 1 2 3 4 5; do
        [ -z "$(pids)" ] && { echo "Clawdio stopped."; return 0; }
        sleep 1
    done
    echo "Forcing it to stop."
    kill -9 $(pids) 2>/dev/null || true
}

case "${1:-start}" in
    start|--fg) start "${1:-}" ;;
    stop)       stop ;;
    restart)    stop; start ;;
    status)
        if [ -n "$(pids)" ]; then echo "Clawdio is running (PID $(pids | tr '\n' ' '))."
        else echo "Clawdio is not running."; exit 1; fi ;;
    logs)       mkdir -p "$(dirname "$LOG")"; touch "$LOG"; exec tail -f "$LOG" ;;
    *)          sed -n '2,9p' "$0" | sed 's/^# \{0,1\}//'; exit 2 ;;
esac
