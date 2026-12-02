"""Draw docs/wiring.svg - a Fritzing-style breadboard view of the plant station.

Pure Python, no dependencies.  Run:  python tools/make_wiring.py
Edit the pin map / colours below if you change the wiring in src/main.cpp.
"""
import math
import os

W, H = 1700, 1140
FONT = "Segoe UI, Helvetica, Arial, sans-serif"
MONO = "Consolas, Menlo, monospace"

C5V, C33, CGND = "#d62728", "#ff8c00", "#2b2b2b"
C_LDR, C_SOIL, C_RAIN = "#e6c619", "#8c564b", "#1f77b4"
C_DHT, C_SDA, C_SCL = "#17becf", "#008080", "#e377c2"
C_LED, C_RELAY = "#2ca02c", "#9467bd"

parts, wires = [], []


def P(s):
    parts.append(s)


def shade(hexc, f):
    h = hexc.lstrip("#")
    if len(h) == 3:
        h = "".join(c * 2 for c in h)
    r, g, b = (int(h[i:i + 2], 16) for i in (0, 2, 4))
    return "#%02x%02x%02x" % tuple(max(0, min(255, int(c * f))) for c in (r, g, b))


def text(x, y, s, size=12, fill="#222", anchor="start", weight="normal", font=FONT, extra=""):
    P(f'<text x="{x}" y="{y}" font-family="{font}" font-size="{size}" fill="{fill}" '
      f'text-anchor="{anchor}" font-weight="{weight}" {extra}>{s}</text>')


def pin(x, y):
    """Male header pin seen from above (black base, gold square)."""
    P(f'<rect x="{x - 5}" y="{y - 5}" width="10" height="10" fill="#1b1b1b" rx="1"/>'
      f'<rect x="{x - 2.5}" y="{y - 2.5}" width="5" height="5" fill="#d4b24c"/>')


DIRS = {"L": (-1, 0), "R": (1, 0), "U": (0, -1), "D": (0, 1)}


def wire(a, da, b, db, color, dashed=False):
    """Curvy Fritzing-style jumper wire from a to b leaving in direction da / arriving from db."""
    (x1, y1), (x2, y2) = a, b
    dist = math.hypot(x2 - x1, y2 - y1)
    k = max(35, dist * 0.42)
    ax, ay = DIRS[da]
    bx, by = DIRS[db]
    d = (f"M{x1},{y1} C{x1 + ax * k:.1f},{y1 + ay * k:.1f} "
         f"{x2 + bx * k:.1f},{y2 + by * k:.1f} {x2},{y2}")
    dash = ' stroke-dasharray="10 7"' if dashed else ""
    dark = shade(color, 0.55)
    wires.append(
        f'<path d="{d}" fill="none" stroke="{dark}" stroke-width="7.5" stroke-linecap="round"{dash}/>'
        f'<path d="{d}" fill="none" stroke="{color}" stroke-width="5" stroke-linecap="round"{dash}/>'
        f'<path d="{d}" fill="none" stroke="#fff" stroke-opacity=".28" stroke-width="1.4" '
        f'stroke-linecap="round" transform="translate(-1,-1)"{dash}/>'
        f'<circle cx="{x1}" cy="{y1}" r="4.2" fill="{dark}"/><circle cx="{x2}" cy="{y2}" r="4.2" fill="{dark}"/>')


# ---------------------------------------------------------------- rails
RAIL_X0 = 30


def snap(x):
    return RAIL_X0 + 18 * round((x - RAIL_X0) / 18)


