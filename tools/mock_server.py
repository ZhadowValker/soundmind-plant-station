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
    "mist": "auto", "mist_on_s": 20, "mist_gap_s": 30, "cool_on_s": 5, "cool_gap_s": 60,
    "mist_day_m": 15, "night": True, "night_from": 20, "night_to": 6,
    "relay_inv": False, "led": "auto", "led_light": 30, "led_effect": "grow",
    "led_color": "#ff00ff", "led_bright": 150, "led_start": 6,
    "soil_dry": 3300, "soil_wet": 1250, "rain_dry": 4095, "rain_wet": 1500,
    "mqtt_host": "192.168.1.10",
}
state = {"mist_until": 0.0, "started": time.time()}

# Same table as RECIPES in src/main.cpp: (name, days, soil, hum, temp, light hours)
def st(name, days, soil, hum, temp, light):
    return {"name": name, "days": days, "soil": soil, "hum": hum, "temp": temp, "light": light}

RECIPES = [
    {"id": "general", "name": "General", "icon": "leaf", "desc": "Most houseplants. A safe default.", "mist": True,
     "stages": [st("Growing", 0, [30, 70], [30, 85], [18, 30], 12)]},
    {"id": "coriander", "name": "Coriander", "icon": "sprout", "desc": "Seed to harvest in about 6 weeks.", "mist": True,
     "stages": [st("Germination", 10, [65, 80], [70, 90], [17, 24], 0),
                st("Seedling", 11, [55, 70], [50, 70], [17, 25], 14),
                st("Growing", 19, [45, 65], [40, 65], [17, 26], 13),
                st("Harvest", 0, [45, 65], [40, 65], [17, 24], 11)]},
    {"id": "rainforest", "name": "Rainforest", "icon": "trees", "desc": "Ferns, calathea, moss. Warm and humid.", "mist": True,
     "stages": [st("Growing", 0, [60, 80], [70, 90], [21, 30], 11)]},
    {"id": "desert", "name": "Desert", "icon": "sun", "desc": "Cactus and succulents. Dry soil, no mist.", "mist": False,
     "stages": [st("Growing", 0, [10, 30], [15, 40], [20, 35], 14)]},
    {"id": "seeds", "name": "Seed starting", "icon": "seed", "desc": "Any seeds: warm and dark, then bright.", "mist": True,
     "stages": [st("Germination", 7, [65, 80], [70, 90], [22, 28], 0),
                st("Seedling", 0, [55, 70], [50, 70], [20, 26], 14)]},
    {"id": "microgreens", "name": "Microgreens", "icon": "sprout", "desc": "Harvest in 10 to 14 days.", "mist": True,
     "stages": [st("Blackout", 3, [65, 80], [70, 90], [20, 24], 0),
                st("Growing", 7, [55, 75], [50, 70], [18, 24], 16),
                st("Harvest", 0, [55, 75], [50, 70], [18, 24], 16)]},
    {"id": "custom", "name": "Custom", "icon": "cog", "desc": "Your own ranges for any plant.", "mist": True,
     "stages": [st("Custom", 0, [40, 60], [40, 70], [18, 28], 12)]},
]
for _r in RECIPES:
    _r["kind"] = "custom" if _r["id"] == "custom" else "builtin"
# An example of a recipe added from the app or over MCP
RECIPES.append({"id": "tomato", "name": "Cherry tomato", "icon": "sprout", "desc": "Added over MCP: sprout warm, then lots of light.",
                "mist": True, "kind": "user",
                "stages": [st("Germination", 7, [65, 80], [70, 90], [22, 28], 0),
                           st("Seedling", 21, [55, 70], [50, 70], [20, 27], 16),
                           st("Fruiting", 0, [50, 70], [50, 70], [20, 29], 14)]})
# Demo plant: coriander, 13 days in (seedling, day 3)
plant = {"recipe": "coriander", "stage": 1, "planted": time.time() - 12.4 * 86400,
         "stage_start": time.time() - 2.4 * 86400, "event": "Coriander moved to Seedling: grow light now 14 h",
         "event_at": time.time() - 2.4 * 86400}


