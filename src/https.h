// SoundMind Plant Station - HTTPS on the board itself (no internet, no outside certificate authority)
//
// The board makes its own small certificate authority (CA) once and keeps it in flash. The CA may
// only vouch for plantstation.local and home-network addresses (X.509 name constraints), so even a
// copied CA key couldn't be used to fake other websites. The HTTPS certificate is signed by that CA
// and renewed by the board (valid about 2 years, as Apple requires).
//
// Trust the station once by installing /ca.crt (browsers, phones) or pointing an MCP client at
// /ca.pem (NODE_EXTRA_CA_CERTS for Claude Code, PLANT_MCP_CA for tools/mcp_bridge.py). Without
// that, browsers show a warning you can click through; MCP clients refuse to connect.
//
// Every secure request is passed, inside the board, to the normal web server on port 80, so all
// pages, the admin login, the MCP link and firmware updates work the same over HTTPS.
// Plain HTTP stays on for Home Assistant and older devices.
//
// Included from main.cpp; uses its globals (prefs, HOSTNAME, devId).
#pragma once
#include <esp_https_server.h>
#include "mbedtls/pk.h"
#include "mbedtls/ecp.h"
#include "mbedtls/ctr_drbg.h"
#include "mbedtls/entropy.h"
#include "mbedtls/x509_crt.h"
#include "mbedtls/oid.h"
#include "mbedtls/sha256.h"
#include "mbedtls/base64.h"

#define TLS_VERSION     2                    // bump to make every board issue a new certificate
#define LEAF_DAYS       800                  // Apple accepts at most 825 days
#define RENEW_BEFORE_S  (30L * 86400)

String   tlsCert, tlsKey, tlsChain, caCert;
char     caFingerprint[100] = "";
uint32_t tlsValidTo = 0;                     // unix time the HTTPS certificate expires (0 = unknown)
httpd_handle_t httpsServer = nullptr;
char     httpsErr[48] = "";

struct TlsRng {                              // random numbers for key generation
  mbedtls_entropy_context ent; mbedtls_ctr_drbg_context drbg; bool ok;
  TlsRng() {
    mbedtls_entropy_init(&ent); mbedtls_ctr_drbg_init(&drbg);
    ok = !mbedtls_ctr_drbg_seed(&drbg, mbedtls_entropy_func, &ent, (const unsigned char *)"plantstation-tls", 16);
  }
  ~TlsRng() { mbedtls_ctr_drbg_free(&drbg); mbedtls_entropy_free(&ent); }
};

static String caSubject() { return String("CN=SoundMind Plant Station ") + devId + " local CA,O=SoundMind Plant Station"; }

static void tlsTime(char *out, time_t t) { struct tm g; gmtime_r(&t, &g); strftime(out, 15, "%Y%m%d%H%M%S", &g); }

// Common certificate fields; returns 0 when fine
static int certBasics(mbedtls_x509write_cert &crt, TlsRng &r, mbedtls_mpi &serial) {
  mbedtls_x509write_crt_set_version(&crt, MBEDTLS_X509_CRT_VERSION_3);
  mbedtls_x509write_crt_set_md_alg(&crt, MBEDTLS_MD_SHA256);
  int e = mbedtls_mpi_fill_random(&serial, 16, mbedtls_ctr_drbg_random, &r.drbg);
  if (!e) e = mbedtls_mpi_set_bit(&serial, 127, 0);   // keep it positive and 16 bytes or less
  if (!e) e = mbedtls_x509write_crt_set_serial(&crt, &serial);
  return e;
}

