// SoundMind Plant Station - MCP server (Model Context Protocol)
//
// Lets an AI assistant (Claude Code, Claude Desktop, any MCP client) read the station and
// manage recipes and rules over your home network:
//     POST http://plantstation.local/mcp      (Streamable HTTP, plain JSON responses)
//     Authorization: Bearer <your admin / OTA password>
//
// Included from main.cpp (after the web helpers); it uses main.cpp's globals.
#pragma once
#include <vector>

// MCP clients may change rules only inside these limits. The app can go further.
// The firmware's own limits (10-min manual mist, recipe humidity cap, ...) always apply too.
#define MCP_DAY_MAX_MIN   60    // daily automatic-mist limit: 1-60 min (0 = "no limit" not allowed)
#define MCP_SPRAY_MAX_S   60    // one dry-air burst / "mist now"
#define MCP_PULSE_MAX_S   15    // one cooling pulse
#define MCP_COOL_GAP_MIN  30    // shortest wait between cooling pulses

const char MCP_TOOLS[] PROGMEM = R"JSON([
{"name":"get_status","title":"Live status","description":"Live readings (soil moisture %, air temperature C, air humidity %, sunlight %, rain), plant health, the active recipe and growth stage, today's targets, what the mist and grow light are doing and why, the in-range score and the water forecast. Call this first.","inputSchema":{"type":"object","properties":{}},"annotations":{"readOnlyHint":true}},
{"name":"get_stats","title":"Statistics","description":"Min / max / average of each sensor over the last N hours (max 24, the station keeps 24 h in RAM and starts again after a restart), the % of time everything was inside the recipe's ranges, how often the mist and grow light ran, mist seconds used today and the water forecast.","inputSchema":{"type":"object","properties":{"hours":{"type":"integer","minimum":1,"maximum":24,"default":24}}},"annotations":{"readOnlyHint":true}},
{"name":"get_history","title":"History","description":"Readings over the last N hours averaged into steps of step_minutes. Each row: [minutes_ago, temp_c, humidity_pct, light_pct, soil_pct, mist_ran, light_on]. Use it to spot trends; use get_stats for summaries.","inputSchema":{"type":"object","properties":{"hours":{"type":"integer","minimum":1,"maximum":24,"default":24},"step_minutes":{"type":"integer","minimum":5,"maximum":120,"default":30}}},"annotations":{"readOnlyHint":true}},
{"name":"list_recipes","title":"List recipes","description":"All recipes (built-in, custom and the user's own) with every growth stage: days (0 = until moved on by hand), soil % [low, high], air humidity % [low, high], temperature C [low, high] and grow-light hours per day. Also says which recipe is active.","inputSchema":{"type":"object","properties":{}},"annotations":{"readOnlyHint":true}},
{"name":"save_recipe","title":"Save a recipe","description":"Create or replace one of the user's own recipes (built-ins can't be changed; give a new id instead). 1-4 growth stages. The station moves to the next stage after 'days' (0 = stays until the user taps Next stage). Targets: soil moisture % and air humidity % (0-100), temperature C (0-50), grow-light hours per day (0-24; 0 = dark, e.g. for germination). The station can raise humidity (mist) and add light; it cannot water or heat, it only warns. Set mist=false for plants that must stay dry (cactus). Saving does not start the recipe; call use_recipe for that.","inputSchema":{"type":"object","required":["id","name","stages"],"properties":{"id":{"type":"string","pattern":"^[a-z0-9_-]{2,19}$","description":"lowercase id, e.g. 'tomato'"},"name":{"type":"string","maxLength":23},"desc":{"type":"string","maxLength":71,"description":"one short sentence"},"icon":{"type":"string","enum":["leaf","sprout","trees","sun","seed","cog"]},"mist":{"type":"boolean","default":true},"stages":{"type":"array","minItems":1,"maxItems":4,"items":{"type":"object","required":["name","days","soil","hum","temp","light"],"properties":{"name":{"type":"string","maxLength":15},"days":{"type":"integer","minimum":0,"maximum":120},"soil":{"type":"array","items":{"type":"integer","minimum":0,"maximum":100},"minItems":2,"maxItems":2},"hum":{"type":"array","items":{"type":"integer","minimum":0,"maximum":100},"minItems":2,"maxItems":2},"temp":{"type":"array","items":{"type":"integer","minimum":0,"maximum":50},"minItems":2,"maxItems":2},"light":{"type":"integer","minimum":0,"maximum":24}}}}}},"annotations":{"destructiveHint":false}},
{"name":"delete_recipe","title":"Delete a recipe","description":"Delete one of the user's own recipes. Built-in recipes and the recipe in use can't be deleted.","inputSchema":{"type":"object","required":["id"],"properties":{"id":{"type":"string"}}},"annotations":{"destructiveHint":true}},
{"name":"use_recipe","title":"Start a recipe","description":"Switch the station to a recipe and start it at day 1 (stage 1) today. This also puts the mist and grow light on automatic so the recipe is in charge. Confirm with the user first if a plant is already growing, because the day count restarts.","inputSchema":{"type":"object","required":["id"],"properties":{"id":{"type":"string"}}},"annotations":{"destructiveHint":true}},
{"name":"set_stage","title":"Change growth stage","description":"'next' moves to the next growth stage now (e.g. when seeds have sprouted early), 'previous' undoes a move, 'restart' starts the active recipe again at day 1 today.","inputSchema":{"type":"object","required":["action"],"properties":{"action":{"type":"string","enum":["next","previous","restart"]}}}},
{"name":"get_rules","title":"Automation rules","description":"How the station reaches the recipe's targets: cooling pulses, dry-air bursts, daily mist limit, night pause, grow-light settings, plus the hard limits that always apply and the limits for AI changes.","inputSchema":{"type":"object","properties":{}},"annotations":{"readOnlyHint":true}},
{"name":"set_rules","title":"Change automation rules","description":"Change one or more rules; send only the ones to change. cool_on_s: cooling pulse length (2-15 s). cool_gap_s: wait between cooling pulses (30-900 s). mist_on_s: dry-air burst (3-60 s). mist_gap_s: rest after a dry-air burst (10-3600 s). mist_day_m: automatic mist limit per day (1-60 min). night_from / night_to: night pause hours (0-23; the pause itself can't be switched off from here). led_light: grow light turns on below this sunlight % (0-100). led_start: hour the grow-light day starts (0-23); its length comes from the recipe. led_bright: 0-255. led_effect: 'grow' (red+blue) or 'solid'. led_color: '#rrggbb' for solid.","inputSchema":{"type":"object","properties":{"cool_on_s":{"type":"integer","minimum":2,"maximum":15},"cool_gap_s":{"type":"integer","minimum":30,"maximum":900},"mist_on_s":{"type":"integer","minimum":3,"maximum":60},"mist_gap_s":{"type":"integer","minimum":10,"maximum":3600},"mist_day_m":{"type":"integer","minimum":1,"maximum":60},"night_from":{"type":"integer","minimum":0,"maximum":23},"night_to":{"type":"integer","minimum":0,"maximum":23},"led_light":{"type":"integer","minimum":0,"maximum":100},"led_start":{"type":"integer","minimum":0,"maximum":23},"led_bright":{"type":"integer","minimum":0,"maximum":255},"led_effect":{"type":"string","enum":["grow","solid"]},"led_color":{"type":"string","pattern":"^#[0-9a-fA-F]{6}$"}}}},
{"name":"set_mode","title":"Mist / light mode","description":"Set the mist or grow light to 'auto' (the recipe decides, recommended), 'on' (by hand; mist stops after 10 minutes and goes back to auto) or 'off' (the recipe can't use it; the app will warn the user).","inputSchema":{"type":"object","required":["output","mode"],"properties":{"output":{"type":"string","enum":["mist","light"]},"mode":{"type":"string","enum":["auto","on","off"]}}}},
{"name":"mist_now","title":"Mist now","description":"Spray one burst right now (mist_on_s seconds), whatever the mode. Use sparingly.","inputSchema":{"type":"object","properties":{}}}
])JSON";

