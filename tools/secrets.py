"""PlatformIO pre-build script: inject private settings without committing them.

Order of precedence for the OTA / web-update password:
  1. environment variable OTA_PASS
  2. secrets.ini  ->  [secrets] ota_pass = ...
  3. the default compiled into main.cpp ("soundmind")

Set SM_RELEASE=1 to ignore 1 and 2 (used for public release builds).
"""
import configparser
import os

Import("env")  # noqa: F821  (provided by PlatformIO/SCons)

pw = None
if os.environ.get("SM_RELEASE") != "1":
    pw = os.environ.get("OTA_PASS")
    path = os.path.join(env.subst("$PROJECT_DIR"), "secrets.ini")
    if not pw and os.path.isfile(path):
        cfg = configparser.ConfigParser()
        cfg.read(path)
        pw = cfg.get("secrets", "ota_pass", fallback=None)
        mqtt = cfg.get("secrets", "mqtt_host", fallback=None)
        if mqtt:
            env.Append(CPPDEFINES=[("MQTT_DEFAULT_HOST", env.StringifyMacro(mqtt))])

if pw:
    env.Append(CPPDEFINES=[("OTA_PASS", env.StringifyMacro(pw))])
    if env.GetProjectOption("upload_protocol", "") == "espota":
        env.Append(UPLOAD_FLAGS=["--auth=" + pw])
    print("secrets.py: using your private OTA password")
else:
    print("secrets.py: using the default OTA password (see README > Security)")