// The station's own CA. Name constraints: only plantstation.local and private IPv4 ranges.
static bool makeCA(TlsRng &r, String &caKeyPem) {
  bool ok = false;
  mbedtls_pk_context key;     mbedtls_pk_init(&key);
  mbedtls_x509write_cert crt; mbedtls_x509write_crt_init(&crt);
  mbedtls_mpi serial;         mbedtls_mpi_init(&serial);
  static unsigned char buf[1600];
  String subj = caSubject();
  do {
    if (!r.ok || mbedtls_pk_setup(&key, mbedtls_pk_info_from_type(MBEDTLS_PK_ECKEY))) break;
    if (mbedtls_ecp_gen_key(MBEDTLS_ECP_DP_SECP256R1, mbedtls_pk_ec(key), mbedtls_ctr_drbg_random, &r.drbg)) break;
    if (certBasics(crt, r, serial)) break;
    mbedtls_x509write_crt_set_subject_key(&crt, &key);
    mbedtls_x509write_crt_set_issuer_key(&crt, &key);
    if (mbedtls_x509write_crt_set_subject_name(&crt, subj.c_str())) break;
    if (mbedtls_x509write_crt_set_issuer_name(&crt, subj.c_str())) break;
    if (mbedtls_x509write_crt_set_validity(&crt, "20250101000000", "20451231235959")) break;
    if (mbedtls_x509write_crt_set_basic_constraints(&crt, 1, 0)) break;      // CA, may sign end certificates only
    if (mbedtls_x509write_crt_set_key_usage(&crt, MBEDTLS_X509_KU_KEY_CERT_SIGN | MBEDTLS_X509_KU_CRL_SIGN)) break;
    if (mbedtls_x509write_crt_set_subject_key_identifier(&crt)) break;
    // nameConstraints (2.5.29.30), critical: permitted DNS plantstation.local, IP 10/8, 172.16/12, 192.168/16
    const char *dns = HOSTNAME ".local";
    size_t n = strlen(dns);
    static const unsigned char nets[3][8] = { {10,0,0,0, 255,0,0,0}, {172,16,0,0, 255,240,0,0}, {192,168,0,0, 255,255,0,0} };
    unsigned char sub[96]; size_t s = 0;
    sub[s++] = 0x30; sub[s++] = (unsigned char)(2 + n); sub[s++] = 0x82; sub[s++] = (unsigned char)n;
    memcpy(sub + s, dns, n); s += n;
    for (auto &net : nets) { sub[s++] = 0x30; sub[s++] = 10; sub[s++] = 0x87; sub[s++] = 8; memcpy(sub + s, net, 8); s += 8; }
    unsigned char nc[110]; size_t c = 0;
    nc[c++] = 0x30; nc[c++] = (unsigned char)(2 + s); nc[c++] = 0xA0; nc[c++] = (unsigned char)s;
    memcpy(nc + c, sub, s); c += s;
    if (mbedtls_x509write_crt_set_extension(&crt, MBEDTLS_OID_NAME_CONSTRAINTS,
                                            MBEDTLS_OID_SIZE(MBEDTLS_OID_NAME_CONSTRAINTS), 1, nc, c)) break;
    if (mbedtls_x509write_crt_pem(&crt, buf, sizeof buf, mbedtls_ctr_drbg_random, &r.drbg)) break;
    caCert = (const char *)buf;
    if (mbedtls_pk_write_key_pem(&key, buf, sizeof buf)) break;
    caKeyPem = (const char *)buf;
    ok = true;
  } while (0);
  mbedtls_mpi_free(&serial); mbedtls_x509write_crt_free(&crt); mbedtls_pk_free(&key);
  memset(buf, 0, sizeof buf);
  if (ok) { prefs.putString("caCrt", caCert); prefs.putString("caKey", caKeyPem); Serial.println("HTTPS: made the station's CA"); }
  return ok;
}

