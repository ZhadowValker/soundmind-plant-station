"""Build the public release binaries into dist/.

    python tools/build_release.py

Produces (X.Y.Z = FW_VERSION from src/main.cpp):
  dist/plant-station-vX.Y.Z-full.bin  - complete image, flash at address 0x0
                                        (web flasher / esptool, first install)
  dist/plant-station-vX.Y.Z-ota.bin   - app only, for the /update web page
                                        or PlatformIO OTA (updates)
  dist/SHA256SUMS.txt

Release builds ignore secrets.ini, so they use the default OTA password
"soundmind" (see README > Security).
"""
import glob
import hashlib
import os
import re
import shutil
import subprocess
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
PIO_HOME = os.environ.get("PLATFORMIO_CORE_DIR", os.path.expanduser("~/.platformio"))


def find_pio():
    exe = shutil.which("pio") or shutil.which("platformio")
    if exe:
        return [exe]
    for cand in (os.path.join(PIO_HOME, "penv", "Scripts", "pio.exe"),
                 os.path.join(PIO_HOME, "penv", "bin", "pio")):
        if os.path.isfile(cand):
            return [cand]
    return [sys.executable, "-m", "platformio"]


def esptool_cmd():
    try:
        import esptool  # noqa: F401
        return [sys.executable, "-m", "esptool"]
    except ImportError:
        pass
    script = os.path.join(PIO_HOME, "packages", "tool-esptoolpy", "esptool.py")
    for py in (os.path.join(PIO_HOME, "penv", "Scripts", "python.exe"),
               os.path.join(PIO_HOME, "penv", "bin", "python")):
        if os.path.isfile(py) and os.path.isfile(script):
            return [py, script]
    sys.exit("esptool not found - run: pip install esptool")


def main():
    src = open(os.path.join(ROOT, "src", "main.cpp"), encoding="utf-8").read()
    version = re.search(r'#define\s+FW_VERSION\s+"([^"]+)"', src).group(1)
    env = dict(os.environ, SM_RELEASE="1")
    env.pop("OTA_PASS", None)
    subprocess.check_call(find_pio() + ["run", "-e", "esp32dev"], cwd=ROOT, env=env)

    build = os.path.join(ROOT, ".pio", "build", "esp32dev")
    boot_app0 = glob.glob(os.path.join(PIO_HOME, "packages", "framework-arduinoespressif32*",
                                       "tools", "partitions", "boot_app0.bin"))
    if not boot_app0:
        sys.exit("boot_app0.bin not found in the PlatformIO packages")
    dist = os.path.join(ROOT, "dist")
    os.makedirs(dist, exist_ok=True)
    full = os.path.join(dist, f"plant-station-v{version}-full.bin")
    ota = os.path.join(dist, f"plant-station-v{version}-ota.bin")

    subprocess.check_call(esptool_cmd() + [
        "--chip", "esp32", "merge_bin", "-o", full,
        "--flash_mode", "dio", "--flash_freq", "40m", "--flash_size", "4MB",
        "0x1000", os.path.join(build, "bootloader.bin"),
        "0x8000", os.path.join(build, "partitions.bin"),
        "0xe000", boot_app0[0],
        "0x10000", os.path.join(build, "firmware.bin")])
    shutil.copyfile(os.path.join(build, "firmware.bin"), ota)

    with open(os.path.join(dist, "SHA256SUMS.txt"), "w") as f:
        for p in (full, ota):
            f.write(f"{hashlib.sha256(open(p, 'rb').read()).hexdigest()}  {os.path.basename(p)}\n")
    print(f"\nRelease v{version} ready in dist/:")
    for p in (full, ota):
        print(f"  {os.path.basename(p)}  {os.path.getsize(p):,} bytes")


if __name__ == "__main__":
    main()
