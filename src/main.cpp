// =============================================================
//  SoundMind Plant Station - ESP32 DevKit (WROOM-32)
//  Open source (MIT) - wiring, build and update steps in README.md
//  - DHT11, LDR, soil moisture (AO), rain (AO)
//  - SH1106 OLED: boot logo + auto-scrolling slides
//  - Mist maker (relay, GPIO 26) + 12 x WS2812B grow light (GPIO 25)
//    driven by plant recipes with growth stages, set from the phone web app
//  - Wi-Fi pairing portal (WiFiManager), mDNS plantstation.local
//  - Phone app at /, JSON API at /api/data, history at /api/history
//  - HTTPS on port 443 with the board's own certificate (https.h); HTTP stays on port 80
//  - MCP server for AI assistants (mcp.h); admin password set in the app
//  - Clock and time zone from the phone when the app opens (no internet needed)
//  - OTA: web upload at /update (+ PlatformIO espota)
//  - MQTT state + Home Assistant auto-discovery
//  - BOOT button: hold 3-8 s = password back to "soundmind"; hold 10 s = forget Wi-Fi
// =============================================================
#include <Arduino.h>
#include <Wire.h>
#include <U8g2lib.h>
#include <WiFi.h>
#include <WiFiManager.h>
#include <WebServer.h>
#include <ESPmDNS.h>
#include <ArduinoOTA.h>
#include <Update.h>
#include <PubSubClient.h>
#include <Preferences.h>
#include <time.h>
#include <Adafruit_NeoPixel.h>
#include <LittleFS.h>
#include <ArduinoJson.h>
#include "qrcode.h"   // ESP-IDF built-in QR generator

// ---- pins ----
#define PIN_SDA   21
#define PIN_SCL   22
#define OLED_ADDR 0x3C
#define PIN_DHT   4
#define PIN_LDR   34  // AO (ADC1)
#define PIN_SOIL  35  // AO (ADC1, input-only) - lower voltage = wetter
#define PIN_RAIN  32  // AO (ADC1) - lower voltage = wetter
#define PIN_BOOT  0   // on-board BOOT button
#define PIN_LED   25  // WS2812B data in (via 330 ohm)
#define PIN_MIST  26  // relay IN (low level trigger)
#define LED_COUNT 12
#define MIST_MANUAL_MAX_MS (10UL * 60 * 1000)   // manual "On" safety limit

// 1 = 1.3" SH1106, 0 = 0.96" SSD1306
#define OLED_IS_SH1106 1

// ---- thresholds ----
#define RAMP_SECS    (2UL * 86400)   // targets blend into a new stage over 2 days
#define RAIN_WET_PCT 30   // at/above = rain YES

// ---- identity / network ----
#define FW_VERSION        "2.5.1"
#define HOSTNAME          "plantstation"
#define AP_NAME           "SoundMind-Setup"
#define MQTT_BASE         "soundmind/plantstation"
#ifndef MQTT_DEFAULT_HOST
#define MQTT_DEFAULT_HOST ""   // empty = MQTT off until a broker is set in the app
#endif
#define TZ_INFO           "IST-5:30"
#ifndef OTA_PASS
#define OTA_PASS "soundmind"
#endif

#if OLED_IS_SH1106
U8G2_SH1106_128X64_NONAME_F_HW_I2C oled(U8G2_R0, U8X8_PIN_NONE);
#else
U8G2_SSD1306_128X64_NONAME_F_HW_I2C oled(U8G2_R0, U8X8_PIN_NONE);
#endif

WiFiManager  wm;
WebServer    server(80);
WiFiClient   net;
PubSubClient mqtt(net);
WiFiManagerParameter *mqttParam = nullptr;

char mqttHost[40] = MQTT_DEFAULT_HOST;
// Admin password: you choose it in the app (Settings, Security). Starts as OTA_PASS from the build
// ("soundmind" for release files) and goes back to that when you hold BOOT for 3-8 s.
char adminPass[33] = OTA_PASS;
bool passIsDefault() { return !strcmp(adminPass, "soundmind"); }
// Time zone as a POSIX string; set from your phone when you open the app (no internet needed)
char tzInfo[24] = TZ_INFO;
bool httpsOnFlag = false;   // HTTPS server running (see https.h)
char devId[8];
char clientId[32];
bool servicesStarted = false;
bool oledOk = true;
volatile bool otaActive = false;

// ---------- 8x8 icons (XBM, LSB = left pixel) ----------
static const unsigned char ICON_TEMP[]  U8X8_PROGMEM = {0x0C,0x0C,0x0C,0x0C,0x1E,0x1E,0x0C,0x00};
static const unsigned char ICON_DROP[]  U8X8_PROGMEM = {0x08,0x1C,0x1C,0x3E,0x3E,0x3E,0x1C,0x00};
static const unsigned char ICON_SUN[]   U8X8_PROGMEM = {0x08,0x2A,0x1C,0x7F,0x1C,0x2A,0x08,0x00};
static const unsigned char ICON_RAIN[]  U8X8_PROGMEM = {0x1C,0x3E,0x7F,0x7F,0x00,0x15,0x2A,0x00};
static const unsigned char ICON_PLANT[] U8X8_PROGMEM = {0x63,0x36,0x08,0x08,0x3E,0x3E,0x1C,0x00};
static const unsigned char ICON_WIFI[]  U8X8_PROGMEM = {0x00,0x3C,0x42,0x18,0x24,0x00,0x18,0x00};

// ---------- DHT11 (no library) ----------
static portMUX_TYPE dhtMux = portMUX_INITIALIZER_UNLOCKED;

static uint32_t waitLevel(int pin, int level, uint32_t timeoutUs) {
  uint32_t t0 = micros();
  while (digitalRead(pin) == level) {
    if (micros() - t0 > timeoutUs) return 0;
  }
  return micros() - t0;
}

bool dhtRead(float &tempC, float &hum) {
  uint8_t d[5] = {0};
  uint32_t lows[40], highs[40];
  pinMode(PIN_DHT, OUTPUT);
  digitalWrite(PIN_DHT, LOW);
  delay(20);
  bool ok = true;
  portENTER_CRITICAL(&dhtMux);
  pinMode(PIN_DHT, INPUT_PULLUP);
  delayMicroseconds(40);
  if (!waitLevel(PIN_DHT, LOW, 100)) ok = false;
  if (ok && !waitLevel(PIN_DHT, HIGH, 100)) ok = false;
  for (int i = 0; ok && i < 40; i++) {
    lows[i]  = waitLevel(PIN_DHT, LOW, 100);
    highs[i] = waitLevel(PIN_DHT, HIGH, 100);
    if (!lows[i] || !highs[i]) ok = false;
  }
  portEXIT_CRITICAL(&dhtMux);
  if (!ok) return false;
  for (int i = 0; i < 40; i++) {
    d[i / 8] <<= 1;
    if (highs[i] > lows[i]) d[i / 8] |= 1;
  }
  if ((uint8_t)(d[0] + d[1] + d[2] + d[3]) != d[4]) return false;
  hum   = d[0] + d[1] / 10.0f;
  tempC = (d[2] & 0x7F) + d[3] / 10.0f;
  if (d[2] & 0x80) tempC = -tempC;
  return true;
}

// ---------- settings (saved in flash, edited from the app / MQTT) ----------
enum { M_AUTO = 0, M_ON = 1, M_OFF = 2 };
const char *MODE_NAMES[] = { "auto", "on", "off" };
const char *MODE_LABELS[] = { "Auto", "On", "Off" };

struct Cfg {
  uint8_t  mistMode = M_AUTO;
  uint16_t mistOnSec = 20;       // humidity burst length
  uint16_t mistGapSec = 30;      // rest between humidity bursts (lets the mist spread before re-checking)
  uint8_t  coolOnSec = 5;        // cooling pulse length
  uint16_t coolGapSec = 60;      // wait between cooling pulses
  uint8_t  mistDayMin = 15;      // automatic mist limit per day (0 = no limit)
  bool     nightPause = true;    // no automatic mist at night (wet leaves overnight = fungus)
  uint8_t  nightFrom = 20, nightTo = 6;
  bool     relayInv = false;     // true = active-HIGH relay / NPN driver
  uint8_t  ledMode = M_AUTO;
  uint8_t  ledLight = 30;        // light on when daylight below this %
  uint8_t  ledEffect = 0;        // 0 = grow (red + blue), 1 = single colour
  uint32_t ledColor = 0xFF00FF;
  uint8_t  ledBright = 120;
  uint8_t  ledStart = 6;         // grow-light day starts at this hour; length comes from the recipe
  uint16_t soilDry = 4095, soilWet = 0;   // calibration: raw ADC in air / in water
  uint16_t rainDry = 4095, rainWet = 0;
} cfg;

// ---------- plant recipes: target ranges per growth stage ----------
// days = how long the stage lasts (0 = until you change it). Light = grow-light hours per day.
struct BStage { const char *name; uint8_t days, soilLo, soilHi, humLo, humHi; int8_t tLo, tHi; uint8_t lightH; };
struct BRecipe { const char *id, *name, *icon, *desc; bool mist; uint8_t n; BStage st[4]; };
// Built-in recipes (read-only). Keep in sync with tools/mock_server.py (RECIPES)
const BRecipe RECIPES[] = {
  {"general", "General", "leaf", "Most houseplants. A safe default.", true, 1,
    {{"Growing", 0, 30, 70, 30, 85, 18, 30, 12}}},
  {"coriander", "Coriander", "sprout", "Seed to harvest in about 6 weeks.", true, 4,
    {{"Germination", 10, 65, 80, 70, 90, 17, 24, 0},
     {"Seedling",    11, 55, 70, 50, 70, 17, 25, 14},
     {"Growing",     19, 45, 65, 40, 65, 17, 26, 13},
     {"Harvest",      0, 45, 65, 40, 65, 17, 24, 11}}},
  {"rainforest", "Rainforest", "trees", "Ferns, calathea, moss. Warm and humid.", true, 1,
    {{"Growing", 0, 60, 80, 70, 90, 21, 30, 11}}},
  {"desert", "Desert", "sun", "Cactus and succulents. Dry soil, no mist.", false, 1,
    {{"Growing", 0, 10, 30, 15, 40, 20, 35, 14}}},
  {"seeds", "Seed starting", "seed", "Any seeds: warm and dark, then bright.", true, 2,
    {{"Germination", 7, 65, 80, 70, 90, 22, 28, 0},
     {"Seedling",    0, 55, 70, 50, 70, 20, 26, 14}}},
  {"microgreens", "Microgreens", "sprout", "Harvest in 10 to 14 days.", true, 3,
    {{"Blackout", 3, 65, 80, 70, 90, 20, 24, 0},
     {"Growing",  7, 55, 75, 50, 70, 18, 24, 16},
     {"Harvest",  0, 55, 75, 50, 70, 18, 24, 16}}},
};
const int N_BUILTIN = sizeof(RECIPES) / sizeof(RECIPES[0]);

// All recipes in RAM: the built-ins, then "custom" (one stage, edited in the app), then
// your own recipes (added from the app or over MCP, saved in /recipes.json on the flash).
#define MAX_STAGES  4
#define MAX_RECIPES 24
enum { RK_BUILTIN, RK_CUSTOM, RK_USER };
struct Stage  { char name[16]; uint8_t days, soilLo, soilHi, humLo, humHi; int8_t tLo, tHi; uint8_t lightH; };
struct Recipe { char id[20], name[24], icon[10], desc[72]; bool mist; uint8_t n, kind; Stage st[MAX_STAGES]; };
Recipe   rcps[MAX_RECIPES];
int      nRcp = 0;
#define  CUSTOM_IDX N_BUILTIN
#define  CUST (rcps[CUSTOM_IDX].st[0])  // the custom recipe's single stage
uint8_t  rcpIdx = 0;                  // index into rcps[]
uint8_t  stageIdx = 0;
uint32_t stageStart = 0, plantedAt = 0;   // unix time, 0 = not known yet (no clock)
char     eventMsg[112] = "";
uint32_t eventAt = 0;

// Targets in force right now (blended over 2 days after a stage change)
struct Target { float soilLo, soilHi, humLo, humHi, tLo, tHi; int lightH; int rampPct; } tgt;

Preferences prefs;

// ---------- readings ----------
float tempC = NAN, hum = NAN;
int   lightPct = 0, soilPct = 0, rainPct = 0;
int   soilRaw = 0, rainRaw = 0;
bool  raining = false;
bool  ledLit = false;   // grow light currently on (LDR reads are skipped while lit)

int readRaw(int pin) {
  uint32_t sum = 0;
  for (int i = 0; i < 8; i++) { sum += analogRead(pin); delay(2); }
  return sum / 8;
}
// LDR, soil and rain modules read LOWER when bright / wet -> invert
int invPct(int raw) { return constrain(100 - (raw * 100 / 4095), 0, 100); }
// Calibrated percent: raw "dry" reading = 0 %, raw "wet" reading = 100 %
int calPct(int raw, int dry, int wet) {
  if (dry == wet) return 0;
  long p = (long)(dry - raw) * 100 / (dry - wet);
  return constrain((int)p, 0, 100);
}

void readAll() {
  float t, h;
  if (dhtRead(t, h)) { tempC = t; hum = h; }   // keep last good value on a failed read
  if (!ledLit) lightPct = invPct(readRaw(PIN_LDR));   // LEDs would fool the LDR
  soilRaw  = readRaw(PIN_SOIL);
  rainRaw  = readRaw(PIN_RAIN);
  soilPct  = calPct(soilRaw, cfg.soilDry, cfg.soilWet);
  rainPct  = calPct(rainRaw, cfg.rainDry, cfg.rainWet);
  raining  = rainPct >= RAIN_WET_PCT;
}

