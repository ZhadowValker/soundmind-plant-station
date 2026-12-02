"""Demo server: run the phone app on your PC with made-up readings.

No ESP32 needed. Handy for working on the UI (src/app_html.h) and for
taking the README screenshots.

    python tools/mock_server.py          then open http://127.0.0.1:8080
    python tools/mock_server.py 9000     (other port)

It serves the exact APP_HTML from src/app_html.h, plus fake /api/data,
/api/control and /api/history built from a 24 h day/night simulation.
"""
import json
import math
import os
import random
import re
import sys
import time
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from urllib.parse import parse_qsl, urlparse

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
INTERVAL = 300          # seconds between history samples (same as firmware)
SAMPLES = 288           # 24 h


def load_app():
    src = open(os.path.join(ROOT, "src", "app_html.h"), encoding="utf-8").read()
    m = re.search(r'R"APP\((.*)\)APP"', src, re.S)
    return m.group(1).encode("utf-8")


cfg = {
    "mist": "auto", "mist_temp": 28.0, "mist_hum": 0, "mist_on_s": 20, "mist_gap_m": 5,
    "relay_inv": False, "led": "auto", "led_light": 30, "led_effect": "grow",
    "led_color": "#ff00ff", "led_bright": 150, "led_from": 0, "led_to": 24,
    "soil_low": 30, "soil_dry": 3300, "soil_wet": 1250, "rain_dry": 4095, "rain_wet": 1500,
    "mqtt_host": "192.168.1.10",
}
state = {"mist_until": 0.0, "started": time.time()}