static float r1(float x) { return roundf(x * 10) / 10; }
static String jsonStr(JsonDocument &d) { String s; serializeJson(d, s); return s; }

bool sampleInRange(const Sample &s) {
  bool good = s.s >= tgt.soilLo - 0.5f && s.s <= tgt.soilHi + 0.5f;
  if (s.flags & 4) good = good && s.t10 >= tgt.tLo * 10 && s.t10 <= tgt.tHi * 10;
  if (s.flags & 8) good = good && s.h >= tgt.humLo - 0.5f && s.h <= tgt.humHi + 0.5f;
  return good;
}

void putTargets(JsonObject o) {
  JsonArray a = o["soil_pct"].to<JsonArray>();     a.add(lroundf(tgt.soilLo)); a.add(lroundf(tgt.soilHi));
  a = o["humidity_pct"].to<JsonArray>();           a.add(lroundf(tgt.humLo));  a.add(lroundf(tgt.humHi));
  a = o["temp_c"].to<JsonArray>();                 a.add(lroundf(tgt.tLo));    a.add(lroundf(tgt.tHi));
  o["grow_light_hours"] = tgt.lightH;
  if (tgt.rampPct < 100) o["easing_into_stage_pct"] = tgt.rampPct;
}

String toolStats(int hours) {
  hours = constrain(hours, 1, 24);
  int n = min(histCount, hours * 12);
  JsonDocument d;
  d["recipe"] = rcpName(); d["stage"] = curStage().name;
  d["samples"] = n; d["minutes_between_samples"] = 5; d["hours_covered"] = r1(n * 5 / 60.0f);
  struct Acc { float mn = 1e9, mx = -1e9, sum = 0; int c = 0;
               void add(float v) { mn = min(mn, v); mx = max(mx, v); sum += v; c++; } } t, h, l, s;
  int inr = 0, mistWin = 0, mistRuns = 0, lightWin = 0;
  bool prev = false;
  for (int i = histCount - n; i < histCount; i++) {
    const Sample &x = histAt(i);
    if (x.flags & 4) t.add(x.t10 / 10.0f);
    if (x.flags & 8) h.add(x.h);
    l.add(x.l); s.add(x.s);
    if (sampleInRange(x)) inr++;
    bool m = x.flags & 1;
    if (m) { mistWin++; if (!prev) mistRuns++; }
    prev = m;
    if (x.flags & 2) lightWin++;
  }
  auto put = [&](const char *k, Acc &a) {
    if (!a.c) { d[k] = nullptr; return; }
    JsonObject o = d[k].to<JsonObject>();
    o["min"] = r1(a.mn); o["max"] = r1(a.mx); o["avg"] = r1(a.sum / a.c);
  };
  put("temp_c", t); put("humidity_pct", h); put("light_pct", l); put("soil_pct", s);
  if (n) d["in_range_pct"] = inr * 100 / n; else d["in_range_pct"] = nullptr;
  d["mist_runs"] = mistRuns;
  d["five_min_windows_with_mist"] = mistWin;
  d["grow_light_hours_approx"] = r1(lightWin * 5 / 60.0f);
  d["mist_seconds_today"] = mistUsedMs() / 1000;
  d["water_in_hours"] = waterInH;   // 0 = now, -1 = still learning, -2 = not soon
  putTargets(d["targets_now"].to<JsonObject>());
  d["note"] = "in_range_pct uses today's targets. History lives in RAM and starts again after a restart.";
  return jsonStr(d);
}