// ---------- recipe helpers ----------
Recipe &curRcp()            { return rcps[rcpIdx < nRcp ? rcpIdx : 0]; }
const char* rcpId()         { return curRcp().id; }
const char* rcpName()       { return curRcp().name; }
bool rcpMist()              { return curRcp().mist; }
int  stageCount()           { return max(1, (int)curRcp().n); }
const Stage &stageAt(int i) { return curRcp().st[constrain(i, 0, stageCount() - 1)]; }
int findRecipe(const char *id) { for (int i = 0; i < nRcp; i++) if (!strcmp(rcps[i].id, id)) return i; return -1; }

// Copy the built-ins and the custom recipe into rcps[] (your own recipes are added by loadUserRecipes())
void initRecipes() {
  nRcp = 0;
  for (int r = 0; r < N_BUILTIN; r++) {
    const BRecipe &B = RECIPES[r];
    Recipe &R = rcps[nRcp++];
    memset(&R, 0, sizeof R);
    strlcpy(R.id, B.id, sizeof R.id); strlcpy(R.name, B.name, sizeof R.name);
    strlcpy(R.icon, B.icon, sizeof R.icon); strlcpy(R.desc, B.desc, sizeof R.desc);
    R.mist = B.mist; R.n = B.n; R.kind = RK_BUILTIN;
    for (int i = 0; i < B.n; i++) {
      const BStage &s = B.st[i]; Stage &t = R.st[i];
      strlcpy(t.name, s.name, sizeof t.name);
      t.days = s.days; t.soilLo = s.soilLo; t.soilHi = s.soilHi; t.humLo = s.humLo; t.humHi = s.humHi;
      t.tLo = s.tLo; t.tHi = s.tHi; t.lightH = s.lightH;
    }
  }
  Recipe &C = rcps[nRcp++];
  memset(&C, 0, sizeof C);
  strlcpy(C.id, "custom", sizeof C.id); strlcpy(C.name, "Custom", sizeof C.name);
  strlcpy(C.icon, "cog", sizeof C.icon); strlcpy(C.desc, "Your own ranges for any plant.", sizeof C.desc);
  C.mist = true; C.n = 1; C.kind = RK_CUSTOM;
  Stage &s = C.st[0];
  strlcpy(s.name, "Custom", sizeof s.name);
  s.days = 0; s.soilLo = 40; s.soilHi = 60; s.humLo = 40; s.humHi = 70; s.tLo = 18; s.tHi = 28; s.lightH = 12;
}
const Stage &curStage()     { return stageAt(stageIdx); }

// Unix time once NTP has synced, else 0
uint32_t nowEpoch() { time_t t = time(nullptr); return t > 1700000000 ? (uint32_t)t : 0; }

int dayNum()      { uint32_t n = nowEpoch(); return (n && plantedAt && n >= plantedAt) ? (n - plantedAt) / 86400 + 1 : 0; }
int stageDayNum() { uint32_t n = nowEpoch(); return (n && stageStart && n >= stageStart) ? (n - stageStart) / 86400 + 1 : 0; }

// Blend soil, air and temperature from the previous stage into the current one over RAMP_SECS
void updateTargets() {
  const Stage &c = curStage();
  const Stage &p = stageAt(stageIdx > 0 ? stageIdx - 1 : 0);
  float k = 1;
  uint32_t n = nowEpoch();
  if (stageIdx > 0 && stageStart && n) k = constrain((int32_t)(n - stageStart) / (float)RAMP_SECS, 0.0f, 1.0f);
  auto L = [&](float a, float b) { return a + (b - a) * k; };
  tgt.soilLo = L(p.soilLo, c.soilLo); tgt.soilHi = L(p.soilHi, c.soilHi);
  tgt.humLo  = L(p.humLo,  c.humLo);  tgt.humHi  = L(p.humHi,  c.humHi);
  tgt.tLo    = L(p.tLo,    c.tLo);    tgt.tHi    = L(p.tHi,    c.tHi);
  tgt.lightH = c.lightH;   // light switches at once: fresh sprouts need light straight away
  tgt.rampPct = lroundf(k * 100);
}

// ---------- plain-language status (ranges come from the recipe) ----------
bool thirsty()            { return soilPct < tgt.soilLo; }
bool tempAlert()          { return !isnan(tempC) && (tempC < tgt.tLo || tempC > tgt.tHi); }   // Cold or Hot
bool humAlert()           { return !isnan(hum) && hum < tgt.humLo; }   // Dry air only: humid air is rarely a problem
const char* soilStatus()  { return soilPct < tgt.soilLo ? "Thirsty" : soilPct <= tgt.soilHi ? "Happy" : "Soaked"; }
const char* tempStatus()  { return isnan(tempC) ? "--" : tempC < tgt.tLo ? "Cold" : tempC <= tgt.tHi ? "Comfy" : "Hot"; }
const char* humStatus()   { return isnan(hum) ? "--" : hum < tgt.humLo ? "Dry air" : hum <= tgt.humHi ? "Comfy" : "Humid"; }
const char* lightStatus() { return lightPct < 15 ? "Dark" : lightPct <= 50 ? "Dim" : "Bright"; }
const char* rainStatus()  { return rainPct < RAIN_WET_PCT ? "Dry" : rainPct < 60 ? "Drizzle" : "Raining"; }

// ---------- plant health (same words on the OLED and in the app) ----------
// 0 = good, 1 = keep an eye on it, 2 = act now
int healthLevel() {
  if (thirsty()) return 2;
  if (tempAlert() || humAlert()) return 1;
  return 0;
}
const char* healthMsg() {
  if (thirsty()) return "Needs water";
  if (!isnan(tempC) && tempC > tgt.tHi) return "Too hot";
  if (!isnan(tempC) && tempC < tgt.tLo) return "Too cold";
  if (humAlert()) return "Air too dry";
  return "Happy plant";
}

// ---------- outputs: mist relay + LED grow strip ----------
Adafruit_NeoPixel strip(LED_COUNT, PIN_LED, NEO_GRB + NEO_KHZ800);
bool mistOn = false, mistEverRan = false, ledDirty = true;
bool mistBurst = false, mistStopReq = false;
volatile bool stateDirty = false;
uint32_t mistStart = 0, mistEnd = 0, lastLightSample = 0;
// Why the mist is running: 0 none, 1 cooling pulse, 2 humidity burst, 3 manual on, 4 "mist now"
enum { MW_NONE, MW_COOL, MW_HUM, MW_MANUAL, MW_BURST };
const char *MIST_WHY[] = { "", "cool", "humidity", "manual", "burst" };
uint8_t  mistWhy = MW_NONE;
uint32_t mistLenMs = 0;       // length of the current run
uint32_t mistTodayMs = 0;     // mist time used today (all reasons)
int      mistYday = -1;       // day-of-year mistTodayMs belongs to
bool     coolActive = false;  // too hot: keep pulsing until it cools down
// Smart cooling: if 10 minutes of pulses don't bring the temperature down by 0.5 C, mist can't
// cool this room (air already humid / room warmer than the target), so cooling pauses for an hour.
#define COOL_TRY_MS    (10UL * 60 * 1000)
#define COOL_PAUSE_MS  (60UL * 60 * 1000)
#define COOL_MIN_DROP  0.5f
uint32_t coolTryStart = 0, coolPauseStart = 0;
float    coolTryTemp = NAN;
bool     coolPausedFlag = false;
bool     coolPaused() { return coolPausedFlag && millis() - coolPauseStart < COOL_PAUSE_MS; }
long     coolPausedMin() { return coolPaused() ? (long)((COOL_PAUSE_MS - (millis() - coolPauseStart)) / 60000) + 1 : 0; }
uint32_t mistSavedAt = 0;      // the day's mist total is saved to flash at most once a minute
bool     mistUsedDirty = false;

void loadCfg() {
  mistTodayMs    = prefs.getUInt("mUsed", 0);    // today's mist so far, kept through restarts
  mistYday       = prefs.getInt("mDayK", -1);
  cfg.mistMode   = prefs.getUChar("mMode", cfg.mistMode);
  cfg.mistOnSec  = prefs.getUShort("mOn", cfg.mistOnSec);
  cfg.mistGapSec = prefs.getUShort("mGapS", cfg.mistGapSec);
  cfg.coolOnSec  = prefs.getUChar("cOn", cfg.coolOnSec);
  cfg.coolGapSec = prefs.getUShort("cGap", cfg.coolGapSec);
  cfg.mistDayMin = prefs.getUChar("mDay", cfg.mistDayMin);
  cfg.nightPause = prefs.getBool("nPause", cfg.nightPause);
  cfg.nightFrom  = prefs.getUChar("nFrom", cfg.nightFrom);
  cfg.nightTo    = prefs.getUChar("nTo", cfg.nightTo);
  cfg.relayInv   = prefs.getBool("rInv", cfg.relayInv);
  cfg.ledMode    = prefs.getUChar("lMode", cfg.ledMode);
  cfg.ledLight   = prefs.getUChar("lLight", cfg.ledLight);
  cfg.ledEffect  = prefs.getUChar("lEff", cfg.ledEffect);
  cfg.ledColor   = prefs.getUInt("lCol", cfg.ledColor);
  cfg.ledBright  = prefs.getUChar("lBri", cfg.ledBright);
  cfg.ledStart   = prefs.getUChar("lStart", cfg.ledStart);
  cfg.soilDry    = prefs.getUShort("sDry", cfg.soilDry);
  cfg.soilWet    = prefs.getUShort("sWet", cfg.soilWet);
  cfg.rainDry    = prefs.getUShort("rDry", cfg.rainDry);
  cfg.rainWet    = prefs.getUShort("rWet", cfg.rainWet);
  if (cfg.mistMode > 2) cfg.mistMode = M_AUTO;
  if (cfg.ledMode > 2)  cfg.ledMode = M_AUTO;
}

void saveCfg() {
  prefs.putUChar("mMode", cfg.mistMode);   prefs.putUShort("mOn", cfg.mistOnSec);
  prefs.putUShort("mGapS", cfg.mistGapSec); prefs.putUChar("cOn", cfg.coolOnSec);
  prefs.putUShort("cGap", cfg.coolGapSec); prefs.putUChar("mDay", cfg.mistDayMin);
  prefs.putBool("nPause", cfg.nightPause); prefs.putUChar("nFrom", cfg.nightFrom);
  prefs.putUChar("nTo", cfg.nightTo);      prefs.putBool("rInv", cfg.relayInv);
  prefs.putUChar("lMode", cfg.ledMode);    prefs.putUChar("lLight", cfg.ledLight);
  prefs.putUChar("lEff", cfg.ledEffect);   prefs.putUInt("lCol", cfg.ledColor);
  prefs.putUChar("lBri", cfg.ledBright);   prefs.putUChar("lStart", cfg.ledStart);
  prefs.putUShort("sDry", cfg.soilDry);    prefs.putUShort("sWet", cfg.soilWet);
  prefs.putUShort("rDry", cfg.rainDry);    prefs.putUShort("rWet", cfg.rainWet);
}

// ---------- recipe state (saved in flash) ----------
// ---------- your own recipes: /recipes.json on the flash (LittleFS) ----------
bool fsOk = false;
const char *ICONS[] = { "leaf", "sprout", "trees", "sun", "seed", "cog" };

void recipeToJson(const Recipe &R, JsonObject o) {
  o["id"] = R.id; o["name"] = R.name; o["icon"] = R.icon; o["desc"] = R.desc; o["mist"] = R.mist;
  o["kind"] = R.kind == RK_BUILTIN ? "builtin" : R.kind == RK_CUSTOM ? "custom" : "user";
  JsonArray sa = o["stages"].to<JsonArray>();
  for (int i = 0; i < R.n; i++) {
    const Stage &s = R.st[i];
    JsonObject t = sa.add<JsonObject>();
    t["name"] = s.name; t["days"] = s.days;
    JsonArray a = t["soil"].to<JsonArray>(); a.add(s.soilLo); a.add(s.soilHi);
    a = t["hum"].to<JsonArray>();  a.add(s.humLo); a.add(s.humHi);
    a = t["temp"].to<JsonArray>(); a.add(s.tLo);   a.add(s.tHi);
    t["light"] = s.lightH;
  }
}

