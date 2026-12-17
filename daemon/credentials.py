import os
import sys
import json
import re
import time
import subprocess

# On macOS, Claude Code keeps its OAuth credentials in the login Keychain
# (generic password "Claude Code-credentials"), not in ~/.claude/.credentials.json.
KEYCHAIN_SERVICE = "Claude Code-credentials"
_KEYCHAIN_CACHE_TTL = 30  # seconds; the GUI polls has_token() often
_keychain_cache = {"at": 0.0, "token": None}


def _token_from_json(data):
    if not isinstance(data, dict):
        return None
    if data.get("accessToken"):
        return data["accessToken"]
    for value in data.values():
        if isinstance(value, dict) and value.get("accessToken"):
            return value["accessToken"]
    return None


def _get_keychain_token():
    """Reads the Claude Code access token from the macOS Keychain. Re-read on
    every call past the cache TTL so tokens refreshed by Claude Code are picked up."""
    now = time.time()
    if now - _keychain_cache["at"] < _KEYCHAIN_CACHE_TTL:
        return _keychain_cache["token"]
    token = None
    try:
        out = subprocess.run(
            ["/usr/bin/security", "find-generic-password", "-s", KEYCHAIN_SERVICE, "-w"],
            capture_output=True, text=True, timeout=10,
        )
        if out.returncode == 0 and out.stdout.strip():
            token = _token_from_json(json.loads(out.stdout))
    except (OSError, subprocess.SubprocessError, ValueError):
        token = None
    _keychain_cache.update(at=now, token=token)
    return token

def get_claude_token():
    """
    Tries to find the Claude Code access token from standard credential locations.
    """
    home = os.path.expanduser("~")
    candidates = [
        os.path.join(home, ".claude", ".credentials.json")
    ]
    
    # Windows specific paths
    localappdata = os.environ.get("LOCALAPPDATA")
    if localappdata:
        candidates.append(os.path.join(localappdata, "Claude", ".credentials.json"))
        
    appdata = os.environ.get("APPDATA")
    if appdata:
        candidates.append(os.path.join(appdata, "Claude", ".credentials.json"))
        
    if sys.platform == "darwin":
        token = _get_keychain_token()
        if token:
            return token

    for path in candidates:
        if not os.path.exists(path):
            continue
            
        try:
            with open(path, "r", encoding="utf-8") as f:
                content = f.read()
                data = json.loads(content)
                
                # Check top level
                if "accessToken" in data and data["accessToken"]:
                    return data["accessToken"]
                    
                # Check nested values (sometimes structured by endpoint)
                for key, value in data.items():
                    if isinstance(value, dict) and "accessToken" in value and value["accessToken"]:
                        return value["accessToken"]
                        
                # Regex fallback just in case
                match = re.search(r'"accessToken"\s*:\s*"([^"]+)"', content)
                if match:
                    return match.group(1)
        except Exception as e:
            print(f"Error reading {path}: {e}")
            
    return None
