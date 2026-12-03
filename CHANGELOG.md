# Changelog

## v2.5.1 - HTTPS you can trust, MCP over HTTPS
- **The station's own certificate authority:** made on the board once, name-constrained to
  `plantstation.local` and home-network addresses. It signs the HTTPS certificate (about 2 years,
  renewed by the board; a new IP gets a new certificate from the same CA).
- **Trust this station:** download `/ca.crt` (Settings → Security) and install it once per device.
  The browser warning goes away, and MCP clients can use `https://plantstation.local/mcp/<key>`
  (Claude Code via `NODE_EXTRA_CA_CERTS`, the Claude Desktop bridge via a CA file argument or
  `PLANT_MCP_CA`). The fingerprint is shown in the app and at `/api/tls`.
- **Steadier HTTPS memory:** 2 secure connections at once, idle ones closed after 10 s, the oldest
  closed for a newcomer. New `heap_block` (largest free block) in `/api/data`.
- **Fix:** a cooling pulse or dry-air burst now stops immediately when mist becomes blocked
  (a no-mist recipe like Desert, night pause, or daily limit) instead of finishing its run.

## v2.5.0 - standalone: your password, phone clock, HTTPS
- **Your own admin password**, set in the app (Settings → Security) and saved on the board; no
  rebuild needed. A fresh board (password `soundmind`) shows "Choose your own password".
- **BOOT button:** hold 3 to 8 s and let go to put the password back to `soundmind`;
  hold 10 s to forget Wi-Fi (was 5 s).
- **Choose your own MCP key** (e.g. `green-leaf-42`) on the MCP link page, or make a random one.
- **Clock from your phone:** the app sends the time and time zone when it opens, so day counting,
  the night pause and light hours work without internet. Internet time is still used when available.
- **HTTPS from the board:** `https://plantstation.local`, with an EC P-256 certificate the board
  makes for itself (for plantstation.local and its IP). The first visit on each device shows a
  browser warning once. Plain HTTP stays on for Home Assistant and MCP. Up to 3 secure connections.
- Removed the unfinished internet relay: the station is standalone by design.

## v2.4.2 - one-link MCP setup
- **MCP link with the token inside:** `http://plantstation.local/mcp/<token>`. Settings → AI assistant
  (MCP) → **Get MCP link** (admin login) shows it with Copy buttons and ready-made commands; add it
  to Claude Code with one command, no header needed. **New link** replaces the token.
- `.mcp.json` now only needs `PLANT_MCP_URL` set to your link.

## v2.4.1 - smart cooling
- **Smart cooling:** every 10 minutes of cooling pulses is checked. If the temperature didn't drop
  by at least 0.5 °C, mist can't cool this room (air already humid, or the room is warmer than the
  target), so cooling pauses for 1 hour instead of wetting the air for nothing. You're told in the
  app ("Can't cool this room"), on the OLED Mist & Light slide, over MCP and with a new Home
  Assistant **Mist Can't Cool** problem sensor. Dry-air bursts still work during the pause.
- **The daily mist count is saved**, so restarting the station no longer resets the daily limit.
- **MCP token made by the board:** Settings → AI assistant (MCP) → **Get token** opens a page (admin
  login) with the token, ready-to-copy setup commands and a **New token** button. Assistants no
  longer need your admin password (it still works).
- `.mcp.json` in the repository: Claude Code picks up the plant station when opened in this
  folder, reading the token from the `PLANT_TOKEN` environment variable.
- `tools/mcp_test.py` now also tests the token (47 checks, plus a `new-token` phase).

## v2.4.0 - MCP server and your own recipes
- **MCP server on the board** at `POST /mcp` (Streamable HTTP, JSON responses). AI assistants
  such as Claude can read status, stats and history, save / delete / start recipes, change
  growth stages, read and change rules, set modes and mist now. Needs the admin password as a
  Bearer token.
- **Your own recipes**, saved in the board's flash (`/recipes.json`, LittleFS): up to 17, with
  1-4 stages each. Added over MCP or `POST /api/recipe`, shown in the app as "Yours", deletable.
- **Limits for AI changes:** daily mist limit 1-60 min, night pause can't be switched off, bursts
  up to 60 s, cooling pulses up to 15 s and at least 30 s apart. Recipes are checked and wrong
  values are rejected with a reason.
- App: Settings → **AI assistant (MCP)** card with the address and a ready-to-copy command.
- Home Assistant's recipe selector now lists your own recipes too.
- New library: ArduinoJson 7.2.1.

## v2.3.0 - recipes take charge
- Choosing a recipe or tapping **Planted today** puts the mist and grow light on automatic.
- When either is switched off or on by hand later, you're told and offered a one-tap fix:
  a **Make automatic** card on Home and the Plant tab, a toast when you flip the switch,
  "! Set mist to Auto" on the OLED Plant slide (plus a warning sign on the Mist & Light slide),
  and a new Home Assistant **Automation Off** problem sensor. (Desert never mists, so its mist
  rule doesn't count.)
- Mist switched on by hand now returns to **automatic** after its 10-minute safety limit
  (it used to switch off).
- API/MQTT state: new `manual` ("mist", "light", "mist,light" or "") and `manual_any` fields.

## v2.2.1
- Dry-air mist now rests **30 s** between bursts (was 5 min) and the rest is set in seconds
  (10 s to 60 min). API/MQTT key `mist_gap_s`; the old `mist_gap_m` still works.

## v2.2.0 - plant recipes
- New **Plant** tab: pick a recipe (General, Coriander, Rainforest, Desert, Seed starting,
  Microgreens or Custom). Each recipe has target ranges for soil, humidity, temperature and
  grow-light hours, per growth stage.
- Growth stages move on by themselves after their number of days. **I see sprouts** /
  **Next stage** moves on early; **Planted today** restarts day 1. Targets ease into a new stage
  over 2 days; light hours change at once.
- Stage changes show as a message in the app, on the OLED and in Home Assistant.
- **Cooling pulses:** when it's hotter than the recipe allows, mist 5 s, wait 60 s, check again,
  until it's 0.5 °C under the maximum.
- Mist safety: stops at the recipe's humidity maximum, pauses at night (8 PM–6 AM), and has a
  daily limit (15 min). The Desert recipe never mists.
- In-range score for the last 24 h and a "needs water in about N h" forecast.
- History charts show the recipe's target range as a green band.
- New OLED Plant slide; new Home Assistant sensors (recipe, stage, day, in-range score, water in)
  and a recipe selector.
- **Changed settings:** the old "mist at X °C", "mist below X % humidity", "dry soil below X %" and
  light "from/to" hours are replaced by the recipe. After updating, the station starts on the
  General recipe (similar to the old defaults) and the grow light's day starts at 6 AM.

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
