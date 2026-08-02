import os
import json
import re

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