String toolHistory(int hours, int step) {
  hours = constrain(hours, 1, 24); step = constrain(step, 5, 120);
  int n = min(histCount, hours * 12), k = max(1, step / 5);
  JsonDocument d;
  d["columns"] = "minutes_ago, temp_c, humidity_pct, light_pct, soil_pct, mist_ran, light_on";
  JsonArray rows = d["rows"].to<JsonArray>();
  for (int g = histCount - n; g < histCount; g += k) {
    int e = min(histCount, g + k), tc = 0, hc = 0;
    float ts = 0, hs = 0, ls = 0, ss = 0; uint8_t f = 0;
    for (int i = g; i < e; i++) {
      const Sample &x = histAt(i);
      if (x.flags & 4) { ts += x.t10 / 10.0f; tc++; }
      if (x.flags & 8) { hs += x.h; hc++; }
      ls += x.l; ss += x.s; f |= x.flags;
    }
    int c = e - g;
    JsonArray r = rows.add<JsonArray>();
    r.add((histCount - e) * 5);
    if (tc) r.add(r1(ts / tc)); else r.add(nullptr);
    if (hc) r.add(lroundf(hs / hc)); else r.add(nullptr);
    r.add(lroundf(ls / c)); r.add(lroundf(ss / c));
    r.add(f & 1 ? 1 : 0); r.add(f & 2 ? 1 : 0);
  }
  return jsonStr(d);
}