// Check a recipe sent by the app or an AI assistant. Returns "" when it's fine, else what's wrong.
String recipeFromJson(JsonVariantConst v, Recipe &R) {
  memset(&R, 0, sizeof R);
  if (!v.is<JsonObjectConst>()) return "recipe must be a JSON object";
  const char *id = v["id"] | "";
  size_t L = strlen(id);
  if (L < 2 || L > 19) return "id must be 2 to 19 characters";
  for (size_t i = 0; i < L; i++)
    if (!(islower(id[i]) || isdigit(id[i]) || id[i] == '-' || id[i] == '_')) return "id may only use a-z, 0-9, - and _";
  for (int i = 0; i < N_BUILTIN; i++) if (!strcmp(id, RECIPES[i].id)) return String("'") + id + "' is a built-in recipe; pick another id";
  if (!strcmp(id, "custom")) return "'custom' is reserved; pick another id";
  const char *name = v["name"] | "";
  if (!*name || strlen(name) >= sizeof R.name) return "name must be 1 to 23 bytes";
  const char *desc = v["desc"] | "";
  if (strlen(desc) >= sizeof R.desc) return "desc must be at most 71 bytes";
  const char *icon = v["icon"] | "leaf";
  bool okIcon = false;
  for (const char *k : ICONS) if (!strcmp(icon, k)) okIcon = true;
  strlcpy(R.id, id, sizeof R.id); strlcpy(R.name, name, sizeof R.name);
  strlcpy(R.desc, desc, sizeof R.desc); strlcpy(R.icon, okIcon ? icon : "leaf", sizeof R.icon);
  R.mist = v["mist"] | true;
  R.kind = RK_USER;
  JsonArrayConst sa = v["stages"];
  if (sa.isNull() || sa.size() < 1 || sa.size() > MAX_STAGES) return "stages must be a list of 1 to 4 stages";
  R.n = sa.size();
  int i = 0;
  for (JsonVariantConst s : sa) {
    Stage &t = R.st[i];
    String where = String("stage ") + (i + 1) + ": ";
    const char *sn = s["name"] | "";
    if (!*sn || strlen(sn) >= sizeof t.name) return where + "name must be 1 to 15 bytes";
    strlcpy(t.name, sn, sizeof t.name);
    int days = s["days"] | 0;
    if (days < 0 || days > 120) return where + "days must be 0 to 120 (0 = until changed by hand)";
    t.days = days;
    auto pair = [&](const char *key, int lo, int hi, int &a, int &b) -> String {
      JsonArrayConst p = s[key];
      if (p.isNull() || p.size() != 2) return where + key + " must be [low, high]";
      a = lroundf(p[0].as<float>()); b = lroundf(p[1].as<float>());
      if (a < lo || b > hi || a > b) return where + key + " must be within " + lo + "-" + hi + " with low <= high";
      return "";
    };
    int a, b; String e;
    if ((e = pair("soil", 0, 100, a, b)).length()) return e;  t.soilLo = a; t.soilHi = b;
    if ((e = pair("hum", 0, 100, a, b)).length()) return e;   t.humLo = a;  t.humHi = b;
    if ((e = pair("temp", 0, 50, a, b)).length()) return e;   t.tLo = a;    t.tHi = b;
    int light = s["light"] | -1;
    if (light < 0 || light > 24) return where + "light must be 0 to 24 hours";
    t.lightH = light;
    i++;
  }
  return "";
}

void saveUserRecipes() {
  if (!fsOk) return;
  JsonDocument d;
  JsonArray a = d.to<JsonArray>();
  for (int i = 0; i < nRcp; i++) if (rcps[i].kind == RK_USER) recipeToJson(rcps[i], a.add<JsonObject>());
  File f = LittleFS.open("/recipes.json", "w");
  if (!f) { Serial.println("recipes.json: can't write"); return; }
  serializeJson(d, f);
  f.close();
}

void loadUserRecipes() {
  if (!fsOk) return;
  File f = LittleFS.open("/recipes.json", "r");
  if (!f) return;
  JsonDocument d;
  DeserializationError err = deserializeJson(d, f);
  f.close();
  if (err) { Serial.printf("recipes.json: %s\n", err.c_str()); return; }
  for (JsonVariantConst v : d.as<JsonArrayConst>()) {
    if (nRcp >= MAX_RECIPES) break;
    Recipe r;
    String e = recipeFromJson(v, r);
    if (e.length()) Serial.printf("recipes.json: skipped one (%s)\n", e.c_str());
    else rcps[nRcp++] = r;
  }
  Serial.printf("Recipes: %d built-in, %d yours\n", N_BUILTIN, nRcp - N_BUILTIN - 1);
}

void publishAllDiscovery();
extern PubSubClient mqtt;
void stageChanged();

// Add or replace one of your recipes. Returns "" or an error.
String upsertUserRecipe(const Recipe &r) {
  int idx = findRecipe(r.id);
  if (idx >= 0 && rcps[idx].kind != RK_USER) return "that id belongs to a built-in recipe";
  if (idx < 0) {
    if (nRcp >= MAX_RECIPES) return "recipe library is full (" + String(MAX_RECIPES - N_BUILTIN - 1) + " of your own); delete one first";
    idx = nRcp++;
  }
  rcps[idx] = r;
  saveUserRecipes();
  if (idx == rcpIdx) { stageIdx = min((int)stageIdx, stageCount() - 1); stageChanged(); }
  if (mqtt.connected()) publishAllDiscovery();   // refresh the recipe list in Home Assistant
  return "";
}

String deleteUserRecipe(const char *id) {
  int idx = findRecipe(id);
  if (idx < 0) return String("no recipe with id '") + id + "'";
  if (rcps[idx].kind != RK_USER) return "built-in recipes can't be deleted";
  if (idx == rcpIdx) return "this recipe is in use; choose another recipe first";
  for (int i = idx; i < nRcp - 1; i++) rcps[i] = rcps[i + 1];
  nRcp--;
  if (rcpIdx > idx) rcpIdx--;
  saveUserRecipes();
  if (mqtt.connected()) publishAllDiscovery();
  return "";
}

void saveRecipe() {
  prefs.putString("rcpId", rcpId()); prefs.putUChar("stg", stageIdx);
  prefs.putUInt("stgT", stageStart); prefs.putUInt("plT", plantedAt);
  prefs.putUChar("cSL", CUST.soilLo); prefs.putUChar("cSH", CUST.soilHi);
  prefs.putUChar("cHL", CUST.humLo);  prefs.putUChar("cHH", CUST.humHi);
  prefs.putChar("cTL", CUST.tLo);     prefs.putChar("cTH", CUST.tHi);
  prefs.putUChar("cLH", CUST.lightH);
}

void loadRecipe() {
  initRecipes();
  loadUserRecipes();
  int idx = findRecipe(prefs.getString("rcpId", "").c_str());
  if (idx < 0) idx = prefs.getUChar("rcp", 0);   // saved by v2.2 / v2.3 (an index; built-in or custom)
  rcpIdx = (idx >= 0 && idx < nRcp) ? idx : 0;
  CUST.soilLo = prefs.getUChar("cSL", CUST.soilLo); CUST.soilHi = prefs.getUChar("cSH", CUST.soilHi);
  CUST.humLo  = prefs.getUChar("cHL", CUST.humLo);  CUST.humHi  = prefs.getUChar("cHH", CUST.humHi);
  CUST.tLo    = prefs.getChar("cTL", CUST.tLo);     CUST.tHi    = prefs.getChar("cTH", CUST.tHi);
  CUST.lightH = prefs.getUChar("cLH", CUST.lightH);
  stageIdx   = min((int)prefs.getUChar("stg", 0), stageCount() - 1);
  stageStart = prefs.getUInt("stgT", 0);
  plantedAt  = prefs.getUInt("plT", 0);
  strlcpy(eventMsg, prefs.getString("evM", "").c_str(), sizeof eventMsg);
  eventAt = prefs.getUInt("evT", 0);
  updateTargets();
}

void setEvent(const char *msg) {
  strlcpy(eventMsg, msg, sizeof eventMsg);
  eventAt = nowEpoch();
  prefs.putString("evM", eventMsg); prefs.putUInt("evT", eventAt);
  Serial.printf("Event: %s\n", eventMsg);
}

void stageChanged() {
  saveRecipe();
  updateTargets();
  ledDirty = true; stateDirty = true;
}

// Move to stage i (start = when it began). why: "auto" or "manual".
void setStage(int i, uint32_t start) {
  stageIdx = constrain(i, 0, stageCount() - 1);
  stageStart = start;
  const Stage &s = curStage();
  char b[80];
  if (s.lightH) snprintf(b, sizeof b, "%s moved to %s: grow light now %u h", rcpName(), s.name, s.lightH);
  else          snprintf(b, sizeof b, "%s moved to %s: grow light off", rcpName(), s.name);
  setEvent(b);
  stageChanged();
}

// Start a recipe from day 1 (also used by "Planted today").
// A recipe only works if it may drive the outputs, so mist and light go back to automatic.
void plantNow(int idx) {
  rcpIdx = constrain(idx, 0, nRcp - 1);
  stageIdx = 0;
  cfg.mistMode = M_AUTO; cfg.ledMode = M_AUTO; mistBurst = false;
  saveCfg();
  plantedAt = stageStart = nowEpoch();   // 0 until the clock syncs; filled in by recipeTick()
  const Stage &s = curStage();
  char b[80];
  if (s.days) snprintf(b, sizeof b, "%s started: %s for about %u days", rcpName(), s.name, s.days);
  else        snprintf(b, sizeof b, "%s started", rcpName());
  setEvent(b);
  stageChanged();
}

// Once a minute: fill in the start date when the clock arrives, move to the next stage when it's due
void recipeTick() {
  uint32_t n = nowEpoch();
  if (n && !plantedAt) { plantedAt = stageStart = n; if (!eventAt) eventAt = n; saveRecipe(); }
  if (n && stageStart && stageIdx + 1 < stageCount()) {
    const Stage &c = curStage();
    uint32_t due = stageStart + c.days * 86400UL;
    if (c.days && n >= due) setStage(stageIdx + 1, due);
  }
  updateTargets();
}

// The relay board is "low level trigger": IN pulled LOW = relay on.
// Its input transistor sits on 5V, so a 3.3V HIGH may not release it.
// For "off" the pin is left floating and the board's own pull-up turns it off.
// relayInv = relay driven through an NPN transistor / active-high board.
void relayWrite(bool on) {
  if (cfg.relayInv) { pinMode(PIN_MIST, OUTPUT); digitalWrite(PIN_MIST, on ? HIGH : LOW); }
  else if (on)      { digitalWrite(PIN_MIST, LOW); pinMode(PIN_MIST, OUTPUT); }
  else              { pinMode(PIN_MIST, INPUT); }
}

void ledShow(bool on) {
  strip.setBrightness(cfg.ledBright);
  for (int i = 0; i < LED_COUNT; i++) {
    uint32_t c = 0;
    if (on) c = cfg.ledEffect == 0 ? (i % 2 ? strip.Color(0, 0, 255) : strip.Color(255, 0, 0))
                                   : cfg.ledColor;
    strip.setPixelColor(i, c);
  }
  strip.show();
}

bool inHours(int h, int from, int to) { return from <= to ? (h >= from && h < to) : (h >= from || h < to); }

// Grow light may run for the recipe's light hours, starting at cfg.ledStart
bool inLedHours() {
  if (tgt.lightH <= 0) return false;
  if (tgt.lightH >= 24) return true;
  struct tm ti;
  if (!getLocalTime(&ti, 0)) return true;   // no clock yet -> don't block
  return inHours(ti.tm_hour, cfg.ledStart, (cfg.ledStart + tgt.lightH) % 24);
}

bool isNight() {
  if (!cfg.nightPause || cfg.nightFrom == cfg.nightTo) return false;
  struct tm ti;
  if (!getLocalTime(&ti, 0)) return false;
  return inHours(ti.tm_hour, cfg.nightFrom, cfg.nightTo);
}

uint32_t mistUsedMs() { return mistTodayMs + (mistOn ? millis() - mistStart : 0); }

// Why automatic mist can't start right now ("" = it can)
const char *mistBlock() {
  if (cfg.mistMode == M_OFF) return "off";
  if (!rcpMist()) return "recipe";
  if (isNight()) return "night";
  if (cfg.mistDayMin && mistUsedMs() >= cfg.mistDayMin * 60000UL) return "limit";
  return "";
}

bool humFull() { return !isnan(hum) && hum >= tgt.humHi; }

// The recipe can only do its job when the outputs are on automatic.
// (A recipe that never mists doesn't need the mist rule.)
bool mistManual() { return cfg.mistMode != M_AUTO && rcpMist(); }
bool ledManual()  { return cfg.ledMode != M_AUTO; }
bool anyManual()  { return mistManual() || ledManual(); }
const char *manualStr() {
  return mistManual() && ledManual() ? "mist,light" : mistManual() ? "mist" : ledManual() ? "light" : "";
}

bool mistResting() {   // rest after a humidity burst
  return mistEverRan && !mistOn && millis() - mistEnd < (uint32_t)cfg.mistGapSec * 1000UL;
}
long coolWaitS() {     // seconds until the next cooling pulse may start
  if (!mistEverRan || mistOn) return 0;
  long w = (long)cfg.coolGapSec - (long)((millis() - mistEnd) / 1000);
  return w > 0 ? w : 0;
}