// HTTPS certificate for plantstation.local + the board's IP, signed by the station's CA
static bool makeLeaf(TlsRng &r, IPAddress ip, const String &caKeyPem) {
  bool ok = false;
  mbedtls_pk_context key;     mbedtls_pk_init(&key);
  mbedtls_pk_context ca;      mbedtls_pk_init(&ca);
  mbedtls_x509write_cert crt; mbedtls_x509write_crt_init(&crt);
  mbedtls_mpi serial;         mbedtls_mpi_init(&serial);
  static unsigned char buf[1600];
  time_t now = time(nullptr);
  bool clock = now > 1700000000;
  char from[16], to[16];
  time_t t0 = clock ? now - 86400 : 1735689600;     // known clock: yesterday; else 2025-01-01
  time_t t1 = t0 + (time_t)LEAF_DAYS * 86400;
  tlsTime(from, t0); tlsTime(to, t1);
  do {
    if (!r.ok || mbedtls_pk_parse_key(&ca, (const unsigned char *)caKeyPem.c_str(), caKeyPem.length() + 1, nullptr, 0)) break;
    if (mbedtls_pk_setup(&key, mbedtls_pk_info_from_type(MBEDTLS_PK_ECKEY))) break;
    if (mbedtls_ecp_gen_key(MBEDTLS_ECP_DP_SECP256R1, mbedtls_pk_ec(key), mbedtls_ctr_drbg_random, &r.drbg)) break;
    if (certBasics(crt, r, serial)) break;
    mbedtls_x509write_crt_set_subject_key(&crt, &key);
    mbedtls_x509write_crt_set_issuer_key(&crt, &ca);
    if (mbedtls_x509write_crt_set_subject_name(&crt, "CN=" HOSTNAME ".local,O=SoundMind Plant Station")) break;
    if (mbedtls_x509write_crt_set_issuer_name(&crt, caSubject().c_str())) break;
    if (mbedtls_x509write_crt_set_validity(&crt, from, to)) break;
    if (mbedtls_x509write_crt_set_basic_constraints(&crt, 0, -1)) break;
    if (mbedtls_x509write_crt_set_key_usage(&crt, MBEDTLS_X509_KU_DIGITAL_SIGNATURE)) break;
    if (mbedtls_x509write_crt_set_subject_key_identifier(&crt)) break;
    if (mbedtls_x509write_crt_set_authority_key_identifier(&crt)) break;
    // extKeyUsage serverAuth (needed by Apple)
    static const unsigned char eku[] = { 0x30, 0x0A, 0x06, 0x08, 0x2B, 0x06, 0x01, 0x05, 0x05, 0x07, 0x03, 0x01 };
    if (mbedtls_x509write_crt_set_extension(&crt, MBEDTLS_OID_EXTENDED_KEY_USAGE,
                                            MBEDTLS_OID_SIZE(MBEDTLS_OID_EXTENDED_KEY_USAGE), 0, eku, sizeof eku)) break;
    // subjectAltName: DNS plantstation.local + the IP address
    const char *dns = HOSTNAME ".local";
    size_t n = strlen(dns);
    unsigned char san[64]; size_t i = 0;
    san[i++] = 0x30; san[i++] = (unsigned char)(2 + n + 6);
    san[i++] = 0x82; san[i++] = (unsigned char)n; memcpy(san + i, dns, n); i += n;
    san[i++] = 0x87; san[i++] = 4; for (int b = 0; b < 4; b++) san[i++] = ip[b];
    if (mbedtls_x509write_crt_set_extension(&crt, MBEDTLS_OID_SUBJECT_ALT_NAME,
                                            MBEDTLS_OID_SIZE(MBEDTLS_OID_SUBJECT_ALT_NAME), 0, san, i)) break;
    if (mbedtls_x509write_crt_pem(&crt, buf, sizeof buf, mbedtls_ctr_drbg_random, &r.drbg)) break;
    tlsCert = (const char *)buf;
    if (mbedtls_pk_write_key_pem(&key, buf, sizeof buf)) break;
    tlsKey = (const char *)buf;
    ok = true;
  } while (0);
  mbedtls_mpi_free(&serial); mbedtls_x509write_crt_free(&crt); mbedtls_pk_free(&key); mbedtls_pk_free(&ca);
  memset(buf, 0, sizeof buf);
  if (ok) {
    tlsValidTo = clock ? (uint32_t)t1 : 0;   // unknown clock: renew once the clock is known
    prefs.putString("tlsCrt", tlsCert); prefs.putString("tlsKey", tlsKey); prefs.putString("tlsIp", ip.toString());
    prefs.putUInt("tlsTo", tlsValidTo); prefs.putUChar("tlsVer", TLS_VERSION);
    Serial.printf("HTTPS: new certificate, valid %s to %s\n", from, to);
  }
  return ok;
}

