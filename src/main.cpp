// =============================================================
//  SoundMind Plant Station - ESP32 DevKit (WROOM-32)
//  Open source (MIT) - wiring, build and update steps in README.md
//  - DHT11, LDR, soil moisture (AO), rain (AO)
//  - SH1106 OLED: boot logo + auto-scrolling slides
//  - Mist maker (relay, GPIO 26) + 12 x WS2812B grow light (GPIO 25)
//    with automation rules set from the phone web app
//  - Wi-Fi pairing portal (WiFiManager), mDNS plantstation.local
//  - Phone app at /, JSON API at /api/data, history at /api/history
//  - OTA: web upload at /update (+ PlatformIO espota)
//  - MQTT state + Home Assistant auto-discovery
//  - Hold BOOT 5 s = forget Wi-Fi and re-pair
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
#define SOIL_WET_PCT 30   // below = Thirsty
#define RAIN_WET_PCT 30   // at/above = rain YES

// ---- identity / network ----
#define FW_VERSION        "2.1.0"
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
  float    mistTemp = 30;        // spray when temp >= this
  uint8_t  mistHum = 0;          // ...or humidity below this (0 = ignore)
  uint16_t mistOnSec = 20;       // burst length
  uint16_t mistGapMin = 5;       // rest between bursts
  bool     relayInv = false;     // true = active-HIGH relay / NPN driver
  uint8_t  ledMode = M_AUTO;
  uint8_t  ledLight = 30;        // light on when daylight below this %
  uint8_t  ledEffect = 0;        // 0 = grow (red + blue), 1 = single colour
  uint32_t ledColor = 0xFF00FF;
  uint8_t  ledBright = 120;
  uint8_t  ledFrom = 0, ledTo = 24;   // allowed hours (0-24 = any time)
  uint8_t  soilLow = SOIL_WET_PCT;    // "Thirsty" below this %
  uint16_t soilDry = 4095, soilWet = 0;   // calibration: raw ADC in air / in water
  uint16_t rainDry = 4095, rainWet = 0;
} cfg;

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

// ---------- plain-language status ----------
bool thirsty()            { return soilPct < cfg.soilLow; }
bool tempAlert()          { return !isnan(tempC) && (tempC < 18 || tempC > 30); }   // Cold or Hot
bool humAlert()           { return !isnan(hum) && (hum < 30 || hum > 60); }         // Dry air or Humid
const char* soilStatus()  { return soilPct < cfg.soilLow ? "Thirsty" : soilPct <= 70 ? "Happy" : "Soaked"; }
const char* tempStatus()  { return isnan(tempC) ? "--" : tempC < 18 ? "Cold" : tempC <= 30 ? "Comfy" : "Hot"; }
const char* humStatus()   { return isnan(hum) ? "--" : hum < 30 ? "Dry air" : hum <= 60 ? "Comfy" : "Humid"; }
const char* lightStatus() { return lightPct < 15 ? "Dark" : lightPct <= 50 ? "Dim" : "Bright"; }
const char* rainStatus()  { return rainPct < RAIN_WET_PCT ? "Dry" : rainPct < 60 ? "Drizzle" : "Raining"; }

// ---------- plant health (same words on the OLED and in the app) ----------
// 0 = good, 1 = keep an eye on it, 2 = act now
int healthLevel() {
  if (thirsty()) return 2;
  if (tempAlert() || (!isnan(hum) && hum < 30)) return 1;
  return 0;
}
const char* healthMsg() {
  if (thirsty()) return "Needs water";
  if (!isnan(tempC) && tempC > 30) return "Too hot";
  if (!isnan(tempC) && tempC < 18) return "Too cold";
  if (!isnan(hum) && hum < 30) return "Air too dry";
  return "Happy plant";
}

// ---------- outputs: mist relay + LED grow strip ----------
Adafruit_NeoPixel strip(LED_COUNT, PIN_LED, NEO_GRB + NEO_KHZ800);
bool mistOn = false, mistEverRan = false, ledDirty = true;
bool mistBurst = false, mistStopReq = false;
volatile bool stateDirty = false;
uint32_t mistStart = 0, mistEnd = 0, lastLightSample = 0;