void automationTick() {
  uint32_t now = millis();

  // --- daily mist budget resets at midnight; saved so a restart doesn't reset it ---
  struct tm ti;
  if (getLocalTime(&ti, 0)) {
    int key = ti.tm_year * 400 + ti.tm_yday;
    if (key != mistYday) { mistYday = key; mistTodayMs = 0; mistUsedDirty = true; mistSavedAt = 0; }
  }
  if (mistUsedDirty && (!mistSavedAt || now - mistSavedAt >= 60000)) {
    prefs.putUInt("mUsed", mistTodayMs); prefs.putInt("mDayK", mistYday);
    mistUsedDirty = false; mistSavedAt = now ? now : 1;
  }

  // --- too hot: cool with short pulses until 0.5 C under the recipe's max ---
  if (!isnan(tempC)) {
    if (tempC > tgt.tHi) coolActive = true;
    else if (tempC <= tgt.tHi - 0.5f) coolActive = false;
  }

  // --- smart cooling: judge every 10 minutes of cooling; pause for an hour if it isn't working ---
  if (coolPausedFlag && !coolPaused()) { coolPausedFlag = false; coolTryStart = 0; stateDirty = true; }
  if (!coolActive || cfg.mistMode != M_AUTO || *mistBlock() || coolPausedFlag || isnan(tempC)) {
    coolTryStart = 0;                                   // not trying to cool right now
  } else if (!coolTryStart) {
    coolTryStart = now ? now : 1; coolTryTemp = tempC;
  } else if (now - coolTryStart >= COOL_TRY_MS) {
    if (tempC > coolTryTemp - COOL_MIN_DROP) {          // 10 minutes and not even 0.5 C cooler
      coolPausedFlag = true; coolPauseStart = now; coolTryStart = 0; stateDirty = true;
      char b[100];
      snprintf(b, sizeof b, "Mist can't cool this room (%.1f C, %.0f%% humidity). Cooling paused 1 h: try a fan or a cooler spot",
               tempC, isnan(hum) ? 0.0f : hum);
      setEvent(b);
    } else { coolTryStart = now; coolTryTemp = tempC; }   // it's working: keep going
  }

  // --- mist: short runs with a rest in between, never runs dry forever ---
  bool want = false;
  uint8_t why = mistWhy;
  uint32_t len = mistLenMs;
  if (mistStopReq) {                       // "Stop mist" from the app
    mistStopReq = false; mistBurst = false;
    if (cfg.mistMode == M_ON) { cfg.mistMode = M_AUTO; saveCfg(); }
  } else if (mistBurst) {                  // "Mist now": one burst, whatever the mode
    if (!mistOn) { why = MW_BURST; len = (uint32_t)cfg.mistOnSec * 1000UL; }
    want = !mistOn || now - mistStart < mistLenMs;
    if (!want) mistBurst = false;
  } else if (cfg.mistMode == M_ON) {
    want = true; why = MW_MANUAL; len = MIST_MANUAL_MAX_MS;
    if (mistOn && now - mistStart >= MIST_MANUAL_MAX_MS) {
      want = false; cfg.mistMode = M_AUTO; saveCfg();   // the recipe takes over again
      Serial.println("Mist: manual ON reached 10 min safety limit -> AUTO");
    }
  } else if (cfg.mistMode == M_AUTO) {
    if (mistOn) {
      want = now - mistStart < mistLenMs;
      if (mistWhy == MW_HUM && humFull()) want = false;   // humidity reached the recipe's max
      if (mistWhy == MW_MANUAL) want = false;              // switched from On back to Auto
      if ((mistWhy == MW_COOL || mistWhy == MW_HUM) && *mistBlock()) want = false;   // night, limit or no-mist recipe: stop now
    } else if (!*mistBlock()) {
      if (coolActive && !coolPaused() && !humFull() && coolWaitS() == 0) {
        want = true; why = MW_COOL; len = (uint32_t)cfg.coolOnSec * 1000UL;
      } else if (!isnan(hum) && hum < tgt.humLo && !mistResting()) {
        want = true; why = MW_HUM; len = (uint32_t)cfg.mistOnSec * 1000UL;
      }
    }
  }
  if (want != mistOn) {
    mistOn = want;
    if (want) { mistStart = now; mistEverRan = true; mistWhy = why; mistLenMs = len; }
    else      { mistEnd = now; mistTodayMs += now - mistStart; mistWhy = MW_NONE; mistUsedDirty = true; }
    relayWrite(want);
    stateDirty = true;
    Serial.printf("Mist %s (%s)\n", want ? "ON" : "OFF", want ? MIST_WHY[why] : MODE_NAMES[cfg.mistMode]);
  }

  // --- grow light: on below the light threshold, 10% hysteresis to stop flicker ---
  bool lw = false;
  if (cfg.ledMode == M_ON) lw = true;
  else if (cfg.ledMode == M_AUTO) lw = inLedHours() && lightPct < cfg.ledLight + (ledLit ? 10 : 0);
  if (lw != ledLit || ledDirty) {
    if (lw != ledLit) { stateDirty = true; Serial.printf("Grow light %s\n", lw ? "ON" : "OFF"); }
    ledLit = lw; ledDirty = false;
    ledShow(lw);
    lastLightSample = now;
  }
  // While lit, the strip shines on the LDR: blank it for a moment once a minute to read real daylight.
  if (ledLit && now - lastLightSample >= 60000) {
    lastLightSample = now;
    ledShow(false); delay(60);
    lightPct = invPct(readRaw(PIN_LDR));
    ledShow(true);
  }
}

// Apply one setting from the web app or MQTT. Returns true if it was valid.
bool setKV(String k, String v) {
  v.trim(); v.toLowerCase();
  auto mode = [&](uint8_t &m) -> bool {
    if (v == "auto") m = M_AUTO; else if (v == "on") m = M_ON; else if (v == "off") m = M_OFF; else return false;
    return true;
  };
  auto rng = [&](uint8_t &lo, uint8_t &hi, bool isLo, int a, int b) {
    int x = constrain(v.toInt(), a, b);
    if (isLo) lo = x; else hi = x;
    if (lo > hi) { uint8_t t = lo; lo = hi; hi = t; }
  };
  if      (k == "mist") {
    if (!mode(cfg.mistMode)) return false;
    if (cfg.mistMode == M_ON && mistOn) { mistStart = millis(); mistWhy = MW_MANUAL; mistLenMs = MIST_MANUAL_MAX_MS; }
  }
  else if (k == "mist_burst") {
    mistBurst = true;
    if (mistOn) { mistStart = millis(); mistWhy = MW_BURST; mistLenMs = (uint32_t)cfg.mistOnSec * 1000UL; }
  }
  else if (k == "mist_stop")  mistStopReq = true;
  // --- recipes ---
  else if (k == "recipe") {
    int idx = findRecipe(v.c_str());
    if (idx < 0) return false;
    plantNow(idx);
  }
  else if (k == "planted")    plantNow(rcpIdx);
  else if (k == "stage_next") { if (stageIdx + 1 >= stageCount()) return false; setStage(stageIdx + 1, nowEpoch()); }
  else if (k == "stage_prev") { if (stageIdx == 0) return false; setStage(stageIdx - 1, nowEpoch()); }
  else if (k == "c_soil_lo")  { rng(CUST.soilLo, CUST.soilHi, true, 0, 100);  stageChanged(); }
  else if (k == "c_soil_hi")  { rng(CUST.soilLo, CUST.soilHi, false, 0, 100); stageChanged(); }
  else if (k == "c_hum_lo")   { rng(CUST.humLo, CUST.humHi, true, 0, 100);    stageChanged(); }
  else if (k == "c_hum_hi")   { rng(CUST.humLo, CUST.humHi, false, 0, 100);   stageChanged(); }
  else if (k == "c_temp_lo" || k == "c_temp_hi") {
    int x = constrain(v.toInt(), 0, 50);
    if (k == "c_temp_lo") CUST.tLo = x; else CUST.tHi = x;
    if (CUST.tLo > CUST.tHi) { int8_t t = CUST.tLo; CUST.tLo = CUST.tHi; CUST.tHi = t; }
    stageChanged();
  }
  else if (k == "c_light")    { CUST.lightH = constrain(v.toInt(), 0, 24); stageChanged(); }
  else if (k == "mqtt_host") {
    if (v.length() < 7 || v.length() > 39) return false;
    strlcpy(mqttHost, v.c_str(), sizeof mqttHost);
    prefs.putString("mqtt", mqttHost);
    mqtt.disconnect();
    mqtt.setServer(mqttHost, 1883);
  }
  else if (k == "cal") {                   // capture the probe's raw reading right now
    if      (v == "soil_dry")   cfg.soilDry = readRaw(PIN_SOIL);
    else if (v == "soil_wet")   cfg.soilWet = readRaw(PIN_SOIL);
    else if (v == "rain_dry")   cfg.rainDry = readRaw(PIN_RAIN);
    else if (v == "rain_wet")   cfg.rainWet = readRaw(PIN_RAIN);
    else if (v == "soil_reset") { cfg.soilDry = 4095; cfg.soilWet = 0; }
    else if (v == "rain_reset") { cfg.rainDry = 4095; cfg.rainWet = 0; }
    else return false;
    readAll();
  }
  else if (k == "mist_on_s")  cfg.mistOnSec  = constrain(v.toInt(), 3, 600);
  else if (k == "mist_gap_s") cfg.mistGapSec = constrain(v.toInt(), 10, 3600);
  else if (k == "mist_gap_m") cfg.mistGapSec = constrain(v.toInt(), 1, 60) * 60;   // older apps / MQTT
  else if (k == "cool_on_s")  cfg.coolOnSec  = constrain(v.toInt(), 2, 60);
  else if (k == "cool_gap_s") cfg.coolGapSec = constrain(v.toInt(), 20, 900);
  else if (k == "mist_day_m") cfg.mistDayMin = constrain(v.toInt(), 0, 240);
  else if (k == "night")      cfg.nightPause = (v == "1" || v == "true" || v == "on");
  else if (k == "night_from") cfg.nightFrom  = constrain(v.toInt(), 0, 23);
  else if (k == "night_to")   cfg.nightTo    = constrain(v.toInt(), 0, 23);
  else if (k == "relay_inv")  cfg.relayInv   = (v == "1" || v == "true" || v == "on");
  else if (k == "led")        return mode(cfg.ledMode);
  else if (k == "led_light")  cfg.ledLight   = constrain(v.toInt(), 0, 100);
  else if (k == "led_effect") cfg.ledEffect  = (v == "solid") ? 1 : 0;
  else if (k == "led_bright") cfg.ledBright  = constrain(v.toInt(), 0, 255);
  else if (k == "led_start")  cfg.ledStart   = constrain(v.toInt(), 0, 23);
  else if (k == "led_color") {
    if (v.startsWith("#")) v.remove(0, 1);
    if (v.length() != 6) return false;
    cfg.ledColor = strtoul(v.c_str(), nullptr, 16);
  }
  else return false;
  return true;
}

void applyCfgChange() {
  saveCfg();
  relayWrite(mistOn);   // relay polarity may have changed
  ledDirty = true;
  stateDirty = true;
  automationTick();
}

size_t cfgJson(char *b, size_t n) {
  return snprintf(b, n,
    "{\"mist\":\"%s\",\"mist_on_s\":%u,\"mist_gap_s\":%u,\"cool_on_s\":%u,\"cool_gap_s\":%u,"
    "\"mist_day_m\":%u,\"night\":%s,\"night_from\":%u,\"night_to\":%u,\"relay_inv\":%s,"
    "\"led\":\"%s\",\"led_light\":%u,\"led_effect\":\"%s\",\"led_color\":\"#%06lx\",\"led_bright\":%u,"
    "\"led_start\":%u,\"soil_dry\":%u,\"soil_wet\":%u,"
    "\"rain_dry\":%u,\"rain_wet\":%u,\"mqtt_host\":\"%s\"}",
    MODE_NAMES[cfg.mistMode], (unsigned)cfg.mistOnSec, (unsigned)cfg.mistGapSec,
    (unsigned)cfg.coolOnSec, (unsigned)cfg.coolGapSec, (unsigned)cfg.mistDayMin,
    cfg.nightPause ? "true" : "false", (unsigned)cfg.nightFrom, (unsigned)cfg.nightTo,
    cfg.relayInv ? "true" : "false",
    MODE_NAMES[cfg.ledMode], (unsigned)cfg.ledLight, cfg.ledEffect ? "solid" : "grow",
    (unsigned long)cfg.ledColor, (unsigned)cfg.ledBright, (unsigned)cfg.ledStart,
    (unsigned)cfg.soilDry, (unsigned)cfg.soilWet,
    (unsigned)cfg.rainDry, (unsigned)cfg.rainWet, mqttHost);
}

// All recipes for the app's Plant tab (the custom one carries its current values)
String recipesJson() {
  JsonDocument d;
  JsonArray a = d.to<JsonArray>();
  for (int r = 0; r < nRcp; r++) recipeToJson(rcps[r], a.add<JsonObject>());
  String s;
  serializeJson(d, s);
  return s;
}

// ---------- 24 h history: one sample every 5 min, kept in RAM ----------
#define HIST_N        288
#define HIST_EVERY_MS (5UL * 60 * 1000)
struct Sample { int16_t t10; uint8_t h, l, s, r, flags; };   // flags: 1 mist ran, 2 light on, 4 temp ok, 8 hum ok
Sample hist[HIST_N];
int histCount = 0, histHead = 0;      // head = next slot to write
uint32_t lastHist = 0;
uint8_t  histFlags = 0;               // activity seen during the current 5 min
void insights();

void histTick() {
  uint32_t now = millis();
  if (mistOn) histFlags |= 1;
  if (ledLit) histFlags |= 2;
  bool first = histCount == 0 && now > 15000;          // first point shortly after boot
  if (!first && now - lastHist < HIST_EVERY_MS) return;
  if (!first && histCount == 0) return;
  lastHist = now;
  Sample &s = hist[histHead];
  s.t10 = isnan(tempC) ? 0 : (int16_t)lroundf(tempC * 10);
  s.h = isnan(hum) ? 0 : (uint8_t)lroundf(hum);
  s.l = lightPct; s.s = soilPct; s.r = rainPct;
  s.flags = histFlags | (isnan(tempC) ? 0 : 4) | (isnan(hum) ? 0 : 8);
  histFlags = 0;
  histHead = (histHead + 1) % HIST_N;
  if (histCount < HIST_N) histCount++;
  insights();
}