// The CA certificate as DER (for /ca.crt). Decoded straight from the PEM text: mbedTLS 2.x can't
// parse the (critical) name-constraints extension, though browsers and OpenSSL handle it fine.
bool caDer(std::vector<uint8_t> &out) {
  int a = caCert.indexOf("-----BEGIN CERTIFICATE-----"), b = caCert.indexOf("-----END CERTIFICATE-----");
  if (a < 0 || b < 0) return false;
  String body = caCert.substring(a + 27, b);
  String b64;
  for (char ch : body) if (ch != '\n' && ch != '\r' && ch != ' ') b64 += ch;
  size_t n = 0;
  out.resize(b64.length());
  if (mbedtls_base64_decode(out.data(), out.size(), &n, (const unsigned char *)b64.c_str(), b64.length())) return false;
  out.resize(n);
  return n > 0;
}

static void computeFingerprint() {
  std::vector<uint8_t> der;
  caFingerprint[0] = 0;
  if (!caDer(der)) return;
  unsigned char h[32];
  mbedtls_sha256_ret(der.data(), der.size(), h, 0);
  char *p = caFingerprint;
  for (int i = 0; i < 32; i++) p += sprintf(p, i ? ":%02X" : "%02X", h[i]);
}

// Make sure the CA exists and the HTTPS certificate is current. Returns true if a new certificate was made.
static bool ensureCerts(bool &failed) {
  failed = false;
  IPAddress ip = WiFi.localIP();
  caCert = prefs.getString("caCrt", "");
  String caKeyPem = prefs.getString("caKey", "");
  TlsRng r;
  if (!caCert.length() || !caKeyPem.length()) {
    if (!makeCA(r, caKeyPem)) { failed = true; return false; }
    prefs.remove("tlsCrt");                      // a new CA needs a new HTTPS certificate
  }
  computeFingerprint();
  tlsCert = prefs.getString("tlsCrt", "");
  tlsKey  = prefs.getString("tlsKey", "");
  tlsValidTo = prefs.getUInt("tlsTo", 0);
  time_t now = time(nullptr);
  bool clock = now > 1700000000;
  bool need = !tlsCert.length() || !tlsKey.length() || prefs.getString("tlsIp", "") != ip.toString() ||
              prefs.getUChar("tlsVer", 0) != TLS_VERSION ||
              (clock && (!tlsValidTo || now > (time_t)tlsValidTo - RENEW_BEFORE_S));
  if (!need) { tlsChain = tlsCert; return false; }
  if (!makeLeaf(r, ip, caKeyPem)) { failed = true; return false; }
  tlsChain = tlsCert;                            // just the server certificate: clients already hold the CA
  return true;
}

// ---------- idle secure connections ----------
// Each open TLS connection holds about 40 KB of memory, and browsers keep spare connections open.
// Every secure connection gets a small tracker (freed with the connection); loop() closes the ones
// idle for over HTTPS_IDLE_MS, so the 3 slots stay free for the app and MCP clients.
#define HTTPS_IDLE_MS 10000
struct TlsSess { int fd; volatile uint32_t last; };
static TlsSess *tlsSess[8];
static portMUX_TYPE tlsSessMux = portMUX_INITIALIZER_UNLOCKED;

static void tlsSessFree(void *p) {
  portENTER_CRITICAL(&tlsSessMux);
  for (auto &s : tlsSess) if (s == p) s = nullptr;
  portEXIT_CRITICAL(&tlsSessMux);
  free(p);
}

static void tlsSessTouch(httpd_req_t *req) {
  TlsSess *s = (TlsSess *)req->sess_ctx;
  if (!s) {
    s = (TlsSess *)malloc(sizeof(TlsSess));
    if (!s) return;
    s->fd = httpd_req_to_sockfd(req);
    portENTER_CRITICAL(&tlsSessMux);
    bool placed = false;
    for (auto &slot : tlsSess) if (!slot) { slot = s; placed = true; break; }
    portEXIT_CRITICAL(&tlsSessMux);
    if (!placed) { free(s); return; }
    req->sess_ctx = s;
    req->free_ctx = tlsSessFree;
  }
  s->last = millis();
}