void loadCfg() {
  cfg.mistMode   = prefs.getUChar("mMode", cfg.mistMode);
  cfg.mistTemp   = prefs.getFloat("mTemp", cfg.mistTemp);
  cfg.mistHum    = prefs.getUChar("mHum", cfg.mistHum);
  cfg.mistOnSec  = prefs.getUShort("mOn", cfg.mistOnSec);
  cfg.mistGapMin = prefs.getUShort("mGap", cfg.mistGapMin);
  cfg.relayInv   = prefs.getBool("rInv", cfg.relayInv);
  cfg.ledMode    = prefs.getUChar("lMode", cfg.ledMode);
  cfg.ledLight   = prefs.getUChar("lLight", cfg.ledLight);
  cfg.ledEffect  = prefs.getUChar("lEff", cfg.ledEffect);
  cfg.ledColor   = prefs.getUInt("lCol", cfg.ledColor);
  cfg.ledBright  = prefs.getUChar("lBri", cfg.ledBright);
  cfg.ledFrom    = prefs.getUChar("lFrom", cfg.ledFrom);
  cfg.ledTo      = prefs.getUChar("lTo", cfg.ledTo);
  cfg.soilLow    = prefs.getUChar("sLow", cfg.soilLow);
  cfg.soilDry    = prefs.getUShort("sDry", cfg.soilDry);
  cfg.soilWet    = prefs.getUShort("sWet", cfg.soilWet);
  cfg.rainDry    = prefs.getUShort("rDry", cfg.rainDry);
  cfg.rainWet    = prefs.getUShort("rWet", cfg.rainWet);
  if (cfg.mistMode > 2) cfg.mistMode = M_AUTO;
  if (cfg.ledMode > 2)  cfg.ledMode = M_AUTO;
}

