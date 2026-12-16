#include <Preferences.h>
#include <mbedtls/sha256.h>
#include <string.h>
#include "settings.h"

#define CFG_MAGIC   0x43525346UL // "CRSF"
#define CFG_VERSION 3
#define NVS_NS      "crsf"

Settings S;

static void hashPassword(const char *pw, uint8_t out[32]) {
  static const char salt[] = "crsf-bridge:";
  mbedtls_sha256_context ctx;
  mbedtls_sha256_init(&ctx);
  mbedtls_sha256_starts_ret(&ctx, 0);
  mbedtls_sha256_update_ret(&ctx, (const unsigned char *)salt, sizeof(salt) - 1);
  mbedtls_sha256_update_ret(&ctx, (const unsigned char *)pw, strlen(pw));
  mbedtls_sha256_finish_ret(&ctx, out);
  mbedtls_sha256_free(&ctx);
}

const char *boardLetter() {
  return BOARD_ROLE ? "B" : "A";
}

void settingsDefaults() {
  memset(&S, 0, sizeof(S));
  S.magic = CFG_MAGIC;
  S.version = CFG_VERSION;
  // Factory network: static, board A = 192.168.10.10, board B = 192.168.10.11.
  S.netMode = NET_STATIC;
  S.ip = (uint32_t)IPAddress(192, 168, 10, BOARD_ROLE ? 11 : 10);
  S.mask = (uint32_t)IPAddress(255, 255, 255, 0);
  S.gw = (uint32_t)IPAddress(192, 168, 10, 1);
  S.linkProto = LINK_UDP;
  S.tcpServer = 1;
  S.theme = THEME_DARK;
  S.reserved = 1; // bit 0 = inverted CRSF line: ExpressLRS half-duplex handset starts inverted
  S.baud = 400000;
  S.localPort = 4210;
  S.peerPort = 4210;
  hashPassword("1234", S.passHash);
}

void settingsLoad() {
  settingsDefaults();
  Preferences p;
  if (!p.begin(NVS_NS, true)) return;
  Settings tmp;
  bool ok = p.getBytesLength("cfg") == sizeof(tmp) &&
            p.getBytes("cfg", &tmp, sizeof(tmp)) == sizeof(tmp) &&
            tmp.magic == CFG_MAGIC && tmp.version == CFG_VERSION;
  p.end();
  if (ok) S = tmp;
}

void settingsSave() {
  Preferences p;
  if (!p.begin(NVS_NS, false)) return;
  p.putBytes("cfg", &S, sizeof(S));
  p.end();
}

void settingsFactoryReset() {
  Preferences p;
  if (p.begin(NVS_NS, false)) {
    p.clear();
    p.end();
  }
  settingsDefaults();
}

bool passwordCheck(const String &pw) {
  uint8_t h[32];
  hashPassword(pw.c_str(), h);
  uint8_t diff = 0;
  for (int i = 0; i < 32; i++) diff |= h[i] ^ S.passHash[i];
  return diff == 0;
}

void passwordSet(const String &pw) {
  hashPassword(pw.c_str(), S.passHash);
}

String ipToString(uint32_t ip) {
  IPAddress a(ip);
  return String(a[0]) + "." + a[1] + "." + a[2] + "." + a[3];
}

bool parseIp(const String &str, uint32_t &out) {
  String s = str;
  s.trim();
  unsigned a, b, c, d;
  int n = 0;
  if (sscanf(s.c_str(), "%u.%u.%u.%u%n", &a, &b, &c, &d, &n) != 4) return false;
  if (s.length() != n || a > 255 || b > 255 || c > 255 || d > 255) return false;
  out = (uint32_t)IPAddress(a, b, c, d);
  return true;
}

String macToString(const uint8_t *m) {
  char b[18];
  snprintf(b, sizeof(b), "%02X:%02X:%02X:%02X:%02X:%02X", m[0], m[1], m[2], m[3], m[4], m[5]);
  return String(b);
}

// Empty string = factory MAC (all zero).
bool parseMac(const String &str, uint8_t *m) {
  String s = str;
  s.trim();
  s.replace("-", ":");
  if (s.length() == 0) {
    memset(m, 0, 6);
    return true;
  }
  unsigned v[6];
  int n = 0;
  if (sscanf(s.c_str(), "%x:%x:%x:%x:%x:%x%n", &v[0], &v[1], &v[2], &v[3], &v[4], &v[5], &n) != 6) return false;
  if (s.length() != n) return false;
  for (int i = 0; i < 6; i++) {
    if (v[i] > 255) return false;
    m[i] = (uint8_t)v[i];
  }
  if (m[0] & 1) return false; // multicast/broadcast is not a valid unicast MAC
  return true;
}