String toolRules() {
  char b[900]; cfgJson(b, sizeof b);
  JsonDocument rules, d;
  deserializeJson(rules, b);
  rules.remove("mqtt_host"); rules.remove("soil_dry"); rules.remove("soil_wet"); rules.remove("rain_dry"); rules.remove("rain_wet");
  d["rules"] = rules;
  JsonObject hl = d["hard_limits"].to<JsonObject>();
  hl["manual_mist_on"] = "stops after 10 minutes, then back to auto";
  hl["auto_mist_stops_at"] = "the recipe's humidity maximum";
  hl["no_mist_recipes"] = "recipes with mist=false never mist automatically";
  hl["during_firmware_update"] = "mist off";
  JsonObject ml = d["limits_for_ai_changes"].to<JsonObject>();
  ml["mist_day_m"] = "1-60"; ml["mist_on_s"] = "3-60"; ml["cool_on_s"] = "2-15"; ml["cool_gap_s"] = "30-900";
  ml["night_pause"] = "can't be switched off by an AI assistant";
  return jsonStr(d);
}

// set_rules: check every value first, then apply them all (nothing changes if one is wrong)
bool toolSetRules(JsonObjectConst a, String &out) {
  struct R { const char *k; int lo, hi; };
  static const R ranges[] = {
    {"cool_on_s", 2, MCP_PULSE_MAX_S}, {"cool_gap_s", MCP_COOL_GAP_MIN, 900}, {"mist_on_s", 3, MCP_SPRAY_MAX_S},
    {"mist_gap_s", 10, 3600}, {"mist_day_m", 1, MCP_DAY_MAX_MIN}, {"night_from", 0, 23}, {"night_to", 0, 23},
    {"led_light", 0, 100}, {"led_start", 0, 23}, {"led_bright", 0, 255} };
  if (a.isNull() || a.size() == 0) { out = "send at least one rule to change; see get_rules"; return true; }
  std::vector<std::pair<String, String>> todo;
  for (JsonPairConst kv : a) {
    const char *k = kv.key().c_str();
    JsonVariantConst v = kv.value();
    bool found = false;
    for (const R &r : ranges) if (!strcmp(k, r.k)) {
      found = true;
      if (!v.is<float>() && !v.is<int>()) { out = String(k) + " must be a number"; return true; }
      int x = lroundf(v.as<float>());
      if (x < r.lo || x > r.hi) { out = String(k) + " must be " + r.lo + " to " + r.hi; return true; }
      todo.push_back({k, String(x)});
    }
    if (found) continue;
    if (!strcmp(k, "led_effect")) {
      String s = v | "";
      if (s != "grow" && s != "solid") { out = "led_effect must be 'grow' or 'solid'"; return true; }
      todo.push_back({k, s});
    } else if (!strcmp(k, "led_color")) {
      String s = v | "";
      bool ok = s.length() == 7 && s[0] == '#';
      for (int i = 1; ok && i < 7; i++) ok = isxdigit(s[i]);
      if (!ok) { out = "led_color must look like #ff00ff"; return true; }
      todo.push_back({k, s});
    } else if (!strcmp(k, "night")) {
      if (!(v | true)) { out = "the night pause can't be switched off by an AI assistant; the user can do it in the app"; return true; }
      todo.push_back({k, "1"});
    } else { out = String("unknown rule '") + k + "'; see get_rules"; return true; }
  }
  String changed;
  for (auto &p : todo) { setKV(p.first, p.second); changed += (changed.length() ? ", " : "") + p.first + "=" + p.second; }
  applyCfgChange();
  out = "Changed " + changed + ". Rules now: " + toolRules();
  return false;
}

String statusLine() {
  String s = String(rcpName()) + " · " + curStage().name;
  if (dayNum()) s += " · day " + String(dayNum());
  s += ". Targets: soil " + String(lroundf(tgt.soilLo)) + "-" + lroundf(tgt.soilHi) + "%, humidity " +
       lroundf(tgt.humLo) + "-" + lroundf(tgt.humHi) + "%, " + lroundf(tgt.tLo) + "-" + lroundf(tgt.tHi) +
       " C, grow light " + tgt.lightH + " h.";
  if (anyManual()) s += String(" Warning: ") + manualStr() + " not on automatic, so the recipe can't use it.";
  if (coolPaused()) s += String(" Cooling is paused for ") + coolPausedMin() + " min: 10 min of mist didn't lower the temperature.";
  return s;
}