void saveCfg() {
  prefs.putUChar("mMode", cfg.mistMode);   prefs.putFloat("mTemp", cfg.mistTemp);
  prefs.putUChar("mHum", cfg.mistHum);     prefs.putUShort("mOn", cfg.mistOnSec);
  prefs.putUShort("mGap", cfg.mistGapMin); prefs.putBool("rInv", cfg.relayInv);
  prefs.putUChar("lMode", cfg.ledMode);    prefs.putUChar("lLight", cfg.ledLight);
  prefs.putUChar("lEff", cfg.ledEffect);   prefs.putUInt("lCol", cfg.ledColor);
  prefs.putUChar("lBri", cfg.ledBright);   prefs.putUChar("lFrom", cfg.ledFrom);
  prefs.putUChar("lTo", cfg.ledTo);
  prefs.putUChar("sLow", cfg.soilLow);
  prefs.putUShort("sDry", cfg.soilDry);    prefs.putUShort("sWet", cfg.soilWet);
  prefs.putUShort("rDry", cfg.rainDry);    prefs.putUShort("rWet", cfg.rainWet);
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

bool inLedHours() {
  if (cfg.ledFrom == 0 && cfg.ledTo >= 24) return true;
  struct tm ti;
  if (!getLocalTime(&ti, 0)) return true;   // no clock yet -> don't block
  int h = ti.tm_hour;
  return cfg.ledFrom <= cfg.ledTo ? (h >= cfg.ledFrom && h < cfg.ledTo)
                                  : (h >= cfg.ledFrom || h < cfg.ledTo);
}

bool mistTrigger() {
  return (!isnan(tempC) && tempC >= cfg.mistTemp) ||
         (cfg.mistHum && !isnan(hum) && hum < cfg.mistHum);
}

bool mistResting() {
  return mistEverRan && !mistOn && millis() - mistEnd < (uint32_t)cfg.mistGapMin * 60000UL;
}

void automationTick() {
  uint32_t now = millis();

  // --- mist: short bursts with a rest in between, never runs dry forever ---
  bool want = false;
  if (mistStopReq) {                       // "Stop mist" from the app
    mistStopReq = false; mistBurst = false;
    if (cfg.mistMode == M_ON) { cfg.mistMode = M_AUTO; saveCfg(); }
  } else if (mistBurst) {                  // "Mist now": one burst, whatever the mode
    want = !mistOn || now - mistStart < (uint32_t)cfg.mistOnSec * 1000UL;
    if (!want) mistBurst = false;
  } else if (cfg.mistMode == M_ON) {
    want = true;
    if (mistOn && now - mistStart >= MIST_MANUAL_MAX_MS) {
      want = false; cfg.mistMode = M_OFF; saveCfg();
      Serial.println("Mist: manual ON reached 10 min safety limit -> OFF");
    }
  } else if (cfg.mistMode == M_AUTO) {
    if (mistOn) want = now - mistStart < (uint32_t)cfg.mistOnSec * 1000UL;
    else        want = mistTrigger() && !mistResting();
  }
  if (want != mistOn) {
    mistOn = want;
    if (want) { mistStart = now; mistEverRan = true; } else mistEnd = now;
    relayWrite(want);
    stateDirty = true;
    Serial.printf("Mist %s (mode %s)\n", want ? "ON" : "OFF", MODE_NAMES[cfg.mistMode]);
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
  if      (k == "mist")       return mode(cfg.mistMode);
  else if (k == "mist_burst") { mistBurst = true; if (mistOn) mistStart = millis(); }
  else if (k == "mist_stop")  mistStopReq = true;
  else if (k == "soil_low")   cfg.soilLow = constrain(v.toInt(), 5, 90);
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
  else if (k == "mist_temp")  cfg.mistTemp   = constrain(v.toFloat(), 10.0f, 50.0f);
  else if (k == "mist_hum")   cfg.mistHum    = constrain(v.toInt(), 0, 95);
  else if (k == "mist_on_s")  cfg.mistOnSec  = constrain(v.toInt(), 3, 600);
  else if (k == "mist_gap_m") cfg.mistGapMin = constrain(v.toInt(), 1, 240);
  else if (k == "relay_inv")  cfg.relayInv   = (v == "1" || v == "true" || v == "on");
  else if (k == "led")        return mode(cfg.ledMode);
  else if (k == "led_light")  cfg.ledLight   = constrain(v.toInt(), 0, 100);
  else if (k == "led_effect") cfg.ledEffect  = (v == "solid") ? 1 : 0;
  else if (k == "led_bright") cfg.ledBright  = constrain(v.toInt(), 0, 255);
  else if (k == "led_from")   cfg.ledFrom    = constrain(v.toInt(), 0, 23);
  else if (k == "led_to")     cfg.ledTo      = constrain(v.toInt(), 0, 24);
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
    "{\"mist\":\"%s\",\"mist_temp\":%.1f,\"mist_hum\":%u,\"mist_on_s\":%u,\"mist_gap_m\":%u,\"relay_inv\":%s,"
    "\"led\":\"%s\",\"led_light\":%u,\"led_effect\":\"%s\",\"led_color\":\"#%06lx\",\"led_bright\":%u,"
    "\"led_from\":%u,\"led_to\":%u,\"soil_low\":%u,\"soil_dry\":%u,\"soil_wet\":%u,"
    "\"rain_dry\":%u,\"rain_wet\":%u,\"mqtt_host\":\"%s\"}",
    MODE_NAMES[cfg.mistMode], cfg.mistTemp, (unsigned)cfg.mistHum, (unsigned)cfg.mistOnSec,
    (unsigned)cfg.mistGapMin, cfg.relayInv ? "true" : "false",
    MODE_NAMES[cfg.ledMode], (unsigned)cfg.ledLight, cfg.ledEffect ? "solid" : "grow",
    (unsigned long)cfg.ledColor, (unsigned)cfg.ledBright, (unsigned)cfg.ledFrom, (unsigned)cfg.ledTo,
    (unsigned)cfg.soilLow, (unsigned)cfg.soilDry, (unsigned)cfg.soilWet,
    (unsigned)cfg.rainDry, (unsigned)cfg.rainWet, mqttHost);
}

// ---------- 24 h history: one sample every 5 min, kept in RAM ----------
#define HIST_N        288
#define HIST_EVERY_MS (5UL * 60 * 1000)
struct Sample { int16_t t10; uint8_t h, l, s, r, flags; };   // flags: 1 mist ran, 2 light on, 4 temp ok, 8 hum ok
Sample hist[HIST_N];
int histCount = 0, histHead = 0;      // head = next slot to write
uint32_t lastHist = 0;
uint8_t  histFlags = 0;               // activity seen during the current 5 min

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
}