// From loop() every couple of seconds
void httpsIdleClose() {
  if (!httpsServer) return;
  int fds[8], k = 0;
  uint32_t now = millis();
  portENTER_CRITICAL(&tlsSessMux);
  for (auto s : tlsSess) if (s && now - s->last > HTTPS_IDLE_MS) fds[k++] = s->fd;
  portEXIT_CRITICAL(&tlsSessMux);
  for (int i = 0; i < k; i++) httpd_sess_trigger_close(httpsServer, fds[i]);
}

// Read one line, pausing while waiting. (Stream::readStringUntil spins without pausing; at this task's
// priority that would starve the main loop, which is the one that has to answer.)
static bool readLine(WiFiClient &c, String &out, uint32_t timeoutMs) {
  out = "";
  uint32_t t0 = millis();
  while (millis() - t0 < timeoutMs) {
    while (c.available()) {
      char ch = c.read();
      if (ch == '\n') return true;
      if (ch != '\r' && out.length() < 512) out += ch;
    }
    if (!c.connected()) return out.length() > 0;
    delay(2);
  }
  return false;
}

// Pass one secure request to the normal web server inside the board, and its answer back.
static esp_err_t httpsProxy(httpd_req_t *req) {
  tlsSessTouch(req);
  const char *m =req->method == HTTP_POST ? "POST" : req->method == HTTP_OPTIONS ? "OPTIONS" : "GET";
  WiFiClient c;
  if (!c.connect(IPAddress(127, 0, 0, 1), 80, 3000)) {
    httpd_resp_send_err(req, HTTPD_500_INTERNAL_SERVER_ERROR, "web server busy");
    return ESP_OK;
  }
  c.setTimeout(30);
  String head = String(m) + " " + req->uri + " HTTP/1.0\r\nHost: " HOSTNAME ".local\r\nConnection: close\r\nX-Forwarded-Proto: https\r\n";
  static const char *fwd[] = { "Authorization", "Content-Type", "Accept", "Mcp-Session-Id", "MCP-Protocol-Version" };
  char hv[200];
  for (const char *h : fwd)
    if (httpd_req_get_hdr_value_len(req, h) > 0 && httpd_req_get_hdr_value_len(req, h) < sizeof hv &&
        httpd_req_get_hdr_value_str(req, h, hv, sizeof hv) == ESP_OK) head += String(h) + ": " + hv + "\r\n";
  if (req->content_len) head += "Content-Length: " + String(req->content_len) + "\r\n";
  head += "\r\n";
  c.write((const uint8_t *)head.c_str(), head.length());

  char buf[1024];
  size_t left = req->content_len;           // stream the body (firmware uploads are over 1 MB)
  while (left) {
    int r = httpd_req_recv(req, buf, left < sizeof buf ? left : sizeof buf);
    if (r == HTTPD_SOCK_ERR_TIMEOUT) continue;
    if (r <= 0) { c.stop(); return ESP_FAIL; }
    c.write((const uint8_t *)buf, r);
    left -= r;
  }

  // status line + the headers worth passing on
  String line;
  readLine(c, line, 30000);
  int sp = line.indexOf(' ');
  if (sp < 0) { c.stop(); httpd_resp_send_err(req, HTTPD_500_INTERNAL_SERVER_ERROR, "no answer"); return ESP_OK; }
  char status[32], ctype[64] = "", wwwAuth[96] = "", location[96] = "", cache[48] = "", allow[32] = "", acao[8] = "";
  strlcpy(status, line.substring(sp + 1).c_str(), sizeof status);
  for (char *p = status; *p; p++) if (*p == '\r') *p = 0;
  long clen = -1;
  for (;;) {
    String h;
    if (!readLine(c, h, 5000)) break;
    h.trim();
    if (!h.length()) break;
    int colon = h.indexOf(':');
    if (colon < 0) continue;
    String k = h.substring(0, colon), v = h.substring(colon + 1);
    k.toLowerCase(); v.trim();
    if      (k == "content-type")                strlcpy(ctype, v.c_str(), sizeof ctype);
    else if (k == "www-authenticate")            strlcpy(wwwAuth, v.c_str(), sizeof wwwAuth);
    else if (k == "location")                    strlcpy(location, v.c_str(), sizeof location);
    else if (k == "cache-control")               strlcpy(cache, v.c_str(), sizeof cache);
    else if (k == "allow")                       strlcpy(allow, v.c_str(), sizeof allow);
    else if (k == "access-control-allow-origin") strlcpy(acao, v.c_str(), sizeof acao);
    else if (k == "content-length")              clen = v.toInt();
  }
  httpd_resp_set_status(req, status);
  if (*ctype)    httpd_resp_set_type(req, ctype);
  if (*wwwAuth)  httpd_resp_set_hdr(req, "WWW-Authenticate", wwwAuth);
  if (*location) httpd_resp_set_hdr(req, "Location", location);
  if (*cache)    httpd_resp_set_hdr(req, "Cache-Control", cache);
  if (*allow)    httpd_resp_set_hdr(req, "Allow", allow);
  if (*acao)     httpd_resp_set_hdr(req, "Access-Control-Allow-Origin", acao);
  if (clen == 0) { c.stop(); httpd_resp_send(req, nullptr, 0); return ESP_OK; }

  uint32_t t0 = millis();
  long got = 0;
  while (millis() - t0 < 30000) {
    int n = c.read((uint8_t *)buf, sizeof buf);
    if (n > 0) {
      if (httpd_resp_send_chunk(req, buf, n) != ESP_OK) break;
      got += n; t0 = millis();
      if (clen > 0 && got >= clen) break;
    } else if (!c.connected()) break;
    else delay(2);
  }
  c.stop();
  httpd_resp_send_chunk(req, nullptr, 0);
  tlsSessTouch(req);                      // a long answer counts as activity too
  return ESP_OK;
}