// i = 0 is the oldest saved sample
const Sample &histAt(int i) { return hist[(histHead - histCount + i + 2 * HIST_N) % HIST_N]; }

// ---------- insights: in-range score and water forecast ----------
int score = -1;        // % of the last 24 h with soil, air and temperature inside the recipe's ranges
int waterInH = -1;     // hours until the soil reaches the recipe's minimum; -1 = learning, -2 = not soon

void insights() {
  // score
  int ok = 0, n = histCount;
  for (int i = 0; i < n; i++) {
    const Sample &s = histAt(i);
    bool good = s.s >= tgt.soilLo - 0.5f && s.s <= tgt.soilHi + 0.5f;
    if (s.flags & 4) good = good && s.t10 >= tgt.tLo * 10 && s.t10 <= tgt.tHi * 10;
    if (s.flags & 8) good = good && s.h >= tgt.humLo - 0.5f && s.h <= tgt.humHi + 0.5f;
    if (good) ok++;
  }
  score = n >= 3 ? ok * 100 / n : -1;

  // water forecast: how fast the soil dried over the last 6 h (since the last watering)
  if (thirsty()) { waterInH = 0; return; }
  int m = min(histCount, 72), from = histCount - m;
  for (int i = histCount - m + 1; i < histCount; i++)
    if ((int)histAt(i).s - (int)histAt(i - 1).s >= 5) from = i;   // watered here
  int k = histCount - from;
  if (k < 12) { waterInH = -1; return; }                            // need an hour of data
  float sx = 0, sy = 0, sxx = 0, sxy = 0;
  for (int j = 0; j < k; j++) { float y = histAt(from + j).s; sx += j; sy += y; sxx += j * j; sxy += j * y; }
  float slope = (k * sxy - sx * sy) / (k * sxx - sx * sx);           // % per sample
  float perH = slope * 3600000.0f / HIST_EVERY_MS;
  if (perH > -0.1f) { waterInH = -2; return; }                      // not drying out
  float h = (soilPct - tgt.soilLo) / -perH;
  waterInH = h > 168 ? -2 : max(1, (int)lroundf(h));
}

// ---------- JSON ----------
size_t buildJson(char *b, size_t n) {
  char t[12], h[8];
  if (isnan(tempC)) strcpy(t, "null"); else snprintf(t, sizeof t, "%.1f", tempC);
  if (isnan(hum))   strcpy(h, "null"); else snprintf(h, sizeof h, "%.0f", hum);
  bool on = WiFi.isConnected();
  uint32_t ms = millis(), ep = nowEpoch();
  long left = mistOn ? max(0L, (long)(mistLenMs / 1000) - (long)((ms - mistStart) / 1000)) : 0;
  long rest = mistResting() ? (long)cfg.mistGapSec - (long)((ms - mistEnd) / 1000) : 0;
  long last = !mistEverRan ? -1 : mistOn ? 0 : (long)((ms - mistEnd) / 1000);
  const Stage &st = curStage();
  long evAge = (eventMsg[0] && eventAt && ep >= eventAt) ? (long)(ep - eventAt) : -1;
  int sd = stageDayNum();
  return snprintf(b, n,
    "{\"device\":\"SoundMind Plant Station\",\"version\":\"" FW_VERSION "\",\"id\":\"%s\","
    "\"temp_c\":%s,\"temp_status\":\"%s\",\"humidity\":%s,\"humidity_status\":\"%s\","
    "\"light\":%d,\"light_status\":\"%s\","
    "\"soil_moisture\":%d,\"soil_status\":\"%s\",\"soil_raw\":%d,"
    "\"rain\":%s,\"rain_pct\":%d,\"rain_status\":\"%s\",\"rain_raw\":%d,"
    "\"mist\":%s,\"mist_mode\":\"%s\",\"led\":%s,\"led_mode\":\"%s\","
    "\"health\":\"%s\",\"health_level\":%d,\"mist_left_s\":%ld,\"mist_rest_s\":%ld,\"mist_last_s\":%ld,"
    "\"mist_why\":\"%s\",\"mist_block\":\"%s\",\"mist_today_s\":%lu,\"cooling\":%s,\"cool_wait_s\":%ld,"
    "\"recipe\":\"%s\",\"recipe_name\":\"%s\",\"stage\":\"%s\",\"stage_idx\":%d,\"stage_count\":%d,"
    "\"day\":%d,\"stage_day\":%d,\"stage_days\":%u,\"ramp\":%d,"
    "\"t_soil\":[%.0f,%.0f],\"t_hum\":[%.0f,%.0f],\"t_temp\":[%.0f,%.0f],\"t_light\":%d,"
    "\"score\":%d,\"water_in_h\":%d,\"event\":\"%s\",\"event_age_s\":%ld,\"clock\":%s,"
    "\"manual\":\"%s\",\"manual_any\":%s,\"cool_paused\":%s,\"cool_paused_min\":%ld,\"pass_default\":%s,\"heap\":%u,\"heap_block\":%u,\"https\":%s,"
    "\"rssi\":%d,\"ip\":\"%s\",\"mqtt\":%s,\"uptime_s\":%lu}",
    devId, t, tempStatus(), h, humStatus(),
    lightPct, lightStatus(),
    soilPct, soilStatus(), soilRaw,
    raining ? "true" : "false", rainPct, rainStatus(), rainRaw,
    mistOn ? "true" : "false", MODE_NAMES[cfg.mistMode], ledLit ? "true" : "false", MODE_NAMES[cfg.ledMode],
    healthMsg(), healthLevel(), left, rest, last,
    MIST_WHY[mistWhy], mistBlock(), (unsigned long)(mistUsedMs() / 1000), coolActive ? "true" : "false", coolWaitS(),
    rcpId(), rcpName(), st.name, stageIdx, stageCount(),
    dayNum(), sd, st.days, tgt.rampPct,
    tgt.soilLo, tgt.soilHi, tgt.humLo, tgt.humHi, tgt.tLo, tgt.tHi, tgt.lightH,
    score, waterInH, eventMsg, evAge, ep ? "true" : "false",
    manualStr(), anyManual() ? "true" : "false", coolPaused() ? "true" : "false", coolPausedMin(),
    passIsDefault() ? "true" : "false", (unsigned)ESP.getFreeHeap(), (unsigned)ESP.getMaxAllocHeap(),
    httpsOnFlag ? "true" : "false",
    on ? WiFi.RSSI() : 0, on ? WiFi.localIP().toString().c_str() : "",
    mqtt.connected() ? "true" : "false", (unsigned long)(millis() / 1000));
}

// ---------- OLED helpers ----------
void oledInit() {
  oled.setI2CAddress(OLED_ADDR << 1);
  oled.setBusClock(200000);   // slower = more tolerant of long/loose wires
  oled.begin();
}

bool oledPresent() {
  Wire.beginTransmission(OLED_ADDR);
  return Wire.endTransmission() == 0;
}

int centerX(const char *s) { return (128 - oled.getStrWidth(s)) / 2; }

void drawDots(int active) {
  const int n = 9, x0 = 64 - (n - 1) * 4;   // one dot per slide
  for (int i = 0; i < n; i++) {
    if (i == active) oled.drawDisc(x0 + i * 8, 61, 2);
    else             oled.drawPixel(x0 + i * 8, 61);
  }
}

int wifiBarsCount() {
  if (!WiFi.isConnected()) return 0;
  int r = WiFi.RSSI();
  return r > -55 ? 4 : r > -65 ? 3 : r > -75 ? 2 : r > -85 ? 1 : 0;
}

void drawWifiBars(int x, int yBase) {
  int n = wifiBarsCount();
  for (int i = 0; i < 4; i++) {
    int h = 2 + i * 2;
    if (i < n) oled.drawBox(x + i * 3, yBase - h, 2, h);
    else       oled.drawPixel(x + i * 3, yBase - 1);
  }
}

void drawBar(int x, int y, int w, int h, int pct) {
  oled.drawFrame(x, y, w, h);
  int fill = (w - 4) * constrain(pct, 0, 100) / 100;
  if (fill > 0) oled.drawBox(x + 2, y + 2, fill, h - 4);
}

void showMsg(const char *l1, const char *l2 = "", const char *l3 = "") {
  oled.clearBuffer();
  oled.setFont(u8g2_font_7x13B_tr);
  oled.drawStr(centerX(l1), 18, l1);
  oled.setFont(u8g2_font_6x10_tr);
  oled.drawStr(centerX(l2), 38, l2);
  oled.drawStr(centerX(l3), 52, l3);
  oled.sendBuffer();
}

void drawOta(int pct, unsigned kb) {
  static uint32_t last = 0;
  if (millis() - last < 400 && pct != 0 && pct != 100) return;
  last = millis();
  char b[24];
  oled.clearBuffer();
  oled.setFont(u8g2_font_7x13B_tr);
  oled.drawStr(centerX("Updating..."), 16, "Updating...");
  oled.setFont(u8g2_font_6x10_tr);
  if (pct >= 0) { snprintf(b, sizeof b, "%d %%", pct); drawBar(4, 26, 120, 10, pct); }
  else          { snprintf(b, sizeof b, "%u KB received", kb); }
  oled.drawStr(centerX(b), 48, b);
  oled.drawStr(centerX("Do not unplug"), 62, "Do not unplug");
  oled.sendBuffer();
}

// ---------- QR codes (cached; dark modules on a lit background) ----------
static uint8_t qrMods[41][41];
static int  qrSize = 0;
static char qrText[64] = "";

static void qrCapture(esp_qrcode_handle_t q) {
  int n = esp_qrcode_get_size(q);
  if (n > 41) { qrSize = 0; return; }
  qrSize = n;
  for (int y = 0; y < n; y++)
    for (int x = 0; x < n; x++) qrMods[y][x] = esp_qrcode_get_module(q, x, y);
}

// Draws a QR with a 2 px lit quiet zone. Returns the drawn width.
int drawQR(const char *text, int x0, int y0, int scale) {
  if (strcmp(text, qrText) != 0) {
    strlcpy(qrText, text, sizeof qrText);
    esp_qrcode_config_t cfg = ESP_QRCODE_CONFIG_DEFAULT();
    cfg.display_func = qrCapture;
    cfg.max_qrcode_version = 6;
    cfg.qrcode_ecc_level = ESP_QRCODE_ECC_LOW;
    qrSize = 0;
    esp_qrcode_generate(&cfg, text);
  }
  if (!qrSize) return 0;
  int w = qrSize * scale;
  oled.drawBox(x0 - 2, y0 - 2, w + 4, w + 4);
  oled.setDrawColor(0);
  for (int y = 0; y < qrSize; y++)
    for (int x = 0; x < qrSize; x++)
      if (qrMods[y][x]) oled.drawBox(x0 + x * scale, y0 + y * scale, scale, scale);
  oled.setDrawColor(1);
  return w + 4;
}

// 12-hour clock, e.g. "3:45 PM"; "--:--" until NTP sync
void clockStr(char *b, size_t n) {
  struct tm ti;
  if (!getLocalTime(&ti, 0)) { strlcpy(b, "--:--", n); return; }
  strftime(b, n, "%I:%M %p", &ti);
  if (b[0] == '0') memmove(b, b + 1, strlen(b));
}

// ---------- boot logo ----------
void bootScreen() {
  for (int f = 0; f <= 36; f++) {
    oled.clearBuffer();
    // animated sound wave
    for (int b = 0; b < 16; b++) {
      int h = 2 + (int)(fabsf(sinf((b + f) * 0.55f)) * 16);
      oled.drawBox(4 + b * 8, 12 - h / 2, 4, h);
    }
    oled.setFont(u8g2_font_logisoso16_tr);
    oled.drawStr(centerX("SoundMind"), 42, "SoundMind");
    oled.setFont(u8g2_font_6x10_tr);
    oled.drawStr(centerX("Plant Station v" FW_VERSION), 54, "Plant Station v" FW_VERSION);
    drawBar(0, 58, 128, 6, f * 100 / 36);
    oled.sendBuffer();
    delay(45);
  }
  delay(400);
}

// ---------- slides ----------
enum Slide { S_DASH, S_PLANT, S_SOIL, S_TEMP, S_HUM, S_LIGHT, S_RAIN, S_CARE, S_NET };
const uint8_t SEQ[] = { S_DASH, S_PLANT, S_SOIL, S_TEMP, S_HUM, S_LIGHT, S_RAIN, S_CARE, S_NET };
const int SEQ_LEN = sizeof(SEQ);
int seqIdx = 0, stepCount = 0;
Slide cur = S_DASH;
uint32_t slideStart = 0;

uint32_t slideDuration(Slide s) { return s == S_DASH ? 10000 : s == S_PLANT ? 6000 : 4000; }

