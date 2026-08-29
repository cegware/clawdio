from flask import Flask, jsonify
import threading
import logging

app = Flask(__name__)

# Shared state between background collector thread and flask server.
# "s"/"w" start as None ("no real percentage known yet") rather than 0, so a
# fresh daemon that hasn't had a single successful fetch (or JSONL estimate)
# never reports a fabricated "0% used" - which would misleadingly read as
# "full quota available" instead of "we genuinely don't know yet".
_shared_state = {
    "data": {
        "s": None, "sr": 0,
        "w": None, "wr": 0,
        "pi": 60,
        "ok": False,
        "st": True,
        "act": "idle",
        "det": "",
        "src": "jsonl",
        "lang": "pt",
        # Usage-% thresholds that drive LOW_TOKENS/SAD/ENDING on the device
        # (see gui/settings.py for the GUI-configurable defaults they mirror).
        "twp": 50, "tlp": 80, "tcp": 95
    },
    "lock": threading.Lock()
}

@app.route('/api/status', methods=['GET'])
def get_status():
    with _shared_state["lock"]:
        # Return a copy of the current state
        return jsonify(_shared_state["data"])

def update_state(new_data):
    with _shared_state["lock"]:
        for k, v in new_data.items():
            if v is None:
                _shared_state["data"].pop(k, None)
            else:
                _shared_state["data"][k] = v

def get_state():
    """Shallow copy of the shared state, safe to call from any thread (e.g. a
    GUI's QTimer poll) without reaching into the private _shared_state dict."""
    with _shared_state["lock"]:
        return dict(_shared_state["data"])

def start_server(port=52943):
    # Disable flask logging for clean output
    log = logging.getLogger('werkzeug')
    log.setLevel(logging.ERROR)
    
    app.run(host='0.0.0.0', port=port, debug=False, use_reloader=False)