// Run one tool. Returns true when the result is an error.
bool mcpCall(const String &name, JsonObjectConst a, String &out) {
  if (name == "get_status") { buildJson(jsonBuf, sizeof jsonBuf); out = jsonBuf; return false; }
  if (name == "get_stats")  { out = toolStats(a["hours"] | 24); return false; }
  if (name == "get_history"){ out = toolHistory(a["hours"] | 24, a["step_minutes"] | 30); return false; }
  if (name == "list_recipes") { out = String("{\"active\":\"") + rcpId() + "\",\"recipes\":" + recipesJson() + "}"; return false; }
  if (name == "get_rules")  { out = toolRules(); return false; }
  if (name == "set_rules")  return toolSetRules(a, out);
  if (name == "save_recipe") {
    Recipe r;
    String e = recipeFromJson(a, r);
    if (!e.length()) e = upsertUserRecipe(r);
    if (e.length()) { out = "Not saved: " + e; return true; }
    out = String("Saved recipe '") + r.id + "' (" + r.n + (r.n == 1 ? " stage)." : " stages).") +
          (strcmp(r.id, rcpId()) ? " Call use_recipe to start it." : " It's the active recipe, so the new targets apply now.");
    return false;
  }
  if (name == "delete_recipe") {
    String e = deleteUserRecipe(a["id"] | "");
    if (e.length()) { out = "Not deleted: " + e; return true; }
    out = String("Deleted recipe '") + (a["id"] | "") + "'.";
    return false;
  }
  if (name == "use_recipe") {
    int idx = findRecipe(a["id"] | "");
    if (idx < 0) {
      out = "No recipe with that id. Known ids:";
      for (int i = 0; i < nRcp; i++) out += String(" ") + rcps[i].id;
      return true;
    }
    plantNow(idx); applyCfgChange();
    out = "Started. " + statusLine() + " Mist and grow light are on automatic.";
    return false;
  }
  if (name == "set_stage") {
    String act = a["action"] | "";
    if (act == "next") {
      if (stageIdx + 1 >= stageCount()) { out = "Already at the last stage."; return true; }
      setStage(stageIdx + 1, nowEpoch());
    } else if (act == "previous") {
      if (stageIdx == 0) { out = "Already at the first stage."; return true; }
      setStage(stageIdx - 1, nowEpoch());
    } else if (act == "restart") {
      plantNow(rcpIdx);
    } else { out = "action must be next, previous or restart"; return true; }
    applyCfgChange();
    out = "Done. " + statusLine();
    return false;
  }
  if (name == "set_mode") {
    String o = a["output"] | "", m = a["mode"] | "";
    if ((o != "mist" && o != "light") || (m != "auto" && m != "on" && m != "off")) {
      out = "output must be mist or light, mode must be auto, on or off"; return true;
    }
    setKV(o == "mist" ? "mist" : "led", m); applyCfgChange();
    out = String(o == "mist" ? "Mist" : "Grow light") + " set to " + m + ".";
    if (m != "auto") out += " The recipe can't use it until it's back on auto; the app shows a warning.";
    return false;
  }
  if (name == "mist_now") {
    if (cfg.mistOnSec > MCP_SPRAY_MAX_S) { out = String("The burst is set to ") + cfg.mistOnSec +
        " s, above the " + MCP_SPRAY_MAX_S + " s limit for AI assistants. Lower mist_on_s first."; return true; }
    setKV("mist_burst", "1"); applyCfgChange();
    out = String("Misting for ") + cfg.mistOnSec + " s.";
    return false;
  }
  out = "Unknown tool '" + name + "'.";
  return true;
}

// ---------- JSON-RPC over HTTP ----------
String rpcId(JsonVariantConst id) { String s; serializeJson(id, s); return s.length() ? s : "null"; }

String rpcError(JsonVariantConst id, int code, const char *msg) {
  JsonDocument d;
  d["jsonrpc"] = "2.0"; d["id"] = id;
  d["error"]["code"] = code; d["error"]["message"] = msg;
  return jsonStr(d);
}