def recipe():
    return next(r for r in RECIPES if r["id"] == plant["recipe"])


def targets():
    stg = recipe()["stages"]
    c = stg[plant["stage"]]
    p = stg[max(0, plant["stage"] - 1)]
    k = 1.0 if plant["stage"] == 0 else min(1.0, max(0.0, (time.time() - plant["stage_start"]) / (2 * 86400)))
    mix = lambda a, b: round(a + (b - a) * k)
    return {"soil": [mix(p["soil"][i], c["soil"][i]) for i in (0, 1)],
            "hum": [mix(p["hum"][i], c["hum"][i]) for i in (0, 1)],
            "temp": [mix(p["temp"][i], c["temp"][i]) for i in (0, 1)],
            "light": c["light"], "ramp": round(k * 100)}


def set_stage(i, start):
    stg = recipe()["stages"]
    plant["stage"], plant["stage_start"] = i, start
    s = stg[i]
    plant["event"] = f"{recipe()['name']} moved to {s['name']}: " + (f"grow light now {s['light']} h" if s["light"] else "grow light off")
    plant["event_at"] = time.time()


def plant_now(rid):
    plant.update(recipe=rid, stage=0, planted=time.time(), stage_start=time.time())
    cfg["mist"] = cfg["led"] = "auto"          # a recipe drives the outputs (same as plantNow())
    s = recipe()["stages"][0]
    plant["event"] = f"{recipe()['name']} started" + (f": {s['name']} for about {s['days']} days" if s["days"] else "")
    plant["event_at"] = time.time()


