import os
import json
import time
import threading
import logging
from datetime import datetime

# Map tool names to activity types
TOOL_ACTIVITY_MAP = {
    "Read": "reading",
    "Glob": "reading",
    "Grep": "reading",
    "LS": "reading",
    "Edit": "writing",
    "Write": "writing",
    "MultiEdit": "writing",
    "NotebookEdit": "writing",
    "Bash": "building",
    "Terminal": "building",
}

# The round display's notification line has room for ~24 characters at that
# y-position before text starts clipping the circular edge (see the layout
# math in src/config/config.h around NOTIF_TEXT_Y) — truncate here so the
# firmware never has to re-derive that geometry just to shorten a string.
MAX_DETAIL_LEN = 24

def _truncate(text, n=MAX_DETAIL_LEN):
    text = text.strip()
    if len(text) <= n:
        return text
    # Plain ASCII "..." on purpose — the firmware's bitmap font only covers
    # ASCII 32-126 (src/display/text_renderer.cpp), so a real "…" character
    # would just get silently skipped instead of showing anything.
    return text[: n - 3].rstrip() + "..."

def _tool_detail(name, inp):
    """A short, human-readable line describing what a tool call is actually doing."""
    inp = inp or {}
    if name in ("Read", "Edit", "Write", "MultiEdit", "NotebookEdit"):
        path = inp.get("file_path") or inp.get("notebook_path") or ""
        fname = os.path.basename(path) if path else "arquivo"
        verb = {
            "Read": "Lendo", "Edit": "Editando", "Write": "Criando",
            "MultiEdit": "Editando", "NotebookEdit": "Editando",
        }[name]
        return _truncate(f"{verb} {fname}")
    if name in ("Bash", "Terminal"):
        cmd = (inp.get("command") or "").strip().replace("\n", " ")
        return _truncate(f"$ {cmd}") if cmd else "Rodando comando"
    if name == "Grep":
        pattern = inp.get("pattern") or ""
        return _truncate(f'Buscando "{pattern}"')
    if name == "Glob":
        return "Procurando arquivos"
    if name == "LS":
        return "Listando pasta"
    return _truncate(name)