// One JSON-RPC message in, one response out ("" for notifications)
String mcpHandle(JsonVariantConst m) {
  const char *method = m["method"] | "";
  JsonVariantConst id = m["id"];
  bool note = id.isNull();
  if (!*method) return note ? "" : rpcError(id, -32600, "invalid request");
  String mt = method;
  if (mt.startsWith("notifications/")) return "";
  if (note) return "";
  String res;
  if (mt == "initialize") {
    const char *want = m["params"]["protocolVersion"] | "2025-06-18";
    const char *known[] = { "2025-06-18", "2025-03-26", "2024-11-05" };
    const char *pv = "2025-06-18";
    for (const char *k : known) if (!strcmp(want, k)) pv = k;
    JsonDocument d;
    d["protocolVersion"] = pv;
    d["capabilities"]["tools"]["listChanged"] = false;
    d["serverInfo"]["name"] = "soundmind-plant-station";
    d["serverInfo"]["title"] = "SoundMind Plant Station";
    d["serverInfo"]["version"] = FW_VERSION;
    d["instructions"] =
      "This is an ESP32 plant station. Call get_status first. A recipe holds target ranges per growth stage "
      "(soil moisture %, air humidity %, temperature C, grow-light hours a day) and the station moves through "
      "the stages by day count. The station can mist (raises humidity, cools a little) and run a grow light; "
      "it cannot water the soil or heat the room, so tell the user when the plant needs water or warmth. "
      "Use save_recipe to add recipes and use_recipe to start one (that restarts the day count, so ask first). "
      "Stats cover at most the last 24 hours.";
    res = jsonStr(d);
  } else if (mt == "ping") {
    res = "{}";
  } else if (mt == "tools/list") {
    res = String("{\"tools\":") + FPSTR(MCP_TOOLS) + "}";
  } else if (mt == "tools/call") {
    String name = m["params"]["name"] | "";
    String out;
    bool err = mcpCall(name, m["params"]["arguments"].as<JsonObjectConst>(), out);
    Serial.printf("MCP tool %s -> %s\n", name.c_str(), err ? "error" : "ok");
    JsonDocument d;
    JsonObject c = d["content"].to<JsonArray>().add<JsonObject>();
    c["type"] = "text"; c["text"] = out;
    d["isError"] = err;
    res = jsonStr(d);
  } else if (mt == "resources/list") {
    res = "{\"resources\":[]}";
  } else if (mt == "prompts/list") {
    res = "{\"prompts\":[]}";
  } else {
    return rpcError(id, -32601, "method not found");
  }
  return "{\"jsonrpc\":\"2.0\",\"id\":" + rpcId(id) + ",\"result\":" + res + "}";
}

// ---------- MCP token: made on the board, shown on /mcp-token after the admin login ----------
char mcpToken[33] = "";

void mcpNewToken() {
  const char *A = "abcdefghjkmnpqrstuvwxyz23456789";   // no look-alikes (i, l, o, 0, 1)
  size_t n = strlen(A);
  for (int i = 0; i < 24; i++) mcpToken[i] = A[esp_random() % n];
  mcpToken[24] = 0;
  prefs.putString("mcpTok", mcpToken);
  Serial.println("MCP: new token created");
}

// Your own MCP key: 8-32 characters, a-z, 0-9 and "-" (it goes in a web address)
bool mcpKeyOk(const String &k) {
  if (k.length() < 8 || k.length() > 32) return false;
  for (char c : k) if (!(islower(c) || isdigit(c) || c == '-')) return false;
  return true;
}

void mcpLoadToken() {
  strlcpy(mcpToken, prefs.getString("mcpTok", "").c_str(), sizeof mcpToken);
  if (!mcpKeyOk(mcpToken)) mcpNewToken();   // first start: make one
}

bool mcpAuthOK() {
  if (server.authenticate("admin", adminPass)) return true;   // Basic admin:<password>
  String h = server.header("Authorization");
  return h == String("Bearer ") + mcpToken || h == String("Bearer ") + adminPass;
}