def sim(ts):
    """Readings for a unix time: (temp C, humidity %, light %, soil %, mist?, led?)."""
    lt = time.localtime(ts)
    h = lt.tm_hour + lt.tm_min / 60
    rnd = random.Random(int(ts // INTERVAL))
    day = max(0.0, math.sin(math.pi * (h - 6.3) / 12.8))
    light = min(100, 4 + 74 * day + rnd.uniform(-2, 2) - (12 if 13 < h < 14.5 else 0))
    temp = 24.2 + 5.2 * max(-0.4, math.sin(math.pi * (h - 9.5) / 12)) + rnd.uniform(-0.2, 0.2)
    mist = temp >= cfg["mist_temp"] and int(ts // INTERVAL) % 3 == 0
    hum = 52 - 9 * day + rnd.uniform(-1.5, 1.5) + (16 if mist else 0)
    hours_since_water = ((ts - state["started"]) / 3600 + 30) % 30   # watered every ~30 h
    soil = 70 - 1.2 * hours_since_water + rnd.uniform(-0.6, 0.6)
    in_hours = cfg["led_from"] <= lt.tm_hour < cfg["led_to"]
    led = cfg["led"] == "on" or (cfg["led"] == "auto" and light < cfg["led_light"] and in_hours)
    return temp, hum, light, soil, mist, led


def status(v, cuts):
    for limit, name in cuts:
        if v < limit:
            return name
    return cuts[-1][1]


def data():
    now = time.time()
    t, hmd, l, s, _, led = sim(now)
    mist_on = now < state["mist_until"]
    soil = round(s)
    health, lvl = ("Needs water", 2) if soil < cfg["soil_low"] else ("Happy plant", 0)
    return {
        "device": "SoundMind Plant Station", "version": "demo", "id": "DEMO01",
        # thresholds mirror tempStatus()/humStatus()/... in src/main.cpp
        "temp_c": round(t, 1), "temp_status": status(t, [(18, "Cold"), (30.01, "Comfy"), (999, "Hot")]),
        "humidity": round(hmd), "humidity_status": status(hmd, [(30, "Dry air"), (60.01, "Comfy"), (999, "Humid")]),
        "light": round(l), "light_status": status(l, [(15, "Dark"), (50.01, "Dim"), (999, "Bright")]),
        "soil_moisture": soil, "soil_status": status(soil, [(cfg["soil_low"], "Thirsty"), (70.01, "Happy"), (999, "Soaked")]),
        "soil_raw": int(cfg["soil_dry"] - soil / 100 * (cfg["soil_dry"] - cfg["soil_wet"])),
        "rain": False, "rain_pct": 0, "rain_status": "Dry", "rain_raw": 4095,
        "mist": mist_on, "mist_mode": cfg["mist"], "led": led, "led_mode": cfg["led"],
        "health": health, "health_level": lvl,
        "mist_left_s": max(0, int(state["mist_until"] - now)), "mist_rest_s": 0, "mist_last_s": 960,
        "rssi": -48, "ip": "192.168.1.50", "mqtt": True, "uptime_s": int(now - state["started"]) + 86400,
    }


def history():
    now = time.time()
    age = int(now) % INTERVAL
    last = now - age
    rows = []
    for i in range(SAMPLES):
        ts = last - (SAMPLES - 1 - i) * INTERVAL
        t, hmd, l, s, mist, led = sim(ts)
        rows.append([round(t * 10), round(hmd), round(l), round(s), 0,
                     (1 if mist else 0) | (2 if led else 0) | 4 | 8])
    return {"interval_s": INTERVAL, "age_s": age, "rows": rows}


def control(q):
    for k, v in parse_qsl(q, keep_blank_values=True):
        if k == "mist_burst":
            state["mist_until"] = time.time() + cfg["mist_on_s"]
        elif k == "mist_stop":
            state["mist_until"] = 0
        elif k == "led_color":
            cfg[k] = "#" + v.lstrip("#")
        elif k in cfg:
            old = cfg[k]
            cfg[k] = (v in ("1", "true", "on")) if isinstance(old, bool) else type(old)(float(v)) if isinstance(old, (int, float)) else v
    return cfg


class Handler(BaseHTTPRequestHandler):
    def send(self, body, ctype="application/json", code=200):
        if not isinstance(body, bytes):
            body = json.dumps(body).encode()
        self.send_response(code)
        self.send_header("Content-Type", ctype)
        self.send_header("Content-Length", str(len(body)))
        self.send_header("Cache-Control", "no-store")
        self.end_headers()
        self.wfile.write(body)

    def do_GET(self):
        u = urlparse(self.path)
        if u.path == "/":
            page = load_app()
            if "shot" in u.query:   # screenshot mode: no transitions/animations
                page = page.replace(b"</head>", b"<style>*,*::before,*::after{transition:none!important;"
                                    b"animation:none!important}</style></head>", 1)
            self.send(page, "text/html; charset=utf-8")
        elif u.path == "/api/data":
            self.send(data())
        elif u.path == "/api/control":
            self.send(control(u.query))
        elif u.path == "/api/history":
            self.send(history())
        elif u.path in ("/api/restart", "/api/wifi_reset"):
            self.send({"ok": True})
        elif u.path == "/icon.png":
            self.send(open(os.path.join(ROOT, "tools", "icon.png"), "rb").read(), "image/png")
        elif u.path == "/manifest.json":
            self.send({"name": "SoundMind Plant Station", "short_name": "SoundMind", "start_url": "/",
                       "display": "standalone", "background_color": "#0c1210", "theme_color": "#2f9e6b",
                       "icons": [{"src": "/icon.png", "sizes": "192x192", "type": "image/png"}]})
        elif u.path == "/update":
            self.send(b"<h1>Firmware update</h1><p>Not available in the demo server.</p>", "text/html")
        else:
            self.send({"error": "not found"}, code=404)

    def log_message(self, *a):
        pass


if __name__ == "__main__":
    port = int(sys.argv[1]) if len(sys.argv) > 1 else 8080
    print(f"SoundMind demo app: http://127.0.0.1:{port}  (Ctrl+C to stop)")
    ThreadingHTTPServer(("127.0.0.1", port), Handler).serve_forever()
