"""Create an Arduino IDE sketch folder from the PlatformIO sources.

    python tools/make_arduino_sketch.py

Writes arduino/PlantStation/PlantStation.ino (+ app_html.h, icon_png.h).
Open that .ino in the Arduino IDE (see README > Build with the Arduino IDE).
Re-run it after every change in src/ - the folder is a generated copy.
"""
import os
import shutil

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
OUT = os.path.join(ROOT, "arduino", "PlantStation")

os.makedirs(OUT, exist_ok=True)
shutil.copyfile(os.path.join(ROOT, "src", "main.cpp"), os.path.join(OUT, "PlantStation.ino"))
for name in ("app_html.h", "icon_png.h"):
    shutil.copyfile(os.path.join(ROOT, "src", name), os.path.join(OUT, name))
print("Arduino sketch written to arduino/PlantStation/ - open PlantStation.ino")