void drawDash() {
  char b[24];
  oled.setFont(u8g2_font_6x10_tr);
  oled.drawStr(0, 8, "SoundMind");
  clockStr(b, sizeof b);
  int tw = oled.getStrWidth(b);
  oled.drawStr(128 - tw, 8, b);
  drawWifiBars(128 - tw - 15, 8);
  oled.drawHLine(0, 10, 128);

  oled.drawXBMP(0, 13, 8, 8, ICON_TEMP);
  if (isnan(tempC)) strcpy(b, "--"); else snprintf(b, sizeof b, "%.1f C", tempC);
  oled.drawStr(11, 21, b);
  oled.drawXBMP(76, 13, 8, 8, ICON_DROP);
  if (isnan(hum)) strcpy(b, "--"); else snprintf(b, sizeof b, "%.0f%%", hum);
  oled.drawStr(86, 21, b);

  oled.drawXBMP(0, 24, 8, 8, ICON_SUN);
  snprintf(b, sizeof b, "%d%% %s", lightPct, lightStatus());
  oled.drawStr(11, 32, b);
  oled.drawXBMP(76, 24, 8, 8, ICON_RAIN);
  oled.drawStr(86, 32, rainStatus());

  oled.drawXBMP(0, 36, 8, 8, ICON_PLANT);
  snprintf(b, sizeof b, "Soil %d%%", soilPct);
  oled.drawStr(11, 44, b);
  drawBar(70, 36, 58, 8, soilPct);

  // Same plant-health headline as the app's Home screen; blinks a small "!" when it needs action
  const char *msg = healthMsg();
  oled.setFont(u8g2_font_7x13B_tr);
  int mx = centerX(msg);
  oled.drawStr(mx, 57, msg);
  if (healthLevel() > 0 && (millis() / 500) % 2 == 0) {
    oled.drawTriangle(mx - 13, 57, mx - 3, 57, mx - 8, 47);
    oled.setDrawColor(0);
    oled.drawVLine(mx - 8, 50, 4);
    oled.drawPixel(mx - 8, 55);
    oled.setDrawColor(1);
  }
  drawDots(0);
}

void drawDetail(const char *title, const unsigned char *icon, const char *big, const char *unit,
                bool degree, const char *status, int bar, int dot) {
  oled.setFont(u8g2_font_7x13B_tr);
  oled.drawXBMP(0, 2, 8, 8, icon);
  oled.drawStr(12, 11, title);
  oled.drawHLine(0, 14, 128);

  oled.setFont(u8g2_font_logisoso24_tr);
  int w = oled.drawStr(0, 43, big);
  oled.setFont(u8g2_font_7x13B_tr);
  int ux = w + 3;
  if (degree) { oled.drawCircle(ux + 2, 22, 2); ux += 6; }
  oled.drawStr(ux, 43, unit);
  oled.drawStr(128 - oled.getStrWidth(status), 30, status);

  if (bar >= 0) drawBar(0, 47, 128, 8, bar);
  drawDots(dot);
}

// Plant slide: recipe, stage, day count, score and water forecast
void drawPlant() {
  char b[40];
  oled.setFont(u8g2_font_7x13B_tr);
  oled.drawXBMP(0, 2, 8, 8, ICON_PLANT);
  oled.drawStr(12, 11, rcpName());
  oled.drawHLine(0, 14, 128);
  oled.setFont(u8g2_font_6x10_tr);

  const Stage &st = curStage();
  oled.drawStr(0, 25, st.name);
  int d = dayNum();
  if (d) { snprintf(b, sizeof b, "Day %d", d); oled.drawStr(128 - oled.getStrWidth(b), 25, b); }

  int sd = stageDayNum();
  if (st.days && sd) drawBar(0, 28, 128, 7, (sd - 1) * 100 / st.days);
  else               oled.drawHLine(0, 31, 128);

  if (anyManual()) {   // the recipe can't work like this: say so where "next stage" usually goes
    strlcpy(b, mistManual() && ledManual() ? "! Set mist+light Auto" : mistManual() ? "! Set mist to Auto"
                                                                                   : "! Set light to Auto", sizeof b);
  } else if (stageIdx + 1 < stageCount()) {
    const Stage &nx = stageAt(stageIdx + 1);
    if (st.days && sd) snprintf(b, sizeof b, "Next: %s in %dd", nx.name, max(0, (int)st.days - sd + 1));
    else               snprintf(b, sizeof b, "Next: %s", nx.name);
  } else strlcpy(b, stageCount() > 1 ? "Final stage" : "Steady targets", sizeof b);
  oled.drawStr(0, 45, b);

  if (score >= 0) snprintf(b, sizeof b, "Happy %d%%", score); else strlcpy(b, "Learning", sizeof b);
  oled.drawStr(0, 56, b);
  if (waterInH == 0)      strlcpy(b, "Water now", sizeof b);
  else if (waterInH > 0)  snprintf(b, sizeof b, "Water %dh", waterInH);
  else                    b[0] = 0;
  oled.drawStr(128 - oled.getStrWidth(b), 56, b);
  drawDots(1);
}

void drawWarning();

// Mist & light slide: what the outputs are doing and why
void drawCare() {
  char b[32];
  oled.setFont(u8g2_font_7x13B_tr);
  oled.drawXBMP(0, 2, 8, 8, ICON_DROP);
  oled.drawStr(12, 11, "MIST & LIGHT");
  oled.drawHLine(0, 14, 128);
  oled.setFont(u8g2_font_6x10_tr);

  oled.drawStr(0, 26, mistOn ? (mistWhy == MW_COOL ? "Mist: COOLING" : "Mist: SPRAYING") : "Mist: off");
  oled.drawStr(128 - oled.getStrWidth(MODE_LABELS[cfg.mistMode]), 26, MODE_LABELS[cfg.mistMode]);
  const char *blk = mistBlock();
  uint32_t now = millis();
  if (mistOn) snprintf(b, sizeof b, " %lds left", max(0L, (long)(mistLenMs / 1000) - (long)((now - mistStart) / 1000)));
  else if (cfg.mistMode == M_AUTO && *blk)
    strlcpy(b, !strcmp(blk, "night") ? " paused for night" : !strcmp(blk, "limit") ? " daily limit used"
                                                                                     : " off for recipe", sizeof b);
  else if (cfg.mistMode == M_AUTO && coolPaused()) snprintf(b, sizeof b, " can't cool: wait %ldm", coolPausedMin());
  else if (cfg.mistMode == M_AUTO && coolActive) snprintf(b, sizeof b, " cooling, next %lds", coolWaitS());
  else if (cfg.mistMode == M_AUTO && mistResting())
  {
    long left = (long)cfg.mistGapSec - (long)((now - mistEnd) / 1000);
    if (left >= 60) snprintf(b, sizeof b, " resting %ld min", left / 60 + 1);
    else            snprintf(b, sizeof b, " resting %lds", max(0L, left));
  }
  else if (cfg.mistMode == M_AUTO) snprintf(b, sizeof b, " cools above %.0fC", tgt.tHi);
  else strlcpy(b, cfg.mistMode == M_ON ? " manual on" : " switched off", sizeof b);
  oled.drawStr(0, 37, b);

  oled.drawStr(0, 51, ledLit ? "Light: ON" : "Light: off");
  oled.drawStr(128 - oled.getStrWidth(MODE_LABELS[cfg.ledMode]), 51, MODE_LABELS[cfg.ledMode]);
  if (anyManual() || coolPaused()) drawWarning();   // not on Auto, or mist can't cool this room
  drawDots(7);
}

// Network slide: details on the left, QR to open the web dashboard on the right
void drawNet() {
  char b[40];
  oled.setFont(u8g2_font_7x13B_tr);
  oled.drawXBMP(0, 2, 8, 8, ICON_WIFI);
  oled.drawStr(12, 11, "NETWORK");
  oled.drawHLine(0, 14, 72);
  oled.setFont(u8g2_font_6x10_tr);
  if (!WiFi.isConnected()) {
    oled.drawStr(0, 30, "Reconnecting");
    oled.drawStr(0, 41, "to Wi-Fi...");
    return;
  }
  String ip = WiFi.localIP().toString();
  oled.drawStr(0, 25, "Scan for app:");
  oled.drawStr(0, 36, ip.c_str());
  snprintf(b, sizeof b, "MQTT: %s", mqtt.connected() ? "OK" : "--");
  oled.drawStr(0, 47, b);
  snprintf(b, sizeof b, "%d dBm", WiFi.RSSI());
  oled.drawStr(0, 58, b);
  drawWifiBars(oled.getStrWidth(b) + 4, 58);
  snprintf(b, sizeof b, "http://%s", ip.c_str());
  drawQR(b, 76, 12, 2);
}

// Wi-Fi setup (pairing) screen: QR step 1 joins the setup Wi-Fi,
// step 2 (once a phone is connected) opens the setup page.
void drawSetup() {
  oled.clearBuffer();
  bool phoneJoined = WiFi.softAPgetStationNum() > 0;
  oled.setFont(u8g2_font_7x13B_tr);
  if (!phoneJoined) {
    drawQR("WIFI:S:" AP_NAME ";T:nopass;;", 3, 3, 2);
    oled.drawStr(66, 11, "STEP 1/2");
    oled.setFont(u8g2_font_6x10_tr);
    oled.drawStr(66, 25, "Scan to");
    oled.drawStr(66, 36, "join Wi-Fi");
    oled.drawStr(66, 50, "SoundMind");
    oled.drawStr(66, 61, "-Setup");
  } else {
    drawQR("http://192.168.4.1", 4, 7, 2);
    oled.drawStr(62, 11, "STEP 2/2");
    oled.setFont(u8g2_font_6x10_tr);
    oled.drawStr(62, 25, "Scan to");
    oled.drawStr(62, 36, "open setup");
    oled.drawStr(62, 50, "or browse");
    oled.drawStr(62, 61, "192.168.4.1");
  }
  oled.sendBuffer();
}

// Small warning triangle with "!" in the top-right corner; blinks.
void drawWarning() {
  if ((millis() / 500) % 2) return;
  oled.drawTriangle(110, 13, 127, 13, 118, 0);
  oled.setDrawColor(0);
  oled.drawVLine(118, 4, 5);
  oled.drawPixel(118, 11);
  oled.setDrawColor(1);
}

void drawSlide() {
  char b[12];
  oled.clearBuffer();
  switch (cur) {
    case S_DASH:  drawDash(); break;
    case S_PLANT: drawPlant(); break;
    case S_SOIL:  snprintf(b, sizeof b, "%d", soilPct);
                  drawDetail("SOIL MOISTURE", ICON_PLANT, b, "%", false, soilStatus(), soilPct, 2);
                  if (thirsty()) drawWarning();
                  break;
    case S_TEMP:  if (isnan(tempC)) strcpy(b, "--"); else snprintf(b, sizeof b, "%.1f", tempC);
                  drawDetail("TEMPERATURE", ICON_TEMP, b, "C", true, tempStatus(), -1, 3);
                  if (tempAlert()) drawWarning();
                  break;
    case S_HUM:   if (isnan(hum)) strcpy(b, "--"); else snprintf(b, sizeof b, "%.0f", hum);
                  drawDetail("AIR HUMIDITY", ICON_DROP, b, "%", false, humStatus(), isnan(hum) ? 0 : (int)hum, 4);
                  if (humAlert()) drawWarning();
                  break;
    case S_LIGHT: snprintf(b, sizeof b, "%d", lightPct);
                  drawDetail("SUNLIGHT", ICON_SUN, b, "%", false, lightStatus(), lightPct, 5); break;
    case S_RAIN:  snprintf(b, sizeof b, "%d", rainPct);
                  drawDetail("RAIN", ICON_RAIN, b, "%", false, rainStatus(), rainPct, 6); break;
    case S_CARE:  drawCare(); break;
    case S_NET:   drawNet(); break;
  }
  oled.sendBuffer();
}

const char *SLIDE_NAMES[] = { "dashboard", "plant", "soil","temperature", "humidity", "sunlight", "rain", "mist & light", "network" };

void nextSlide() {
  seqIdx = (seqIdx + 1) % SEQ_LEN;
  cur = (Slide)SEQ[seqIdx];
  slideStart = millis();
  Serial.printf("[slide] %lu ms -> %d/%d %s\n", (unsigned long)slideStart, seqIdx + 1, SEQ_LEN, SLIDE_NAMES[cur]);
}

// ---------- MQTT ----------
void pubDiscovery(const char *comp, const char *key, const char *name, const char *field,
                  const char *unit, const char *cls, bool binary = false) {
  char topic[96], p[720];
  snprintf(topic, sizeof topic, "homeassistant/%s/sm_plant_%s/%s/config", comp, devId, key);
  int n = snprintf(p, sizeof p,
    "{\"name\":\"%s\",\"uniq_id\":\"sm_plant_%s_%s\",\"stat_t\":\"" MQTT_BASE "/state\","
    "\"avty_t\":\"" MQTT_BASE "/status\",", name, devId, key);
  if (binary) n += snprintf(p + n, sizeof p - n, "\"val_tpl\":\"{{ 'ON' if value_json.%s else 'OFF' }}\",", field);
  else        n += snprintf(p + n, sizeof p - n, "\"val_tpl\":\"{{ value_json.%s }}\",", field);
  if (unit && *unit) n += snprintf(p + n, sizeof p - n, "\"unit_of_meas\":\"%s\",\"stat_cla\":\"measurement\",", unit);
  if (cls && *cls)   n += snprintf(p + n, sizeof p - n, "\"dev_cla\":\"%s\",", cls);
  snprintf(p + n, sizeof p - n,
    "\"dev\":{\"ids\":[\"sm_plant_%s\"],\"name\":\"SoundMind Plant Station\","
    "\"mf\":\"SoundMind\",\"mdl\":\"ESP32 Plant Station\",\"sw\":\"" FW_VERSION "\"}}", devId);
  mqtt.publish(topic, p, true);
}