def rail(y, top_label, top_color, bot_label, bot_color):
    P(f'<rect x="18" y="{y}" width="{W - 36}" height="56" rx="5" fill="#f1f0ea" stroke="#d3d1c6"/>')
    P(f'<line x1="26" y1="{y + 6}" x2="{W - 26}" y2="{y + 6}" stroke="{top_color}" stroke-width="2"/>')
    P(f'<line x1="26" y1="{y + 50}" x2="{W - 26}" y2="{y + 50}" stroke="{bot_color}" stroke-width="2"/>')
    for k in range((W - 60) // 18 + 1):
        x = RAIL_X0 + 18 * k
        if k % 6 == 5 or x > W - 100:
            continue
        for yy in (y + 18, y + 38):
            P(f'<rect x="{x - 3}" y="{yy - 3}" width="6" height="6" fill="#5d5b55" rx="1"/>')
    text(W - 30, y + 22, top_label, 12, top_color, "end", "bold")
    text(W - 30, y + 43, bot_label, 12, bot_color, "end", "bold")


TOP, BOT = 140, 1040
R33, RG_T = TOP + 18, TOP + 38          # top rail rows: 3.3 V / GND
R5, RG_B = BOT + 18, BOT + 38           # bottom rail rows: 5 V / GND

# ---------------------------------------------------------------- ESP32 DevKit V1
EX0, EX1, EY0, EY1 = 700, 980, 290, 782
LEFT = ["EN", "VP", "VN", "D34", "D35", "D32", "D33", "D25", "D26", "D27", "D14", "D12", "D13", "GND", "VIN"]
RIGHT = ["D23", "D22", "TX0", "RX0", "D21", "D19", "D18", "D5", "TX2", "RX2", "D4", "D2", "D15", "GND", "3V3"]
EL = {n: (718, 340 + 28 * i) for i, n in enumerate(LEFT)}
ER = {n: (962, 340 + 28 * i) for i, n in enumerate(RIGHT)}


def esp32():
    P(f'<rect x="{EX0}" y="{EY0}" width="{EX1 - EX0}" height="{EY1 - EY0}" rx="10" fill="#1d1f22" stroke="#0e0f10"/>')
    # antenna + shielded module
    P('<rect x="760" y="298" width="160" height="44" rx="3" fill="#2b2e33"/>')
    P('<path d="M772,330 h14 v-20 h12 v20 h12 v-20 h12 v20 h12 v-20 h12 v20 h12 v-20 h12 v20 h14" '
      'fill="none" stroke="#c9a54a" stroke-width="3"/>')
    P('<rect x="764" y="346" width="152" height="150" rx="4" fill="url(#silver)" stroke="#8d8f93"/>')
    text(840, 405, "ESP-WROOM-32", 15, "#4a4c50", "middle", "bold")
    text(840, 428, "Wi-Fi + Bluetooth", 11, "#5f6166", "middle")
    text(840, 470, "ⓒ Espressif", 10, "#6d6f73", "middle")
    # headers
    for x in (718, 962):
        P(f'<rect x="{x - 8}" y="326" width="16" height="420" rx="2" fill="#111"/>')
    for n, (x, y) in EL.items():
        pin(x, y)
        text(732, y + 4, n, 11, "#e9e9e9", "start", font=MONO)
    for n, (x, y) in ER.items():
        pin(x, y)
        text(948, y + 4, n, 11, "#e9e9e9", "end", font=MONO)
    # parts on the board
    P('<rect x="806" y="560" width="66" height="34" rx="2" fill="#141414"/>')
    text(839, 582, "AMS1117", 9, "#bbb", "middle", font=MONO)
    P('<rect x="790" y="620" width="34" height="34" rx="2" fill="#2a2a2a"/>')
    text(840, 540, "ESP32 DEVKIT V1", 13, "#f0f0f0", "middle", "bold")
    for bx, lab in ((760, "EN"), (900, "BOOT")):
        P(f'<rect x="{bx}" y="700" width="26" height="22" rx="2" fill="#c8c8c8" stroke="#777"/>'
          f'<circle cx="{bx + 13}" cy="711" r="6" fill="#202020"/>')
        text(bx + 13, 738, lab, 9, "#ddd", "middle", font=MONO)
    P('<rect x="848" y="630" width="8" height="5" fill="#ff4d4d"/><rect x="866" y="630" width="8" height="5" fill="#4da6ff"/>')
    # micro-USB
    P('<rect x="814" y="766" width="52" height="30" rx="3" fill="url(#silver)" stroke="#888"/>')


# ---------------------------------------------------------------- sensor modules (LM393 boards)
def sensor_module(x, y, title, ldr=False):
    w, h = 150, 76
    P(f'<rect x="{x}" y="{y}" width="{w}" height="{h}" rx="5" fill="#1f5fb4" stroke="#163f78"/>')
    P(f'<circle cx="{x + 8}" cy="{y + 8}" r="4" fill="#eef" opacity=".8"/>'
      f'<circle cx="{x + 8}" cy="{y + h - 8}" r="4" fill="#eef" opacity=".8"/>')
    if ldr:
        P(f'<circle cx="{x + 30}" cy="{y + 38}" r="15" fill="#e0913a" stroke="#9c5a1c" stroke-width="2"/>'
          f'<path d="M{x + 20},{y + 33} h5 v10 h5 v-10 h5 v10 h5" fill="none" stroke="#6b3a10" stroke-width="2"/>')
    else:
        pin(x + 2, y + 28)
        pin(x + 2, y + 48)
    # trimpot + comparator + LEDs
    P(f'<rect x="{x + 52}" y="{y + 14}" width="22" height="22" rx="2" fill="#2d7fe0" stroke="#bcd"/>'
      f'<path d="M{x + 57},{y + 25} h12 M{x + 63},{y + 19} v12" stroke="#fff" stroke-width="2"/>')
    P(f'<rect x="{x + 52}" y="{y + 44}" width="34" height="18" rx="1.5" fill="#151515"/>')
    text(x + 69, y + 57, "LM393", 7, "#aaa", "middle", font=MONO)
    P(f'<rect x="{x + 92}" y="{y + 16}" width="7" height="5" fill="#ff5050"/>'
      f'<rect x="{x + 92}" y="{y + 28}" width="7" height="5" fill="#ff5050"/>')
    for i, lab in enumerate(("VCC", "GND", "DO", "AO")):
        yy = y + 14 + 16 * i
        pin(x + w + 8, yy)
        text(x + w - 6, yy + 3.5, lab, 9, "#fff", "end", font=MONO)
    text(x + w / 2, y + h + 18, title, 13, "#222", "middle", "bold")
    return {lab: (x + w + 8, y + 14 + 16 * i) for i, lab in enumerate(("VCC", "GND", "DO", "AO"))}


def soil_probe(x, y):
    P(f'<rect x="{x + 110}" y="{y}" width="85" height="70" rx="4" fill="#1c2833"/>')
    for yy in (y + 8, y + 46):
        P(f'<path d="M{x + 112},{yy} h-104 l-8,8 l8,8 h104 z" fill="url(#gold)" stroke="#8a6d1b"/>')
    P(f'<circle cx="{x + 185}" cy="{y + 23}" r="5" fill="url(#gold)"/><circle cx="{x + 185}" cy="{y + 49}" r="5" fill="url(#gold)"/>')
    text(x + 95, y + 92, "Soil probe", 12, "#444", "middle")
    return (x + 185, y + 23), (x + 185, y + 49)


def rain_plate(x, y):
    P(f'<rect x="{x}" y="{y}" width="190" height="104" rx="4" fill="#1f4f2c" stroke="#123019"/>')
    for i in range(9):
        yy = y + 10 + i * 10
        if i % 2 == 0:
            P(f'<path d="M{x + 12},{yy} h150" stroke="#cfd3d6" stroke-width="3"/>')
        else:
            P(f'<path d="M{x + 28},{yy} h150" stroke="#cfd3d6" stroke-width="3"/>')
    P(f'<path d="M{x + 12},{y + 10} v80 M{x + 178},{y + 20} v80" stroke="#cfd3d6" stroke-width="3"/>')
    P(f'<circle cx="{x + 182}" cy="{y + 38}" r="5" fill="url(#gold)"/><circle cx="{x + 182}" cy="{y + 58}" r="5" fill="url(#gold)"/>')
    text(x + 95, y + 124, "Rain plate", 12, "#444", "middle")
    return (x + 182, y + 38), (x + 182, y + 58)


def oled(x, y):
    P(f'<rect x="{x}" y="{y}" width="180" height="160" rx="6" fill="#16367a" stroke="#0e2350"/>')
    P(f'<rect x="{x + 40}" y="{y + 22}" width="130" height="116" rx="3" fill="#0a0c10" stroke="#333"/>')
    text(x + 105, y + 58, "SoundMind", 16, "#9fd8ff", "middle", "bold")
    text(x + 105, y + 82, "Happy plant", 11, "#9fd8ff", "middle")
    P(f'<rect x="{x + 56}" y="{y + 96}" width="98" height="8" rx="4" fill="none" stroke="#9fd8ff"/>'
      f'<rect x="{x + 58}" y="{y + 98}" width="70" height="4" rx="2" fill="#9fd8ff"/>')
    text(x + 105, y + 124, "27.4°C  53%", 10, "#9fd8ff", "middle", font=MONO)
    pins = {}
    for i, lab in enumerate(("GND", "VCC", "SCL", "SDA")):
        yy = y + 40 + 25 * i
        pin(x - 8, yy)
        text(x + 6, yy + 3.5, lab, 9, "#fff", font=MONO)
        pins[lab] = (x - 8, yy)
    text(x + 90, y + 180, "1.3\" OLED SH1106 (I²C 0x3C)", 13, "#222", "middle", "bold")
    return pins


def dht11(x, y):
    P(f'<rect x="{x}" y="{y}" width="130" height="130" rx="5" fill="#1f5fb4" stroke="#163f78"/>')
    P(f'<rect x="{x + 38}" y="{y + 8}" width="84" height="114" rx="4" fill="#4aa3e8" stroke="#2c74b0"/>')
    for r in range(6):
        for c in range(4):
            P(f'<rect x="{x + 47 + c * 18}" y="{y + 18 + r * 17}" width="12" height="9" rx="1.5" fill="#2c74b0"/>')
    pins = {}
    for i, lab in enumerate(("S", "+", "−")):
        yy = y + 30 + 35 * i
        pin(x - 8, yy)
        text(x + 8, yy + 4, lab, 11, "#fff", font=MONO, weight="bold")
        pins[lab] = (x - 8, yy)
    text(x + 65, y + 150, "DHT11 temp + humidity", 13, "#222", "middle", "bold")
    return pins


def relay(x, y):
    P(f'<rect x="{x}" y="{y}" width="188" height="120" rx="5" fill="#1f5fb4" stroke="#163f78"/>')
    P(f'<rect x="{x - 4}" y="{y + 14}" width="36" height="92" rx="3" fill="#2f7fd6" stroke="#1b4f8a"/>')
    term = {}
    for i, lab in enumerate(("NO", "COM", "NC")):
        yy = y + 30 + 30 * i
        P(f'<circle cx="{x + 14}" cy="{yy}" r="9" fill="url(#silver)" stroke="#666"/>'
          f'<path d="M{x + 8},{yy} h12" stroke="#555" stroke-width="2.5"/>')
        text(x + 36, yy + 4, lab, 9, "#fff", font=MONO)
        term[lab] = (x - 4, yy)
    P(f'<rect x="{x + 62}" y="{y + 12}" width="84" height="96" rx="4" fill="#2f6fd6" stroke="#1b4f8a"/>')
    text(x + 104, y + 44, "SRD-05VDC", 10, "#fff", "middle", "bold", MONO)
    text(x + 104, y + 58, "-SL-C", 10, "#fff", "middle", "bold", MONO)
    text(x + 104, y + 80, "10A 250VAC", 8, "#dbe8ff", "middle", font=MONO)
    P(f'<rect x="{x + 152}" y="{y + 10}" width="7" height="5" fill="#ff5050"/>'
      f'<rect x="{x + 152}" y="{y + 22}" width="7" height="5" fill="#3ddc6e"/>')
    pins = {}
    for i, lab in enumerate(("DC+", "DC−", "IN")):
        yy = y + 40 + 28 * i
        pin(x + 196, yy)
        text(x + 182, yy + 3.5, lab, 9, "#fff", "end", font=MONO)
        pins[lab] = (x + 196, yy)
    text(x + 94, y + 140, "Relay module (low-level trigger)", 13, "#222", "middle", "bold")
    return term, pins


def mist(x, y):
    P(f'<rect x="{x}" y="{y}" width="140" height="80" rx="5" fill="#2e7d32" stroke="#1b5e20"/>')
    P(f'<circle cx="{x + 40}" cy="{y + 40}" r="16" fill="#333" stroke="#111"/>'
      f'<circle cx="{x + 40}" cy="{y + 40}" r="7" fill="#777"/>')
    P(f'<rect x="{x + 70}" y="{y + 20}" width="26" height="18" fill="#151515"/>')
    P(f'<rect x="{x + 70}" y="{y + 50}" width="22" height="10" rx="2" fill="none" stroke="#ffd54f" stroke-width="2" stroke-dasharray="3 2"/>')
    text(x + 81, y + 74, "bridge", 8, "#ffd54f", "middle", font=MONO)
    pins = {}
    for i, lab in enumerate(("+", "−")):
        yy = y + 22 + 30 * i
        pin(x + 148, yy)
        text(x + 128, yy + 4, lab, 11, "#fff", "middle", "bold", MONO)
        pins[lab] = (x + 148, yy)
    # disc
    cx, cy = x + 70, y + 160
    P(f'<path d="M{x + 50},{y + 80} C{x + 50},{y + 110} {cx - 20},{cy - 60} {cx - 14},{cy - 38}" stroke="#c62828" stroke-width="2.5" fill="none"/>'
      f'<path d="M{x + 90},{y + 80} C{x + 90},{y + 110} {cx + 20},{cy - 60} {cx + 14},{cy - 38}" stroke="#222" stroke-width="2.5" fill="none"/>')
    P(f'<circle cx="{cx}" cy="{cy}" r="42" fill="url(#silver)" stroke="#777" stroke-width="2"/>'
      f'<circle cx="{cx}" cy="{cy}" r="26" fill="#c9cbcf" stroke="#9a9a9a"/>'
      f'<circle cx="{cx}" cy="{cy}" r="10" fill="#8e9094"/>')
    text(x + 70, y - 10, "Mist driver (5 V)", 13, "#222", "middle", "bold")
    text(cx, cy + 62, "Ultrasonic mist disc", 12, "#444", "middle")
    return pins


def resistor(cx, cy):
    P(f'<path d="M{cx - 36},{cy} h72" stroke="#9a9a9a" stroke-width="3"/>')
    P(f'<rect x="{cx - 22}" y="{cy - 8}" width="44" height="16" rx="7" fill="#e8d3a8" stroke="#b79b62"/>')
    for dx, col in ((-14, "#ff8c00"), (-7, "#ff8c00"), (0, "#8b4513"), (12, "#d4af37")):
        P(f'<rect x="{cx + dx - 2}" y="{cy - 8}" width="4" height="16" fill="{col}"/>')
    text(cx, cy - 14, "330 Ω", 12, "#222", "middle", "bold")
    return (cx - 36, cy), (cx + 36, cy)


def led_strip(x, y, n=12):
    w = 60 + n * 48
    P(f'<rect x="{x}" y="{y}" width="{w}" height="46" rx="3" fill="#1a1a1a" stroke="#000"/>')
    pads = {}
    for i, lab in enumerate(("5V", "DIN", "GND")):
        yy = y + 9 + 14 * i
        P(f'<rect x="{x + 2}" y="{yy - 4}" width="14" height="8" fill="url(#gold)"/>')
        text(x + 20, yy + 3, lab, 8, "#ddd", font=MONO)
        pads[lab] = (x, yy)
    for i in range(n):
        lx = x + 56 + i * 48
        col = "#ff2a2a" if i % 2 == 0 else "#2a5bff"
        P(f'<circle cx="{lx + 11}" cy="{y + 23}" r="20" fill="{col}" opacity=".22"/>'
          f'<rect x="{lx}" y="{y + 12}" width="22" height="22" rx="2" fill="#f4f4f4" stroke="#bbb"/>'
          f'<circle cx="{lx + 11}" cy="{y + 23}" r="7" fill="{col}"/>')
    text(x + w, y + 66, "WS2812B strip, 12 LEDs (grow mode: red + blue)", 13, "#222", "end", "bold")
    return pads


def psu(x, y):
    P(f'<rect x="{x}" y="{y}" width="230" height="92" rx="8" fill="#232323" stroke="#000"/>')
    text(x + 115, y + 40, "5 V ⎓ 2 A", 22, "#fff", "middle", "bold")
    text(x + 115, y + 62, "external power supply", 11, "#aaa", "middle")
    P(f'<path d="M{x + 230},{y + 46} C{x + 280},{y + 46} {x + 270},{y + 120} {x + 300},{y + 120}" stroke="#333" stroke-width="6" fill="none"/>')
    plus, minus = (x + 70, y + 92), (x + 160, y + 92)
    for (px, py), col, lab in ((plus, C5V, "+"), (minus, CGND, "−")):
        P(f'<circle cx="{px}" cy="{py - 12}" r="8" fill="{col}" stroke="#000"/>')
        text(px, py - 8, lab, 12, "#fff", "middle", "bold")
    return plus, minus


# ---------------------------------------------------------------- build
P('<defs>'
  '<linearGradient id="silver" x1="0" y1="0" x2="1" y2="1"><stop offset="0" stop-color="#f2f3f5"/>'
  '<stop offset=".5" stop-color="#c4c6ca"/><stop offset="1" stop-color="#e3e4e6"/></linearGradient>'
  '<linearGradient id="gold" x1="0" y1="0" x2="0" y2="1"><stop offset="0" stop-color="#f3d77a"/>'
  '<stop offset="1" stop-color="#b8902a"/></linearGradient></defs>')
P(f'<rect width="{W}" height="{H}" fill="#ffffff"/>')
text(30, 58, "SoundMind Plant Station — wiring", 30, "#1d1d1d", weight="bold")
text(30, 90, "Breadboard view · ESP32 DevKit V1 (30-pin) · all sensors on 3.3 V, relay + LEDs + mist on 5 V",
     15, "#666")

rail(TOP, "+3.3 V", C5V, "GND", "#1f5fb4")
rail(BOT, "+5 V", C5V, "GND", "#1f5fb4")
text(32, TOP - 8, "3.3 V rail (from ESP32 3V3)", 12, "#555")
text(32, BOT - 8, "5 V rail (from the external supply)", 12, "#555")

esp32()
ldr = sensor_module(300, 225, "Light sensor (LDR)", ldr=True)
soil = sensor_module(300, 390, "Soil moisture module")
rainm = sensor_module(300, 555, "Rain module")
sp1, sp2 = soil_probe(70, 384)
rp1, rp2 = rain_plate(50, 532)
term, rpins = relay(300, 720)
mpins = mist(40, 720)
r_l, r_r = resistor(560, 872)
strip = led_strip(380, 908)
op = oled(1130, 230)
dp = dht11(1130, 470)
pplus, pminus = psu(1330, 900)

# --- probe / plate to their modules
wire(sp1, "R", (292, 418), "L", "#888")
wire(sp2, "R", (292, 438), "L", "#555")
wire(rp1, "R", (292, 583), "L", "#888")
wire(rp2, "R", (292, 603), "L", "#555")

# --- sensor modules: power from the 3.3 V rail, AO to ADC1 pins
for mod, xs, col, gpio in ((ldr, 480, C_LDR, "D34"), (soil, 534, C_SOIL, "D35"), (rainm, 588, C_RAIN, "D32")):
    wire(mod["VCC"], "R", (snap(xs), R33), "D", C33)
    wire(mod["GND"], "R", (snap(xs + 18), RG_T), "D", CGND)
    wire(mod["AO"], "R", EL[gpio], "L", col)

# --- ESP32 power
wire(ER["3V3"], "R", (snap(992), R33), "D", C33)
wire(ER["GND"], "R", (snap(1010), RG_T), "D", CGND)
wire(EL["GND"], "L", (snap(676), RG_B), "U", CGND)
wire(EL["VIN"], "L", (snap(694), R5), "U", C5V, dashed=True)

# --- OLED + DHT11
wire(op["SCL"], "L", ER["D22"], "R", C_SCL)
wire(op["SDA"], "L", ER["D21"], "R", C_SDA)
wire(op["VCC"], "L", (snap(1046), R33), "D", C33)
wire(op["GND"], "L", (snap(1064), RG_T), "D", CGND)
wire(dp["S"], "L", ER["D4"], "R", C_DHT)
wire(dp["+"], "L", (snap(1082), R33), "D", C33)
wire(dp["−"], "L", (snap(1100), RG_T), "D", CGND)

# --- relay + mist
wire(rpins["IN"], "R", EL["D26"], "L", C_RELAY)
wire(rpins["DC+"], "R", (snap(628), R5), "U", C5V)
wire(rpins["DC−"], "R", (snap(646), RG_B), "U", CGND)
wire(term["COM"], "L", (snap(262), R5), "U", C5V)
wire(term["NO"], "L", mpins["+"], "R", "#ff6f61")      # switched 5 V
wire(mpins["−"], "R", (snap(244), RG_B), "U", CGND)

# --- LED strip
wire(EL["D25"], "L", r_r, "R", C_LED)
wire(r_l, "L", strip["DIN"], "L", C_LED)
wire(strip["5V"], "L", (snap(340), R5), "U", C5V)
wire(strip["GND"], "L", (snap(358), RG_B), "U", CGND)

# --- external supply
wire(pplus, "D", (snap(1400), R5), "U", C5V)
wire(pminus, "D", (snap(1490), RG_B), "U", CGND)

# --- USB
P('<path d="M840,796 V846" stroke="#7a7a7a" stroke-width="9" stroke-linecap="round"/>'
  '<rect x="826" y="842" width="28" height="22" rx="3" fill="#555"/>')
text(866, 858, "USB: power + flashing", 12, "#444")

# --- legend + notes
LX, LY = 1330, 252
P(f'<rect x="{LX}" y="{LY}" width="350" height="600" rx="10" fill="#fafaf7" stroke="#dddad0"/>')
text(LX + 20, LY + 34, "Connections", 17, "#1d1d1d", weight="bold")
rows = [(C5V, "5 V (supply rail / VIN)"), (C33, "3.3 V (ESP32 3V3)"), (CGND, "GND (all grounds joined)"),
        (C_LDR, "GPIO 34 ← light AO"), (C_SOIL, "GPIO 35 ← soil AO"), (C_RAIN, "GPIO 32 ← rain AO"),
        (C_DHT, "GPIO 4 ← DHT11 data"), (C_SDA, "GPIO 21 → OLED SDA"), (C_SCL, "GPIO 22 → OLED SCL"),
        (C_LED, "GPIO 25 → 330 Ω → LED DIN"), (C_RELAY, "GPIO 26 → relay IN"),
        ("#ff6f61", "Relay NO → mist + (switched 5 V)")]
for i, (col, lab) in enumerate(rows):
    yy = LY + 64 + i * 25
    P(f'<path d="M{LX + 22},{yy} h34" stroke="{shade(col, .55)}" stroke-width="7.5" stroke-linecap="round"/>'
      f'<path d="M{LX + 22},{yy} h34" stroke="{col}" stroke-width="5" stroke-linecap="round"/>')
    text(LX + 68, yy + 4.5, lab, 13, "#333")
ny = LY + 64 + len(rows) * 25 + 22
text(LX + 20, ny, "Good to know", 17, "#1d1d1d", weight="bold")
notes = ["Relay VCC must be 5 V. On 3.3 V its LED", "lights but the relay never clicks.",
         "Mist board: bridge the “Direct spray” pads.",
         "Join the supply GND to ESP32 GND.",
         "Dashed VIN link: only to run the ESP32", "from the supply instead of USB.",
         "No supply yet? Keep LED brightness ≤ 50 %."]
for i, s in enumerate(notes):
    text(LX + 20, ny + 26 + i * 21, s, 12.5, "#444")

svg = (f'<svg xmlns="http://www.w3.org/2000/svg" width="{W}" height="{H}" viewBox="0 0 {W} {H}">'
       + "".join(parts) + "".join(wires) + "</svg>")
root = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
os.makedirs(os.path.join(root, "docs"), exist_ok=True)
with open(os.path.join(root, "docs", "wiring.svg"), "w", encoding="utf-8") as f:
    f.write(svg)
print("docs/wiring.svg written")