// Token page (admin login): shows the token, ready-made commands and a "New token" button
void handleMcpTokenPage() {
  if (!authOK()) return;
  String err;
  if (server.method() == HTTP_POST) {
    String k = server.arg("key");
    k.trim(); k.toLowerCase();
    if (!k.length()) mcpNewToken();                                    // "New random key"
    else if (mcpKeyOk(k)) { strlcpy(mcpToken, k.c_str(), sizeof mcpToken); prefs.putString("mcpTok", mcpToken); }
    else err = "Use 8 to 32 characters: a-z, 0-9 and -";
    if (!err.length()) { server.sendHeader("Location", "/mcp-token"); server.send(303); return; }
  }
  String ip = WiFi.localIP().toString();
  String p = FPSTR(PAGE_HEAD);
  p += F("<style>.t{font:600 18px ui-monospace,Consolas,monospace;letter-spacing:.04em;background:#2f9e6b1f;color:#2f9e6b;"
         "border-radius:12px;padding:12px;margin:14px 0 6px;word-break:break-all}"
         "pre{font:12px/1.5 ui-monospace,Consolas,monospace;text-align:left;white-space:pre-wrap;word-break:break-all;"
         "background:#8881;border-radius:10px;padding:10px;margin:6px 0 4px}.s{font-size:13px;text-align:left;margin:16px 0 0}"
         "button.g{background:#8882;color:inherit}</style>");
  String link = "http://" HOSTNAME ".local/mcp/" + String(mcpToken);
  String linkIp = "http://" + ip + "/mcp/" + String(mcpToken);
  p += F("<h1>MCP link</h1><p>Add this link to your AI assistant to connect it to the plant station. "
         "The token is inside the link, so keep it private.</p>");
  p += "<div class=t id=lnk>" + link + "</div>";
  p += F("<button onclick=\"cp('lnk')\">Copy link</button>");
  p += "<p class=s>If <code>" HOSTNAME ".local</code> doesn't work on your computer, use the IP address:</p>"
       "<pre id=lip>" + linkIp + "</pre><button class=g onclick=\"cp('lip')\">Copy</button>";
  p += F("<p class=s><b>Claude Code</b> (command line):</p>");
  p += "<pre id=c2>claude mcp add --transport http plantstation " + link + "</pre><button class=g onclick=\"cp('c2')\">Copy</button>";
  p += F("<p class=s><b>Claude Code in this project's folder</b> (PowerShell, then restart the Claude app):</p>");
  p += "<pre id=c1>setx PLANT_MCP_URL \"" + link + "\"</pre><button class=g onclick=\"cp('c1')\">Copy</button>";
  String slink = "https://" HOSTNAME ".local/mcp/" + String(mcpToken);
  p += F("<p class=s><b>Secure link (HTTPS)</b>, the same key, encrypted:</p>");
  p += "<pre id=sl>" + slink + "</pre><button class=g onclick=\"cp('sl')\">Copy</button>";
  p += F("<p class=s>MCP clients only accept it after you trust the station once: download "
         "<a href=/ca.pem download=plantstation-ca.pem style=\"color:#2f9e6b\">plantstation-ca.pem</a>, then:</p>");
  p += F("<p class=s><b>Claude Code</b> (PowerShell, then restart the Claude app):</p>"
         "<pre id=c3>setx NODE_EXTRA_CA_CERTS \"$env:USERPROFILE\\Downloads\\plantstation-ca.pem\"</pre>"
         "<button class=g onclick=\"cp('c3')\">Copy</button>");
  p += "<pre id=c4>claude mcp add --transport http plantstation " + slink + "</pre><button class=g onclick=\"cp('c4')\">Copy</button>";
  p += F("<p class=s><b>Claude Desktop bridge:</b> add the file as a third argument, or set "
         "<code>PLANT_MCP_CA</code> to it. See the README.</p>");
  p += F("<p class=s>Everything stays on your home Wi-Fi. Claude on the web and phones can't reach the station.</p>");
  p += "<p class=s>Token on its own, for an <code>Authorization: Bearer</code> header:</p><pre id=tok>" + String(mcpToken) +
       "</pre><button class=g onclick=\"cp('tok')\">Copy</button>";
  p += F("<p class=s><b>Choose your own key</b> (easy to remember, e.g. green-leaf-42). Assistants using the old link stop working.</p>");
  if (err.length()) p += "<p style=\"color:#d0463f;font-size:13px\">" + err + "</p>";
  p += F("<form method=POST action=/mcp-token style=\"display:flex;gap:8px\"><input name=key required minlength=8 maxlength=32 "
         "pattern=\"[a-z0-9\\-]{8,32}\" placeholder=green-leaf-42 autocapitalize=off autocomplete=off "
         "style=\"flex:1;min-width:0;font:inherit;padding:10px;border-radius:10px;border:1px solid #8885;background:transparent;color:inherit\">"
         "<button style=\"margin:0\">Save</button></form>"
         "<form method=POST action=/mcp-token onsubmit=\"return confirm('Make a new random key? Assistants using the old link stop working.')\">"
         "<button class=g style=\"margin-top:14px\">New random key</button></form>"
         "<p><a href=/#settings style=\"color:#2f9e6b\">Back to the app</a></p></div>"
         "<script>function cp(id){const t=document.getElementById(id).textContent;"
         "const d=()=>{const a=document.createElement('textarea');a.value=t;document.body.appendChild(a);a.select();"
         "document.execCommand('copy');a.remove()};"
         "(navigator.clipboard&&isSecureContext?navigator.clipboard.writeText(t):Promise.reject()).catch(d)"
         ".finally(()=>{const b=event.target;b.textContent='Copied';setTimeout(()=>b.textContent='Copy',1500)})}</script>"
         "</body></html>");
  server.send(200, "text/html; charset=utf-8", p);
}