void startHttps() {
  IPAddress ip = WiFi.localIP();
  bool failed;
  ensureCerts(failed);
  if (failed) { strlcpy(httpsErr, "couldn't make a certificate", sizeof httpsErr); Serial.println("HTTPS: certificate failed"); return; }
  httpd_ssl_config_t conf = HTTPD_SSL_CONFIG_DEFAULT();
  conf.cacert_pem = (const uint8_t *)tlsChain.c_str(); conf.cacert_len = tlsChain.length() + 1;
  conf.prvtkey_pem = (const uint8_t *)tlsKey.c_str();  conf.prvtkey_len = tlsKey.length() + 1;
  conf.httpd.uri_match_fn = httpd_uri_match_wildcard;
  conf.httpd.max_open_sockets = 2;        // each needs ~40 KB incl. two unbroken 16 KB blocks; the oldest is closed for a newcomer
  conf.httpd.lru_purge_enable = true;
  conf.httpd.stack_size = 8192;
  conf.httpd.max_uri_handlers = 4;
  conf.httpd.recv_wait_timeout = 15;
  conf.httpd.send_wait_timeout = 15;
  esp_err_t e = httpd_ssl_start(&httpsServer, &conf);
  if (e != ESP_OK) { snprintf(httpsErr, sizeof httpsErr, "start failed (%d)", (int)e); Serial.printf("HTTPS: %s\n", httpsErr); return; }
  httpd_method_t methods[] = { HTTP_GET, HTTP_POST, HTTP_OPTIONS };
  for (httpd_method_t mt : methods) {
    httpd_uri_t u = {};
    u.uri = "/*"; u.method = mt; u.handler = httpsProxy; u.user_ctx = nullptr;
    httpd_register_uri_handler(httpsServer, &u);
  }
  httpsOnFlag = true;
  Serial.printf("HTTPS: https://%s.local and https://%s\n", HOSTNAME, ip.toString().c_str());
}

// Once a minute from loop(): renew the HTTPS certificate when it was made without a clock or is
// about to expire, then restart the secure server with it. Tries at most once an hour.
void httpsMaintain() {
  static uint32_t lastTry = 0;
  if (!httpsOnFlag || (lastTry && millis() - lastTry < 3600000UL)) return;
  time_t now = time(nullptr);
  if (now < 1700000000 || (tlsValidTo && now < (time_t)tlsValidTo - RENEW_BEFORE_S)) return;
  lastTry = millis() ? millis() : 1;
  bool failed;
  if (!ensureCerts(failed) || failed) return;
  httpd_ssl_stop(httpsServer);
  httpsServer = nullptr; httpsOnFlag = false;
  startHttps();
}
