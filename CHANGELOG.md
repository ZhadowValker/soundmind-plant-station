# Changelog

## v2.1.1
- OLED no longer shows a warning sign for humid air (above 60 %). It now warns
  only for dry air (below 30 %), matching the app and the plant-health message.

## v2.1.0 - first public release
- Open-sourced under the MIT license.
- OTA password now comes from a git-ignored `secrets.ini` (default `soundmind`).
- MQTT stays off until you set a broker in the app (no hard-coded IP).
- History charts show minutes when less than 3 hours of data exist.
- New tools: demo server (`tools/mock_server.py`), release builder,
  wiring-diagram generator and an Arduino IDE sketch exporter.
- GitHub Actions builds the firmware on every push and attaches binaries to releases.

## v2.0.1
- Calibration hint icon no longer stretches.
- Grow light hours read "12 AM and midnight" instead of "12 AM and 12 AM".

## v2.0
- New phone app with Home, Rules, History and Settings tabs, installable to the home screen.
- Soil and rain calibration, 24 h history with charts, health messages on the OLED.

## v1.6
- Mist maker (relay) and a 12-LED WS2812B grow light with automation rules.

## v1.0
- Sensors, OLED slides, Wi-Fi pairing portal, web dashboard, MQTT + Home Assistant, OTA.