void handleMcpCore(bool linkOK);
String mcpProcess(const String &body, int &status);
void handleMcp() { handleMcpCore(false); }

// /mcp/<token>: the token is in the link, so the assistant needs no header. Wrong token = 404.
bool handleMcpLink() {
  String u = server.uri();
  if (!u.startsWith("/mcp/")) return false;
  String tok = u.substring(5);
  if (tok.endsWith("/")) tok.remove(tok.length() - 1);
  if (tok.length() < 8 || tok != mcpToken) {
    server.send(404, "application/json", "{\"jsonrpc\":\"2.0\",\"id\":null,\"error\":{\"code\":-32001,\"message\":\"Unknown MCP link. Get the current one in the app: Settings, AI assistant (MCP).\"}}");
    return true;
  }
  handleMcpCore(true);
  return true;
}

void handleMcpCore(bool linkOK) {
  server.sendHeader("Access-Control-Allow-Origin", "*");
  if (server.method() == HTTP_OPTIONS) {
    server.sendHeader("Access-Control-Allow-Methods", "POST, OPTIONS");
    server.sendHeader("Access-Control-Allow-Headers", "Authorization, Content-Type, Accept, Mcp-Session-Id, MCP-Protocol-Version");
    server.send(204);
    return;
  }
  if (server.method() != HTTP_POST) {   // no server-to-client event stream on this small server
    server.sendHeader("Allow", "POST");
    server.send(405, "text/plain", "Use POST with JSON-RPC (MCP Streamable HTTP)");
    return;
  }
  if (!linkOK && !mcpAuthOK()) {
    server.sendHeader("WWW-Authenticate", "Bearer realm=\"plantstation\"");
    server.send(401, "application/json",
      "{\"jsonrpc\":\"2.0\",\"id\":null,\"error\":{\"code\":-32001,\"message\":\"Send Authorization: Bearer <MCP token>. Get the token in the app: Settings, AI assistant (MCP), Get token.\"}}");
    return;
  }
  int st;
  String out = mcpProcess(server.arg("plain"), st);
  if (st == 202) { server.send(202); return; }
  server.send(st, "application/json", out);
}

// Run one HTTP body of JSON-RPC (single message or batch). status: 200, 202 (nothing to send) or 400.
// Used by POST /mcp, /mcp/<token> and the internet relay.
String mcpProcess(const String &body, int &status) {
  JsonDocument req;
  if (deserializeJson(req, body)) {
    status = 400;
    return "{\"jsonrpc\":\"2.0\",\"id\":null,\"error\":{\"code\":-32700,\"message\":\"parse error\"}}";
  }
  String out;
  if (req.is<JsonArray>()) {                 // batch (older MCP versions)
    for (JsonVariantConst m : req.as<JsonArrayConst>()) {
      String r = mcpHandle(m);
      if (r.length()) out += (out.length() ? "," : "") + r;
    }
    if (out.length()) out = "[" + out + "]";
  } else {
    out = mcpHandle(req.as<JsonVariantConst>());
  }
  status = out.length() ? 200 : 202;   // 202 = notifications only
  return out;
}
