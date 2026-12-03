// SoundMind Plant Station - HTTPS on the board itself (no internet, no outside certificate authority)
//
// On first start the board makes its own certificate (EC P-256, for plantstation.local and its IP)
// and keeps it in flash. It then serves https://plantstation.local on port 443. Every secure request
// is passed, inside the board, to the normal web server on port 80, so all pages, the admin login,
// the MCP link and firmware updates work the same over HTTPS.
//
// Browsers don't know this home-made certificate, so the first visit shows a warning; choose
// "Advanced, continue" once per phone. Plain HTTP stays on for Home Assistant and MCP clients.
//
// Included from main.cpp; uses its globals (prefs, HOSTNAME).
#pragma once
#include <esp_https_server.h>
#include "mbedtls/pk.h"
#include "mbedtls/ecp.h"
#include "mbedtls/ctr_drbg.h"
#include "mbedtls/entropy.h"
#include "mbedtls/x509_crt.h"
#include "mbedtls/oid.h"

String   tlsCert, tlsKey;
httpd_handle_t httpsServer = nullptr;
char     httpsErr[48] = "";

// Self-signed certificate for plantstation.local and the board's IP. Returns true on success.
bool makeCert(IPAddress ip) {
  bool ok = false;
  mbedtls_pk_context key;         mbedtls_pk_init(&key);
  mbedtls_entropy_context ent;    mbedtls_entropy_init(&ent);
  mbedtls_ctr_drbg_context drbg;  mbedtls_ctr_drbg_init(&drbg);
  mbedtls_x509write_cert crt;     mbedtls_x509write_crt_init(&crt);
  mbedtls_mpi serial;             mbedtls_mpi_init(&serial);
  static unsigned char buf[1600];
  const char *pers = "plantstation-tls";
  const char *subj = "CN=" HOSTNAME ".local,O=SoundMind Plant Station";
  do {
    if (mbedtls_ctr_drbg_seed(&drbg, mbedtls_entropy_func, &ent, (const unsigned char *)pers, strlen(pers))) break;
    if (mbedtls_pk_setup(&key, mbedtls_pk_info_from_type(MBEDTLS_PK_ECKEY))) break;
    if (mbedtls_ecp_gen_key(MBEDTLS_ECP_DP_SECP256R1, mbedtls_pk_ec(key), mbedtls_ctr_drbg_random, &drbg)) break;
    mbedtls_x509write_crt_set_version(&crt, MBEDTLS_X509_CRT_VERSION_3);
    mbedtls_x509write_crt_set_md_alg(&crt, MBEDTLS_MD_SHA256);
    mbedtls_x509write_crt_set_subject_key(&crt, &key);
    mbedtls_x509write_crt_set_issuer_key(&crt, &key);
    if (mbedtls_x509write_crt_set_subject_name(&crt, subj)) break;
    if (mbedtls_x509write_crt_set_issuer_name(&crt, subj)) break;
    if (mbedtls_mpi_fill_random(&serial, 16, mbedtls_ctr_drbg_random, &drbg)) break;
    if (mbedtls_x509write_crt_set_serial(&crt, &serial)) break;
    if (mbedtls_x509write_crt_set_validity(&crt, "20250101000000", "20491231235959")) break;
    if (mbedtls_x509write_crt_set_basic_constraints(&crt, 0, -1)) break;
    // subjectAltName: DNS plantstation.local + IP address (mbedTLS 2.x has no helper, so DER by hand)
    const char *dns = HOSTNAME ".local";
    size_t n = strlen(dns);
    unsigned char san[64];
    size_t i = 0;
    san[i++] = 0x30; san[i++] = (unsigned char)(2 + n + 6);   // SEQUENCE
    san[i++] = 0x82; san[i++] = (unsigned char)n;             // [2] dNSName
    memcpy(san + i, dns, n); i += n;
    san[i++] = 0x87; san[i++] = 4;                            // [7] iPAddress
    for (int b = 0; b < 4; b++) san[i++] = ip[b];
    if (mbedtls_x509write_crt_set_extension(&crt, MBEDTLS_OID_SUBJECT_ALT_NAME,
                                            MBEDTLS_OID_SIZE(MBEDTLS_OID_SUBJECT_ALT_NAME), 0, san, i)) break;
    if (mbedtls_x509write_crt_pem(&crt, buf, sizeof buf, mbedtls_ctr_drbg_random, &drbg)) break;
    tlsCert = (const char *)buf;
    if (mbedtls_pk_write_key_pem(&key, buf, sizeof buf)) break;
    tlsKey = (const char *)buf;
    ok = true;
  } while (0);
  mbedtls_mpi_free(&serial);
  mbedtls_x509write_crt_free(&crt);
  mbedtls_ctr_drbg_free(&drbg);
  mbedtls_entropy_free(&ent);
  mbedtls_pk_free(&key);
  memset(buf, 0, sizeof buf);
  if (ok) {
    prefs.putString("tlsCrt", tlsCert); prefs.putString("tlsKey", tlsKey); prefs.putString("tlsIp", ip.toString());
    Serial.println("HTTPS: made a new certificate");
  }
  return ok;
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
  const char *m = req->method == HTTP_POST ? "POST" : req->method == HTTP_OPTIONS ? "OPTIONS" : "GET";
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
  return ESP_OK;
}

void startHttps() {
  IPAddress ip = WiFi.localIP();
  tlsCert = prefs.getString("tlsCrt", "");
  tlsKey  = prefs.getString("tlsKey", "");
  if (!tlsCert.length() || !tlsKey.length() || prefs.getString("tlsIp", "") != ip.toString()) {
    if (!makeCert(ip)) { strlcpy(httpsErr, "couldn't make a certificate", sizeof httpsErr); Serial.println("HTTPS: certificate failed"); return; }
  }
  httpd_ssl_config_t conf = HTTPD_SSL_CONFIG_DEFAULT();
  conf.cacert_pem = (const uint8_t *)tlsCert.c_str();  conf.cacert_len = tlsCert.length() + 1;
  conf.prvtkey_pem = (const uint8_t *)tlsKey.c_str();  conf.prvtkey_len = tlsKey.length() + 1;
  conf.httpd.uri_match_fn = httpd_uri_match_wildcard;
  conf.httpd.max_open_sockets = 3;        // each secure connection needs about 40 KB of memory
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