def sim(ts):
    """Readings for a unix time: (temp C, humidity %, light %, soil %, mist?, led?)."""
    lt = time.localtime(ts)
    h = lt.tm_hour + lt.tm_min / 60
    rnd = random.Random(int(ts // INTERVAL))
    day = max(0.0, math.sin(math.pi * (h - 6.3) / 12.8))
    light = min(100, 4 + 74 * day + rnd.uniform(-2, 2) - (12 if 13 < h < 14.5 else 0))
    temp = 22.0 + 3.6 * max(-0.4, math.sin(math.pi * (h - 9.5) / 12)) + rnd.uniform(-0.2, 0.2)
    mist = temp >= 25 and int(ts // INTERVAL) % 3 == 0
    hum = 63 - 8 * day + rnd.uniform(-1.5, 1.5) + (8 if mist else 0)
    hours_since_water = ((ts - state["started"]) / 3600 + 12) % 30   # watered every ~30 h
    soil = 72 - 0.55 * hours_since_water + rnd.uniform(-0.6, 0.6)
    lh = targets()["light"]
    in_hours = 0 < lh and (lt.tm_hour - cfg["led_start"]) % 24 < lh
    led = cfg["led"] == "on" or (cfg["led"] == "auto" and light < cfg["led_light"] and in_hours)
    return temp, hum, light, soil, mist, led


def status(v, cuts):
    for limit, name in cuts:
        if v < limit:
            return name
    return cuts[-1][1]


def in_range(t, hmd, s, tg):
    return tg["soil"][0] <= s <= tg["soil"][1] and tg["temp"][0] <= t <= tg["temp"][1] and tg["hum"][0] <= hmd <= tg["hum"][1]


def data():
    now = time.time()
    t, hmd, l, s, _, led = sim(now)
    mist_on = now < state["mist_until"]
    soil = round(s)
    tg = targets()
    r, stg = recipe(), recipe()["stages"]
    cur = stg[plant["stage"]]
    # thresholds mirror tempStatus()/humStatus()/healthMsg() in src/main.cpp
    if soil < tg["soil"][0]:
        health, lvl = "Needs water", 2
    elif t > tg["temp"][1]:
        health, lvl = "Too hot", 1
    elif t < tg["temp"][0]:
        health, lvl = "Too cold", 1
    elif hmd < tg["hum"][0]:
        health, lvl = "Air too dry", 1
    else:
        health, lvl = "Happy plant", 0
    rows = [sim(now - i * INTERVAL) for i in range(SAMPLES)]
    score = round(100 * sum(in_range(a, b, d, tg) for a, b, _, d, _, _ in rows) / len(rows))
    dry_rate = 0.55                                  # %/h, from the simulation
    water = 0 if soil < tg["soil"][0] else max(1, round((soil - tg["soil"][0]) / dry_rate))
    block = "off" if cfg["mist"] == "off" else "" if r["mist"] else "recipe"
    day = int((now - plant["planted"]) // 86400) + 1
    manual = [n for n, on in (("mist", cfg["mist"] != "auto" and r["mist"]), ("light", cfg["led"] != "auto")) if on]
    return {
        "device": "SoundMind Plant Station", "version": "demo", "id": "DEMO01",
        "temp_c": round(t, 1), "temp_status": "Cold" if t < tg["temp"][0] else "Comfy" if t <= tg["temp"][1] else "Hot",
        "humidity": round(hmd), "humidity_status": "Dry air" if hmd < tg["hum"][0] else "Comfy" if hmd <= tg["hum"][1] else "Humid",
        "light": round(l), "light_status": status(l, [(15, "Dark"), (50.01, "Dim"), (999, "Bright")]),
        "soil_moisture": soil, "soil_status": "Thirsty" if soil < tg["soil"][0] else "Happy" if soil <= tg["soil"][1] else "Soaked",
        "soil_raw": int(cfg["soil_dry"] - soil / 100 * (cfg["soil_dry"] - cfg["soil_wet"])),
        "rain": False, "rain_pct": 0, "rain_status": "Dry", "rain_raw": 4095,
        "mist": mist_on, "mist_mode": cfg["mist"], "led": led, "led_mode": cfg["led"],
        "health": health, "health_level": lvl,
        "mist_left_s": max(0, int(state["mist_until"] - now)), "mist_rest_s": 0, "mist_last_s": 960,
        "mist_why": "burst" if mist_on else "", "mist_block": block, "mist_today_s": 185,
        "cooling": False, "cool_wait_s": 0,
        "recipe": r["id"], "recipe_name": r["name"], "stage": cur["name"], "stage_idx": plant["stage"],
        "stage_count": len(stg), "day": day, "stage_day": int((now - plant["stage_start"]) // 86400) + 1,
        "stage_days": cur["days"], "ramp": tg["ramp"],
        "t_soil": tg["soil"], "t_hum": tg["hum"], "t_temp": tg["temp"], "t_light": tg["light"],
        "score": score, "water_in_h": water, "event": plant["event"], "event_age_s": int(now - plant["event_at"]),
        "clock": True, "manual": ",".join(manual), "manual_any": bool(manual),
        "cool_paused": False, "cool_paused_min": 0, "pass_default": False, "heap": 180000, "heap_block": 110000, "https": True,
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
        elif k == "recipe" and any(r["id"] == v for r in RECIPES):
            plant_now(v)
        elif k == "planted":
            plant_now(plant["recipe"])
        elif k == "stage_next" and plant["stage"] + 1 < len(recipe()["stages"]):
            set_stage(plant["stage"] + 1, time.time())
        elif k == "stage_prev" and plant["stage"] > 0:
            set_stage(plant["stage"] - 1, time.time())
        elif k.startswith("c_"):
            c = next(r for r in RECIPES if r["id"] == "custom")["stages"][0]
            key, i = {"c_soil_lo": ("soil", 0), "c_soil_hi": ("soil", 1), "c_hum_lo": ("hum", 0), "c_hum_hi": ("hum", 1),
                      "c_temp_lo": ("temp", 0), "c_temp_hi": ("temp", 1), "c_light": ("light", None)}.get(k, (None, None))
            if key == "light":
                c["light"] = int(v)
            elif key:
                c[key][i] = int(v)
                c[key].sort()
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
        elif u.path == "/api/recipes":
            self.send(RECIPES)
        elif u.path == "/api/recipe_delete":
            rid = dict(parse_qsl(u.query)).get("id", "")
            if any(r["id"] == rid and r.get("kind") == "user" for r in RECIPES) and rid != plant["recipe"]:
                RECIPES[:] = [r for r in RECIPES if r["id"] != rid]
                self.send(RECIPES)
            else:
                self.send({"error": "can't delete that recipe"}, code=400)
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
