import requests
import time
import math
import logging

API_URL = "https://api.anthropic.com/v1/messages"
PAYLOAD = {
    "model": "claude-haiku-4-5-20251001",
    "max_tokens": 1,
    "messages": [{"role": "user", "content": "hi"}]
}

def clamp(val, min_val, max_val):
    return max(min_val, min(max_val, val))

class ClaudeCollector:
    def __init__(self, token):
        self.token = token
        self.headers = {
            "anthropic-version": "2023-06-01",
            "anthropic-beta": "oauth-2025-04-20",
            "Content-Type": "application/json",
            "User-Agent": "claude-code/2.1.5",
            "Authorization": f"Bearer {self.token}"
        }
        
    def fetch_usage(self):
        """
        Calls Anthropic API and extracts rate limit headers.
        Returns (data_dict, retry_after_seconds)
        """
        try:
            resp = requests.post(API_URL, json=PAYLOAD, headers=self.headers, timeout=20)
            
            wait_sec = 60
            is_429 = (resp.status_code == 429)
            
            if is_429:
                retry_after = resp.headers.get("retry-after")
                if retry_after:
                    try:
                        wait_sec = float(retry_after)
                    except ValueError:
                        pass
                logging.warning(f"Rate limited (429). Retry after {wait_sec}s.")
            elif resp.status_code == 401:
                logging.error("Token expired (401). Please run 'claude login'.")
                return {"error": "token_expired"}, 60
            elif resp.status_code >= 400 and not is_429:
                logging.error(f"HTTP Error {resp.status_code}: {resp.text}")
                return None, 60
                
            # Parse headers
            now = time.time()
            
            def parse_util(val_str):
                if not val_str: return 0
                try:
                    f = float(val_str)
                    return int(round(clamp(f, 0.0, 1.0) * 100))
                except ValueError:
                    return 0
                    
            def parse_reset(val_str):
                if not val_str: return 0
                try:
                    f = float(val_str)
                    mins = (f - now) / 60.0
                    return int(round(max(0, mins)))
                except ValueError:
                    return 0
            
            s_util_str = resp.headers.get("anthropic-ratelimit-unified-5h-utilization")
            w_util_str = resp.headers.get("anthropic-ratelimit-unified-7d-utilization")
            
            logging.info(f"DEBUG Headers: 5h={s_util_str}, 7d={w_util_str}")
            
            if not s_util_str or not w_util_str:
                logging.warning("Missing rate-limit headers in response.")
                if is_429:
                    payload = {"error": "rate_limit", "wait": wait_sec}
                    if wait_sec > 60:
                        payload["s"] = 100
                        payload["sr"] = int((wait_sec + 59) // 60)
                    return payload, min(wait_sec, 300)
                return None, 60
                
            data = {
                "s": parse_util(s_util_str),
                "w": parse_util(w_util_str),
                "sr": parse_reset(resp.headers.get("anthropic-ratelimit-unified-5h-reset")),
                "wr": parse_reset(resp.headers.get("anthropic-ratelimit-unified-7d-reset")),
            }
            
            if is_429:
                # If we are rate limited because of token usage, tell the ESP32 to show the Overloaded animation
                if data["s"] >= 100 or data["w"] >= 100:
                    data["error"] = "rate_limit"
                # Back off regardless of why we got 429
                logging.info(f"DEBUG Returning 429 Data: {data}")
                return data, min(wait_sec, 300)
                
            logging.info(f"DEBUG Returning 200 Data: {data}")
            return data, 0
            
        except Exception as e:
            logging.error(f"Error fetching usage: {e}")
            return None, 10