// ---------- JSON ----------
size_t buildJson(char *b, size_t n) {
  char t[12], h[8];
  if (isnan(tempC)) strcpy(t, "null"); else snprintf(t, sizeof t, "%.1f", tempC);
  if (isnan(hum))   strcpy(h, "null"); else snprintf(h, sizeof h, "%.0f", hum);
  bool on = WiFi.isConnected();
  uint32_t ms = millis();
  long left = mistOn ? max(0L, (long)cfg.mistOnSec - (long)((ms - mistStart) / 1000)) : 0;
  long rest = mistResting() ? (long)cfg.mistGapMin * 60 - (long)((ms - mistEnd) / 1000) : 0;
  long last = !mistEverRan ? -1 : mistOn ? 0 : (long)((ms - mistEnd) / 1000);
  return snprintf(b, n,
    "{\"device\":\"SoundMind Plant Station\",\"version\":\"" FW_VERSION "\",\"id\":\"%s\","
    "\"temp_c\":%s,\"temp_status\":\"%s\",\"humidity\":%s,\"humidity_status\":\"%s\","
    "\"light\":%d,\"light_status\":\"%s\","
    "\"soil_moisture\":%d,\"soil_status\":\"%s\",\"soil_raw\":%d,"
    "\"rain\":%s,\"rain_pct\":%d,\"rain_status\":\"%s\",\"rain_raw\":%d,"
    "\"mist\":%s,\"mist_mode\":\"%s\",\"led\":%s,\"led_mode\":\"%s\","
    "\"health\":\"%s\",\"health_level\":%d,\"mist_left_s\":%ld,\"mist_rest_s\":%ld,\"mist_last_s\":%ld,"
    "\"rssi\":%d,\"ip\":\"%s\",\"mqtt\":%s,\"uptime_s\":%lu}",
    devId, t, tempStatus(), h, humStatus(),
    lightPct, lightStatus(),
    soilPct, soilStatus(), soilRaw,
    raining ? "true" : "false", rainPct, rainStatus(), rainRaw,
    mistOn ? "true" : "false", MODE_NAMES[cfg.mistMode], ledLit ? "true" : "false", MODE_NAMES[cfg.ledMode],
    healthMsg(), healthLevel(), left, rest, last,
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
  const int n = 8, x0 = 64 - (n - 1) * 4;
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
enum Slide { S_DASH, S_SOIL, S_TEMP, S_HUM, S_LIGHT, S_RAIN, S_CARE, S_NET };
const uint8_t SEQ[] = { S_DASH, S_SOIL, S_TEMP, S_HUM, S_LIGHT, S_RAIN, S_CARE, S_NET };
const int SEQ_LEN = sizeof(SEQ);
int seqIdx = 0, stepCount = 0;
Slide cur = S_DASH;
uint32_t slideStart = 0;

uint32_t slideDuration(Slide s) { return s == S_DASH ? 10000 : 4000; }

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

// Mist & light slide: what the outputs are doing and why
void drawCare() {
  char b[32];
  oled.setFont(u8g2_font_7x13B_tr);
  oled.drawXBMP(0, 2, 8, 8, ICON_DROP);
  oled.drawStr(12, 11, "MIST & LIGHT");
  oled.drawHLine(0, 14, 128);
  oled.setFont(u8g2_font_6x10_tr);

  oled.drawStr(0, 26, mistOn ? "Mist: SPRAYING" : "Mist: off");
  oled.drawStr(128 - oled.getStrWidth(MODE_LABELS[cfg.mistMode]), 26, MODE_LABELS[cfg.mistMode]);
  if (cfg.mistMode == M_AUTO) {
    uint32_t now = millis();
    if (mistOn) snprintf(b, sizeof b, " %lus left", (unsigned long)(cfg.mistOnSec - (now - mistStart) / 1000));
    else if (mistResting()) snprintf(b, sizeof b, " resting %lu min",
                              (unsigned long)((cfg.mistGapMin * 60000UL - (now - mistEnd)) / 60000 + 1));
    else snprintf(b, sizeof b, " sprays at %.0fC+", cfg.mistTemp);
  } else strlcpy(b, cfg.mistMode == M_ON ? " manual on" : " switched off", sizeof b);
  oled.drawStr(0, 37, b);

  oled.drawStr(0, 51, ledLit ? "Light: ON" : "Light: off");
  oled.drawStr(128 - oled.getStrWidth(MODE_LABELS[cfg.ledMode]), 51, MODE_LABELS[cfg.ledMode]);
  drawDots(6);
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
    case S_SOIL:  snprintf(b, sizeof b, "%d", soilPct);
                  drawDetail("SOIL MOISTURE", ICON_PLANT, b, "%", false, soilStatus(), soilPct, 1);
                  if (thirsty()) drawWarning();
                  break;
    case S_TEMP:  if (isnan(tempC)) strcpy(b, "--"); else snprintf(b, sizeof b, "%.1f", tempC);
                  drawDetail("TEMPERATURE", ICON_TEMP, b, "C", true, tempStatus(), -1, 2);
                  if (tempAlert()) drawWarning();
                  break;
    case S_HUM:   if (isnan(hum)) strcpy(b, "--"); else snprintf(b, sizeof b, "%.0f", hum);
                  drawDetail("AIR HUMIDITY", ICON_DROP, b, "%", false, humStatus(), isnan(hum) ? 0 : (int)hum, 3);
                  if (humAlert()) drawWarning();
                  break;
    case S_LIGHT: snprintf(b, sizeof b, "%d", lightPct);
                  drawDetail("SUNLIGHT", ICON_SUN, b, "%", false, lightStatus(), lightPct, 4); break;
    case S_RAIN:  snprintf(b, sizeof b, "%d", rainPct);
                  drawDetail("RAIN", ICON_RAIN, b, "%", false, rainStatus(), rainPct, 5); break;
    case S_CARE:  drawCare(); break;
    case S_NET:   drawNet(); break;
  }
  oled.sendBuffer();
}

const char *SLIDE_NAMES[] = { "dashboard", "soil", "temperature", "humidity", "sunlight", "rain", "mist & light", "network" };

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

// Home Assistant dropdown (Auto / On / Off) that writes to <base>/set/<key>
void pubSelect(const char *key, const char *name, const char *field) {
  char topic[96], p[720];
  snprintf(topic, sizeof topic, "homeassistant/select/sm_plant_%s/%s_mode/config", devId, key);
  snprintf(p, sizeof p,
    "{\"name\":\"%s\",\"uniq_id\":\"sm_plant_%s_%s_mode\",\"stat_t\":\"" MQTT_BASE "/state\","
    "\"avty_t\":\"" MQTT_BASE "/status\",\"val_tpl\":\"{{ value_json.%s }}\","
    "\"cmd_t\":\"" MQTT_BASE "/set/%s\",\"options\":[\"auto\",\"on\",\"off\"],"
    "\"dev\":{\"ids\":[\"sm_plant_%s\"],\"name\":\"SoundMind Plant Station\","
    "\"mf\":\"SoundMind\",\"mdl\":\"ESP32 Plant Station\",\"sw\":\"" FW_VERSION "\"}}",
    name, devId, key, field, key, devId);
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
  pubSelect("mist", "Mist Mode",       "mist_mode");
  pubSelect("led",  "Grow Light Mode", "led_mode");
}

void publishState() {
  char b[900];
  buildJson(b, sizeof b);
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
  if (!server.authenticate("admin", OTA_PASS)) { server.requestAuthentication(); return false; }
  return true;
}

void setupWeb() {
  server.on("/", HTTP_GET, []() { server.send_P(200, "text/html; charset=utf-8", APP_HTML); });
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
    char b[900]; buildJson(b, sizeof b);
    server.sendHeader("Access-Control-Allow-Origin", "*");
    server.send(200, "application/json", b);
  });
  // Read settings (no args) or change them: /api/control?mist=on&led_color=%23ff0000
  server.on("/api/control", HTTP_GET, []() {
    bool changed = false;
    for (int i = 0; i < server.args(); i++)
      if (setKV(server.argName(i), server.arg(i))) changed = true;
    if (changed) applyCfgChange();
    char b[640]; cfgJson(b, sizeof b);
    server.sendHeader("Access-Control-Allow-Origin", "*");
    server.send(200, "application/json", b);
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
      if (!server.authenticate("admin", OTA_PASS)) return;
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
  ArduinoOTA.setPassword(OTA_PASS);
  ArduinoOTA.onStart([]() { otaActive = true; drawOta(0, 0); });
  ArduinoOTA.onProgress([](unsigned p, unsigned t) { drawOta(t ? p * 100 / t : 0, 0); });
  ArduinoOTA.onEnd([]() { drawOta(100, 0); });
  ArduinoOTA.onError([](ota_error_t e) { otaActive = false; Serial.printf("OTA error %u\n", e); });
  ArduinoOTA.begin();   // also starts mDNS as plantstation.local
  MDNS.addService("http", "tcp", 80);
}

void startServices() {
  servicesStarted = true;
  configTzTime(TZ_INFO, "pool.ntp.org", "time.google.com");
  setupOta();
  setupWeb();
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

// ---------- BOOT button: hold 5 s to forget Wi-Fi ----------
bool bootButtonTick() {
  static uint32_t pressedAt = 0;
  if (digitalRead(PIN_BOOT) == LOW) {
    if (!pressedAt) pressedAt = millis();
    uint32_t held = millis() - pressedAt;
    if (held > 1000) {
      char b[24];
      int left = 5 - (int)(held / 1000);
      if (left <= 0) {
        showMsg("Wi-Fi reset", "Forgetting network...", "Rebooting");
        wm.resetSettings();
        delay(1500);
        ESP.restart();
      }
      snprintf(b, sizeof b, "Keep holding: %d s", left);
      showMsg("Reset Wi-Fi?", b, "Release to cancel");
      return true;
    }
  } else {
    pressedAt = 0;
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
  loadCfg();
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
  mqtt.setBufferSize(1024);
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
  }
  automationTick();
  histTick();
  if (now - lastLog >= 2000) {
    lastLog = now;
    char b[900]; buildJson(b, sizeof b);
    Serial.println(b);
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