// Home Assistant dropdown that writes to <base>/set/<key>; options is a JSON list
void pubSelect(const char *key, const char *name, const char *field,
               const char *options = "[\"auto\",\"on\",\"off\"]", const char *suffix = "_mode") {
  char topic[96], p[900];
  snprintf(topic, sizeof topic, "homeassistant/select/sm_plant_%s/%s%s/config", devId, key, suffix);
  snprintf(p, sizeof p,
    "{\"name\":\"%s\",\"uniq_id\":\"sm_plant_%s_%s%s\",\"stat_t\":\"" MQTT_BASE "/state\","
    "\"avty_t\":\"" MQTT_BASE "/status\",\"val_tpl\":\"{{ value_json.%s }}\","
    "\"cmd_t\":\"" MQTT_BASE "/set/%s\",\"options\":%s,"
    "\"dev\":{\"ids\":[\"sm_plant_%s\"],\"name\":\"SoundMind Plant Station\","
    "\"mf\":\"SoundMind\",\"mdl\":\"ESP32 Plant Station\",\"sw\":\"" FW_VERSION "\"}}",
    name, devId, key, suffix, field, key, options, devId);
  mqtt.publish(topic, p, true);
}

// MQTT commands: <base>/set/<setting>  e.g. set/mist = on, set/led_color = #ff0000
void mqttCallback(char *topic, byte *payload, unsigned int len) {
  const char *pre = MQTT_BASE "/set/";
  size_t pl = strlen(pre);
  if (strncmp(topic, pre, pl) != 0) return;
  String v;
  for (unsigned i = 0; i < len; i++) v += (char)payload[i];
  if (setKV(String(topic + pl), v)) {
    Serial.printf("MQTT set %s = %s\n", topic + pl, v.c_str());
    applyCfgChange();
  }
}

void publishAllDiscovery() {
  pubDiscovery("sensor", "temp",     "Temperature",   "temp_c",        "\xC2\xB0" "C", "temperature");
  pubDiscovery("sensor", "humidity", "Air Humidity",  "humidity",      "%",   "humidity");
  pubDiscovery("sensor", "light",    "Sunlight",      "light",         "%",   "");
  pubDiscovery("sensor", "soil",     "Soil Moisture", "soil_moisture", "%",   "moisture");
  pubDiscovery("sensor", "rain_pct", "Rain Level",    "rain_pct",      "%",   "");
  pubDiscovery("sensor", "rssi",     "Wi-Fi Signal",  "rssi",          "dBm", "signal_strength");
  pubDiscovery("sensor", "status",   "Plant Status",  "soil_status",   "",    "");
  pubDiscovery("binary_sensor", "rain", "Rain",       "rain",          "",    "moisture", true);
  pubDiscovery("binary_sensor", "mist", "Mist Running", "mist",        "",    "running", true);
  pubDiscovery("binary_sensor", "led",  "Grow Light",   "led",         "",    "light", true);
  pubDiscovery("binary_sensor", "manual", "Automation Off", "manual_any", "",  "problem", true);
  pubDiscovery("binary_sensor", "cool_paused", "Mist Can't Cool", "cool_paused", "", "problem", true);
  pubDiscovery("sensor", "recipe",   "Plant Recipe",  "recipe_name",   "",    "");
  pubDiscovery("sensor", "stage",    "Plant Stage",   "stage",         "",    "");
  pubDiscovery("sensor", "day",      "Plant Day",     "day",           "d",   "");
  pubDiscovery("sensor", "score",    "Plant In Range", "score",        "%",   "");
  pubDiscovery("sensor", "water_in", "Water In",      "water_in_h",    "h",   "");
  pubSelect("mist", "Mist Mode",       "mist_mode");
  pubSelect("led",  "Grow Light Mode", "led_mode");
  String opts = "[";
  for (int i = 0; i < nRcp; i++) { opts += i ? ",\"" : "\""; opts += rcps[i].id; opts += "\""; }
  opts += "]";
  pubSelect("recipe", "Plant Recipe Select", "recipe", opts.c_str(), "");
}

static char jsonBuf[1600];   // shared by the API, MQTT and the serial log (all on the loop task)

void publishState() {
  char *b = jsonBuf;
  buildJson(b, sizeof jsonBuf);
  mqtt.publish(MQTT_BASE "/state", b, true);
}

void mqttTick() {
  static uint32_t lastTry = 0, lastPub = 0;
  if (!mqttHost[0]) return;                // no broker set yet
  if (!mqtt.connected()) {
    if (millis() - lastTry < 15000 && lastTry != 0) return;
    lastTry = millis();
    if (mqtt.connect(clientId, nullptr, nullptr, MQTT_BASE "/status", 0, true, "offline")) {
      mqtt.publish(MQTT_BASE "/status", "online", true);
      mqtt.subscribe(MQTT_BASE "/set/#");
      publishAllDiscovery();
      publishState();
      lastPub = millis();
      Serial.printf("MQTT connected to %s\n", mqttHost);
    } else {
      Serial.printf("MQTT connect to %s failed (%d)\n", mqttHost, mqtt.state());
    }
    return;
  }
  mqtt.loop();
  if (stateDirty || millis() - lastPub >= 10000) { stateDirty = false; lastPub = millis(); publishState(); }
}

// ---------- web ----------
#include "app_html.h"   // the phone app (Home / Rules / History / Settings)
#include "icon_png.h"   // home-screen icon (generated by tools/make_icon.py)