class JsonlWatcher:
    def __init__(self, claude_dir=None):
        if not claude_dir:
            home = os.path.expanduser("~")
            claude_dir = os.path.join(home, ".claude", "projects")
                
        self.claude_dir = claude_dir
        
        self.last_known_sizes = {}
        self.current_activity = "idle"
        self.current_detail = ""
        self.last_activity_time = 0
        self.lock = threading.Lock()
        self.running = False
        self.thread = None
        self.active_file = None
        self.active_file_mtime = 0

    def start(self):
        if self.running:
            return
        self.running = True
        self.thread = threading.Thread(target=self._run_loop, daemon=True)
        self.thread.start()
        logging.info(f"JSONL Watcher started (monitoring {self.claude_dir})")

    def stop(self):
        self.running = False
        if self.thread:
            self.thread.join(timeout=2)

    def get_activity(self):
        with self.lock:
            # If no activity detected in the last 10 seconds, revert to idle
            if time.time() - self.last_activity_time > 10:
                # If we were "done" let it persist a bit longer to show the happy face
                if self.current_activity != "done" or time.time() - self.last_activity_time > 15:
                    self.current_activity = "idle"
                    self.current_detail = ""
            return self.current_activity

    def get_detail(self):
        # Mirrors get_activity()'s staleness check without re-mutating state,
        # so it stays correct regardless of call order between the two.
        with self.lock:
            if time.time() - self.last_activity_time > 10:
                if self.current_activity != "done" or time.time() - self.last_activity_time > 15:
                    return ""
            return self.current_detail

    def _run_loop(self):
        # Initial scan to populate sizes
        self._scan_files(initial=True)
        
        while self.running:
            # Kept fast on purpose: this is the first hop in the wake-from-
            # sleep latency chain (file write -> this scan -> daemon push ->
            # ESP32 poll), so slower here directly means a slower wake-up.
            time.sleep(1)
            try:
                self._scan_files(initial=False)
            except Exception as e:
                logging.error(f"Error in JSONL watcher: {e}")

    def _scan_files(self, initial=False):
        if not os.path.exists(self.claude_dir):
            return

        now = time.time()
        
        # Fast path: check if our active file is still being updated
        if not initial and self.active_file and os.path.exists(self.active_file):
            try:
                mtime = os.path.getmtime(self.active_file)
                if mtime > self.active_file_mtime or (now - mtime < 60):
                    # Active file was updated recently or is still fresh, stick to it
                    self._read_file(self.active_file, initial)
                    return
            except OSError:
                self.active_file = None

        # Slow path: find the most recently modified .jsonl file
        latest_file = None
        latest_mtime = 0

        for root, _, files in os.walk(self.claude_dir):
            # Skip subagents to focus on the main session
            if "subagents" in root:
                continue
                
            for f in files:
                if f.endswith(".jsonl"):
                    path = os.path.join(root, f)
                    try:
                        mtime = os.path.getmtime(path)
                        if mtime > latest_mtime:
                            latest_mtime = mtime
                            latest_file = path
                    except OSError:
                        pass

        if not latest_file:
            return

        if self.active_file != latest_file:
            logging.info(f"JSONL Watcher tracking file: {latest_file}")
            
        self.active_file = latest_file
        self.active_file_mtime = latest_mtime
        self._read_file(latest_file, initial)

    def _read_file(self, file_path, initial):
        file_size = os.path.getsize(file_path)
        last_size = self.last_known_sizes.get(file_path, 0)
        
        self.active_file_mtime = os.path.getmtime(file_path)

        if initial:
            self.last_known_sizes[file_path] = file_size
            return

        if file_size > last_size:
            # File grew! Read the new lines
            try:
                with open(file_path, "r", encoding="utf-8") as f:
                    f.seek(last_size)
                    new_data = f.read()
                    self.last_known_sizes[file_path] = file_size
                    
                    if new_data:
                        lines = [line for line in new_data.split('\n') if line.strip()]
                        if lines:
                            self._process_new_lines(lines)
                            
            except Exception as e:
                logging.error(f"Error reading {file_path}: {e}")
                
        elif file_size < last_size:
            # File shrunk (truncated?), reset size
            self.last_known_sizes[file_path] = file_size

    def _process_new_lines(self, lines):
        # We process the lines to figure out what Claude is doing right now
        with self.lock:
            self.last_activity_time = time.time()
            
            for line in lines:
                try:
                    obj = json.loads(line)
                    t = obj.get("type")
                    
                    # --- Claude Code Format ---
                    if t == "queue-operation":
                        op = obj.get("operation")
                        if op == "enqueue":
                            self.current_activity = "thinking"
                            self.current_detail = ""  # genuine reasoning has no file/command to show

                    elif t == "assistant":
                        msg = obj.get("message", {})
                        content = msg.get("content", [])

                        tools = []
                        text_snippet = ""

                        if isinstance(content, list):
                            for block in content:
                                if isinstance(block, dict):
                                    if block.get("type") == "tool_use":
                                        tools.append((block.get("name"), block.get("input", {})))
                                    elif block.get("type") == "text" and not text_snippet:
                                        txt = (block.get("text") or "").strip().replace("\n", " ")
                                        if txt:
                                            text_snippet = _truncate(txt)

                        if tools:
                            name, inp = tools[0]
                            self.current_activity = TOOL_ACTIVITY_MAP.get(name, "working")
                            self.current_detail = _tool_detail(name, inp)
                        elif text_snippet:
                            self.current_activity = "writing"
                            self.current_detail = text_snippet
                        else:
                            self.current_activity = "thinking"
                            self.current_detail = ""

                    elif t == "last-prompt":
                        self.current_activity = "done"
                        self.current_detail = ""

                except json.JSONDecodeError:
                    pass