const char PAGE_HEAD[] PROGMEM = R"HTML(<!doctype html><html><head><meta charset=utf-8>
<meta name=viewport content="width=device-width,initial-scale=1"><meta name=theme-color content="#2f9e6b">
<title>SoundMind</title><style>
body{font-family:-apple-system,system-ui,"Segoe UI",Roboto,sans-serif;background:#f3f6f2;color:#14201a;margin:0;
display:flex;min-height:100vh;align-items:center;justify-content:center;padding:20px;box-sizing:border-box}
@media(prefers-color-scheme:dark){body{background:#0c1210;color:#e6efe9}.c{background:#151d19!important}}
.c{background:#fff;border-radius:22px;padding:28px 24px;max-width:380px;width:100%;text-align:center}
h1{font-size:21px;margin:12px 0 6px;font-weight:600}p{color:#6b7a71;font-size:15px;line-height:1.5;margin:6px 0}
.l{width:56px;height:56px;border-radius:16px;background:#2f9e6b;display:inline-flex;align-items:center;justify-content:center}
input[type=file]{margin:18px 0 8px;max-width:100%}button,a.b{background:#2f9e6b;color:#fff;border:0;border-radius:12px;
padding:12px 22px;font-size:15px;font-weight:600;text-decoration:none;display:inline-block;margin-top:8px}
</style></head><body><div class=c><div class=l><svg width=30 height=30 viewBox="0 0 24 24" fill=none stroke=#fff stroke-width=2
stroke-linecap=round stroke-linejoin=round><path d="M11 20A7 7 0 0 1 9.8 6.1C15.5 5 17 4.48 19 2c1 2 2 4.18 2 8 0 5.5-4.78 10-10 10Z"/>
<path d="M2 21c0-3 1.85-5.36 5.08-6C9.5 14.52 12 13 13 12"/></svg></div>)HTML";

const char UPDATE_HTML[] PROGMEM = R"HTML(<h1>Firmware update</h1><p>Choose the new <b>firmware.bin</b>.
The plant station restarts by itself when it's done.</p>
<form method=POST action=/update enctype=multipart/form-data><input type=file name=fw accept=.bin required><br>
<button>Install update</button></form><p><a href=/ style="color:#2f9e6b">Back to the app</a></p></div></body></html>)HTML";

// Small "please wait" page that returns to the app once the board is back
void sendWaitPage(const char *title, const char *msg) {
  String p = FPSTR(PAGE_HEAD);
  p += "<h1>"; p += title; p += "</h1><p>"; p += msg;
  p += "</p><p id=t>This page reopens the app in 20 s.</p></div>"
       "<script>setTimeout(()=>location.href='/',20000)</script></body></html>";
  server.send(200, "text/html; charset=utf-8", p);
}

bool authOK() {
  if (!server.authenticate("admin", adminPass)) { server.requestAuthentication(); return false; }
  return true;
}

// The app sends "<unix seconds>,<JS timezone offset in minutes>" when it opens, so the station knows the
// time and time zone without internet. Internet time (NTP), when there is internet, wins on small differences.
void setClockFromPhone(const String &v) {
  int comma = v.indexOf(',');
  long long epoch = atoll(v.c_str());
  if (comma > 0) {
    int off = v.substring(comma + 1).toInt();             // e.g. -330 for India (UTC+5:30)
    if (off >= -840 && off <= 720) {
      char tz[24];
      snprintf(tz, sizeof tz, "LT%c%d:%02d", off < 0 ? '-' : '+', abs(off) / 60, abs(off) % 60);
      if (strcmp(tz, tzInfo)) {
        strlcpy(tzInfo, tz, sizeof tzInfo);
        prefs.putString("tz", tzInfo);
        setenv("TZ", tzInfo, 1); tzset();
        Serial.printf("Time zone from phone: %s\n", tzInfo);
        ledDirty = true;
      }
    }
  }
  if (epoch < 1700000000LL || epoch > 4000000000LL) return;
  long long now = time(nullptr);
  if (now < 1700000000LL || llabs(now - epoch) > 60) {   // no clock yet, or more than a minute off
    struct timeval tv = { (time_t)epoch, 0 };
    settimeofday(&tv, nullptr);
    Serial.println("Clock set from the phone");
    recipeTick();
  }
}

#include "mcp.h"        // MCP server for AI assistants (POST /mcp)
#include "https.h"      // HTTPS on port 443 with the board's own certificate

void setupWeb() {
  server.on("/", HTTP_GET, []() { server.send_P(200, "text/html; charset=utf-8", APP_HTML); });
  mcpLoadToken();
  server.on("/mcp", HTTP_ANY, handleMcp);
  server.on("/mcp-token", HTTP_ANY, handleMcpTokenPage);
  // The station's CA certificate: install it once to trust https://plantstation.local (public, no secret)
  auto sendCa = [](bool pem) {
    server.sendHeader("Content-Disposition", pem ? "attachment; filename=\"plantstation-ca.pem\""
                                                 : "attachment; filename=\"plantstation-ca.crt\"");
    server.sendHeader("Cache-Control", "no-store");
    if (pem) { server.send(200, "application/x-pem-file", caCert); return; }
    std::vector<uint8_t> der;
    if (!caDer(der)) { server.send(503, "text/plain", "HTTPS isn't ready yet"); return; }
    server.send_P(200, "application/x-x509-ca-cert", (const char *)der.data(), der.size());
  };
  server.on("/ca.crt", HTTP_GET, [sendCa]() { sendCa(false); });
  server.on("/ca.pem", HTTP_GET, [sendCa]() { sendCa(true); });
  server.on("/api/tls", HTTP_GET, []() {
    JsonDocument d;
    d["https"] = httpsOnFlag; d["fingerprint_sha256"] = caFingerprint;
    d["ca"] = "/ca.crt"; d["ca_pem"] = "/ca.pem"; d["cert_valid_to"] = tlsValidTo;
    if (*httpsErr) d["error"] = httpsErr;
    server.sendHeader("Access-Control-Allow-Origin", "*");
    server.send(200, "application/json", jsonStr(d));
  });
  server.onNotFound([]() {
    if (handleMcpLink()) return;               // /mcp/<token>
    server.send(404, "text/plain", "Not found");
  });
  server.on("/icon.png", HTTP_GET, []() {
    server.sendHeader("Cache-Control", "max-age=604800");
    server.send_P(200, "image/png", (const char *)ICON_PNG, sizeof ICON_PNG);
  });
  server.on("/manifest.json", HTTP_GET, []() {
    server.send(200, "application/manifest+json",
      "{\"name\":\"SoundMind Plant Station\",\"short_name\":\"SoundMind\",\"start_url\":\"/\","
      "\"display\":\"standalone\",\"background_color\":\"#0c1210\",\"theme_color\":\"#2f9e6b\","
      "\"icons\":[{\"src\":\"/icon.png\",\"sizes\":\"192x192\",\"type\":\"image/png\",\"purpose\":\"any maskable\"}]}");
  });
  // 24 h history, oldest first: rows of [temp x10, humidity, light, soil, rain, flags]
  server.on("/api/history", HTTP_GET, []() {
    server.sendHeader("Access-Control-Allow-Origin", "*");
    server.setContentLength(CONTENT_LENGTH_UNKNOWN);
    server.send(200, "application/json", "");
    char b[64];
    snprintf(b, sizeof b, "{\"interval_s\":%lu,\"age_s\":%lu,\"rows\":[",
             HIST_EVERY_MS / 1000, histCount ? (millis() - lastHist) / 1000 : 0UL);
    String chunk = b;
    int start = (histHead - histCount + HIST_N) % HIST_N;
    for (int i = 0; i < histCount; i++) {
      const Sample &s = hist[(start + i) % HIST_N];
      snprintf(b, sizeof b, "%s[%d,%u,%u,%u,%u,%u]", i ? "," : "", s.t10, s.h, s.l, s.s, s.r, s.flags);
      chunk += b;
      if (chunk.length() > 1200) { server.sendContent(chunk); chunk = ""; }
    }
    chunk += "]}";
    server.sendContent(chunk);
    server.sendContent("");
  });
  server.on("/api/restart", HTTP_GET, []() {
    if (!authOK()) return;
    sendWaitPage("Restarting", "The plant station is restarting. Mist and light settings are kept.");
    delay(800); ESP.restart();
  });
  server.on("/api/wifi_reset", HTTP_GET, []() {
    if (!authOK()) return;
    sendWaitPage("Wi-Fi forgotten", "Join the <b>SoundMind-Setup</b> Wi-Fi on your phone, or scan the QR code on the screen, to connect it again.");
    delay(800); wm.resetSettings(); ESP.restart();
  });
  server.on("/api/data", HTTP_GET, []() {
    buildJson(jsonBuf, sizeof jsonBuf);
    server.sendHeader("Access-Control-Allow-Origin", "*");
    server.send(200, "application/json", jsonBuf);
  });
  server.on("/api/recipes", HTTP_GET, []() {
    server.sendHeader("Access-Control-Allow-Origin", "*");
    server.send(200, "application/json", recipesJson());
  });
  // Add or replace one of your recipes: POST a recipe as JSON (same shape as /api/recipes)
  server.on("/api/recipe", HTTP_POST, []() {
    JsonDocument d;
    String e;
    Recipe r;
    if (deserializeJson(d, server.arg("plain"))) e = "body must be JSON";
    else if ((e = recipeFromJson(d.as<JsonVariantConst>(), r)).length() == 0) e = upsertUserRecipe(r);
    server.sendHeader("Access-Control-Allow-Origin", "*");
    if (e.length()) { JsonDocument o; o["error"] = e; server.send(400, "application/json", jsonStr(o)); }
    else server.send(200, "application/json", recipesJson());
  });
  server.on("/api/recipe_delete", HTTP_GET, []() {
    String e = deleteUserRecipe(server.arg("id").c_str());
    server.sendHeader("Access-Control-Allow-Origin", "*");
    if (e.length()) { JsonDocument o; o["error"] = e; server.send(400, "application/json", jsonStr(o)); }
    else server.send(200, "application/json", recipesJson());
  });
  // Read settings (no args) or change them: /api/control?mist=on&led_color=%23ff0000
  server.on("/api/control", HTTP_GET, []() {
    if (server.hasArg("clock")) setClockFromPhone(server.arg("clock"));
    bool changed = false;
    for (int i = 0; i < server.args(); i++)
      if (setKV(server.argName(i), server.arg(i))) changed = true;
    if (changed) applyCfgChange();
    char b[900]; cfgJson(b, sizeof b);
    server.sendHeader("Access-Control-Allow-Origin", "*");
    server.send(200, "application/json", b);
  });
  // Change the admin password: POST {"old":"...","new":"..."} (8-32 characters)
  server.on("/api/password", HTTP_POST, []() {
    JsonDocument d;
    server.sendHeader("Access-Control-Allow-Origin", "*");
    if (deserializeJson(d, server.arg("plain"))) { server.send(400, "application/json", "{\"error\":\"send JSON\"}"); return; }
    String oldp = d["old"] | "", newp = d["new"] | "";
    if (oldp != adminPass) { delay(1000); server.send(403, "application/json", "{\"error\":\"The current password is wrong\"}"); return; }
    bool ok = newp.length() >= 8 && newp.length() <= 32;
    for (char c : newp) if (c < 32 || c > 126) ok = false;
    if (!ok) { server.send(400, "application/json", "{\"error\":\"Use 8 to 32 letters, numbers or symbols\"}"); return; }
    if (newp == "soundmind") { server.send(400, "application/json", "{\"error\":\"Choose something other than the default\"}"); return; }
    strlcpy(adminPass, newp.c_str(), sizeof adminPass);
    prefs.putString("admPw", adminPass);
    ArduinoOTA.setPassword(adminPass);
    Serial.println("Admin password changed");
    stateDirty = true;
    server.send(200, "application/json", "{\"ok\":true}");
  });
  server.on("/api/config", HTTP_GET, []() {
    if (!authOK()) return;
    if (server.hasArg("mqtt")) {
      strlcpy(mqttHost, server.arg("mqtt").c_str(), sizeof mqttHost);
      prefs.putString("mqtt", mqttHost);
      mqtt.disconnect();
      mqtt.setServer(mqttHost, 1883);
    }
    server.send(200, "application/json", String("{\"mqtt\":\"") + mqttHost + "\"}");
  });
  server.on("/update", HTTP_GET, []() {
    if (!authOK()) return;
    String p = FPSTR(PAGE_HEAD); p += FPSTR(UPDATE_HTML);
    server.send(200, "text/html; charset=utf-8", p);
  });
  server.on("/update", HTTP_POST,
    []() {
      if (!authOK()) return;
      bool ok = !Update.hasError();
      server.send(200, "text/plain", ok ? "Update OK - rebooting" : "Update FAILED");
      delay(800);
      if (ok) ESP.restart();
      otaActive = false;
    },
    []() {
      if (!server.authenticate("admin", adminPass)) return;
      HTTPUpload &up = server.upload();
      if (up.status == UPLOAD_FILE_START) {
        otaActive = true; drawOta(-1, 0);
        Update.begin(UPDATE_SIZE_UNKNOWN);
      } else if (up.status == UPLOAD_FILE_WRITE) {
        Update.write(up.buf, up.currentSize);
        drawOta(-1, up.totalSize / 1024);
      } else if (up.status == UPLOAD_FILE_END) {
        Update.end(true);
      } else if (up.status == UPLOAD_FILE_ABORTED) {
        Update.end(); otaActive = false;
      }
    });
  server.begin();
}

void setupOta() {
  ArduinoOTA.setHostname(HOSTNAME);
  ArduinoOTA.setPassword(adminPass);
  ArduinoOTA.onStart([]() { otaActive = true; drawOta(0, 0); });
  ArduinoOTA.onProgress([](unsigned p, unsigned t) { drawOta(t ? p * 100 / t : 0, 0); });
  ArduinoOTA.onEnd([]() { drawOta(100, 0); });
  ArduinoOTA.onError([](ota_error_t e) { otaActive = false; Serial.printf("OTA error %u\n", e); });
  ArduinoOTA.begin();   // also starts mDNS as plantstation.local
  MDNS.addService("http", "tcp", 80);
}

void startServices() {
  servicesStarted = true;
  configTzTime(tzInfo, "pool.ntp.org", "time.google.com");   // internet time if there is internet; else the phone's
  setupOta();
  setupWeb();
  startHttps();
  mqtt.setServer(mqttHost, 1883);
  Serial.printf("Online: http://%s.local  IP %s  MQTT %s\n", HOSTNAME,
                WiFi.localIP().toString().c_str(), mqttHost);
}

void saveParams() {
  if (!mqttParam) return;
  strlcpy(mqttHost, mqttParam->getValue(), sizeof mqttHost);
  prefs.putString("mqtt", mqttHost);
  mqtt.setServer(mqttHost, 1883);
}

// ---------- BOOT button ----------
//   release after 3-8 s  -> password back to the default (shown on the screen)
//   keep holding to 10 s -> forget Wi-Fi and re-pair
void resetPassword() {
  strlcpy(adminPass, "soundmind", sizeof adminPass);   // the public default; the app then asks for a new one
  prefs.putString("admPw", adminPass);
  ArduinoOTA.setPassword(adminPass);
  Serial.println("Password reset to the default");
}

bool bootButtonTick() {
  static uint32_t pressedAt = 0;
  if (digitalRead(PIN_BOOT) == LOW) {
    if (!pressedAt) pressedAt = millis();
    uint32_t held = millis() - pressedAt;
    if (held >= 10000) {
      showMsg("Wi-Fi reset", "Forgetting network...", "Rebooting");
      wm.resetSettings();
      delay(1500);
      ESP.restart();
    }
    if (held > 1000) {
      char b[24];
      if (held < 3000)      { snprintf(b, sizeof b, "Keep holding: %lu s", 3 - held / 1000); showMsg("Reset password?", b, "Release to cancel"); }
      else if (held < 8000) { snprintf(b, sizeof b, "Wi-Fi reset in %lu s", 10 - held / 1000); showMsg("Release now to", "reset password", b); }
      else                  { snprintf(b, sizeof b, "Keep holding: %lu s", 10 - held / 1000); showMsg("Forget Wi-Fi?", b, "Release to cancel"); }
      return true;
    }
  } else if (pressedAt) {
    uint32_t held = millis() - pressedAt;
    pressedAt = 0;
    if (held >= 3000 && held < 8000) {
      resetPassword();
      showMsg("Password reset", "admin / soundmind", "Change it in the app");
      delay(4000);
    }
  }
  return false;
}

// ---------- setup / loop ----------
void setup() {
  Serial.begin(115200);
  delay(200);
  Serial.println("\n===== SoundMind Plant Station v" FW_VERSION " =====");

  // Outputs first, so the mist relay and LEDs are off from the very start
  prefs.begin("sm", false);
  strlcpy(adminPass, prefs.getString("admPw", OTA_PASS).c_str(), sizeof adminPass);
  strlcpy(tzInfo, prefs.getString("tz", TZ_INFO).c_str(), sizeof tzInfo);
  setenv("TZ", tzInfo, 1); tzset();
  loadCfg();
  fsOk = LittleFS.begin(true);   // formats the small data partition on first boot
  if (!fsOk) Serial.println("LittleFS failed: your own recipes can't be saved");
  loadRecipe();
  relayWrite(false);
  strip.begin();
  strip.clear();
  strip.show();

  analogReadResolution(12);
  analogSetPinAttenuation(PIN_LDR,  ADC_11db);
  analogSetPinAttenuation(PIN_SOIL, ADC_11db);
  analogSetPinAttenuation(PIN_RAIN, ADC_11db);
  pinMode(PIN_LDR, INPUT);
  pinMode(PIN_SOIL, INPUT);
  pinMode(PIN_RAIN, INPUT);
  pinMode(PIN_DHT, INPUT_PULLUP);
  pinMode(PIN_BOOT, INPUT_PULLUP);

  Wire.begin(PIN_SDA, PIN_SCL);
  Wire.setTimeOut(50);
  oledInit();
  bootScreen();

  uint64_t mac = ESP.getEfuseMac();
  snprintf(devId, sizeof devId, "%06X", (uint32_t)((mac >> 24) & 0xFFFFFF));
  snprintf(clientId, sizeof clientId, "soundmind-plant-%s", devId);

  strlcpy(mqttHost, prefs.getString("mqtt", MQTT_DEFAULT_HOST).c_str(), sizeof mqttHost);

  mqttParam = new WiFiManagerParameter("mqtt", "MQTT broker IP", mqttHost, 39);
  wm.addParameter(mqttParam);
  wm.setSaveParamsCallback(saveParams);
  wm.setSaveConfigCallback(saveParams);
  wm.setTitle("SoundMind Plant Station");
  wm.setHostname(HOSTNAME);
  wm.setConnectTimeout(15);
  wm.setConfigPortalBlocking(false);
  mqtt.setBufferSize(1800);
  mqtt.setCallback(mqttCallback);
  mqtt.setSocketTimeout(3);

  showMsg("Connecting Wi-Fi", "please wait...");
  if (wm.autoConnect(AP_NAME)) {
    showMsg("Online", WiFi.localIP().toString().c_str(), HOSTNAME ".local");
    delay(1500);
  } else {
    Serial.println("Wi-Fi portal: join " AP_NAME ", open 192.168.4.1");
    drawSetup();
  }

  readAll();
  slideStart = millis();
}

void loop() {
  static uint32_t lastRead = 0, lastDraw = 0, lastOledCheck = 0, lastOledReinit = 0, lastLog = 0;
  uint32_t now = millis();

  wm.process();
  if (!servicesStarted && WiFi.isConnected() && !wm.getConfigPortalActive()) startServices();
  if (servicesStarted) {
    ArduinoOTA.handle();
    server.handleClient();
    if (WiFi.isConnected() && !otaActive) mqttTick();
  }
  if (otaActive) { if (mistOn) { mistOn = false; relayWrite(false); } return; }

  if (now - lastRead >= 2000) {
    lastRead = now;
    readAll();
    httpsIdleClose();     // free memory held by idle secure connections
  }
  static uint32_t lastRecipe = 0;
  if (now - lastRecipe >= 60000 || lastRecipe == 0) { lastRecipe = now ? now : 1; recipeTick(); httpsMaintain(); }
  automationTick();
  histTick();
  if (now - lastLog >= 2000) {
    lastLog = now;
    buildJson(jsonBuf, sizeof jsonBuf);
    Serial.println(jsonBuf);
  }

  // OLED recovery: re-init when it comes back after a glitch, and refresh
  // its config every 30 s in case a power blip reset it silently.
  if (now - lastOledCheck >= 2000) {
    lastOledCheck = now;
    // Debounced: 3 missed checks in a row (6 s) = lost; first good check after that = re-init.
    static int misses = 0;
    bool present = oledPresent() || oledPresent();   // retry once
    if (present) {
      if (!oledOk) { oled.begin(); Serial.println("OLED reconnected - re-initialised"); }
      misses = 0; oledOk = true;
    } else if (++misses >= 3 && oledOk) {
      oledOk = false;
      Serial.println("OLED lost (check wires)");
    }
  }
  if (oledOk && now - lastOledReinit >= 30000) {
    lastOledReinit = now;
    oled.initDisplay();
    oled.setPowerSave(0);
  }

  if (bootButtonTick()) return;

  if (now - slideStart >= slideDuration(cur)) nextSlide();
  // Always keep drawing: a missed ACK must never freeze the screen.
  if (now - lastDraw >= 250) {
    lastDraw = now;
    if (wm.getConfigPortalActive() && !WiFi.isConnected()) drawSetup();
    else drawSlide();
  }
}
