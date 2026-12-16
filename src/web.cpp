#include <Arduino.h>
#include <ETH.h>
#include <WebServer.h>
#include <esp_random.h>
#include <esp_system.h>
#include <string.h>

#include "config.h"
#include "settings.h"
#include "bridge.h"
#include "web_ui.h"
#include "web.h"

static WebServer server(80);
static volatile uint32_t rebootAt = 0;
String gFactoryMac;

// ---------- sessions ----------

struct Session {
  char token[33];
  uint32_t expires;
};
static Session sessions[4];

static void makeToken(char *out) {
  uint8_t r[16];
  esp_fill_random(r, sizeof(r));
  for (int i = 0; i < 16; i++) sprintf(out + i * 2, "%02x", r[i]);
  out[32] = 0;
}

static String cookieSid() {
  String c = server.header("Cookie");
  int i = c.indexOf("sid=");
  if (i < 0) return "";
  i += 4;
  int e = c.indexOf(';', i);
  return e < 0 ? c.substring(i) : c.substring(i, e);
}

static Session *findSession(const String &sid) {
  if (sid.length() != 32) return nullptr;
  uint32_t now = millis();
  for (auto &s : sessions) {
    if (s.token[0] && strcmp(s.token, sid.c_str()) == 0 && (int32_t)(now - s.expires) < 0) return &s;
  }
  return nullptr;
}

static bool isAuthed() {
  Session *s = findSession(cookieSid());
  if (!s) return false;
  s->expires = millis() + 8UL * 3600UL * 1000UL; // sliding 8 h
  return true;
}

static bool requireAuth() {
  if (isAuthed()) return true;
  // do not advertise the realm, just refuse
  server.send(401, "application/json", "{\"ok\":false,\"error\":\"unauthorized\"}");
  return false;
}

static void redirectTo(const char *to) {
  server.sendHeader("Location", to);
  server.send(302, "text/plain", "");
}

static void sendErr(int code, const String &e) {
  server.send(code, "application/json", String("{\"ok\":false,\"error\":\"") + e + "\"}");
}

static void scheduleReboot(uint32_t ms) {
  rebootAt = millis() + ms;
  if (!rebootAt) rebootAt = 1;
}

// ---------- pages ----------

static void handleRoot() {
  if (!isAuthed()) {
    redirectTo("/login");
    return;
  }
  server.sendHeader("Cache-Control", "no-store");
  server.send_P(200, "text/html; charset=utf-8", INDEX_HTML);
}

static void handleLoginGet() {
  if (isAuthed()) {
    redirectTo("/");
    return;
  }
  server.sendHeader("Cache-Control", "no-store");
  server.send_P(200, "text/html; charset=utf-8", LOGIN_HTML);
}

static void handleLoginPost() {
  String u = server.arg("u");
  String p = server.arg("p");
  if (u == "root" && passwordCheck(p)) {
    Session *slot = nullptr;
    for (auto &s : sessions) {
      if (!s.token[0] || (int32_t)(millis() - s.expires) >= 0) {
        slot = &s;
        break;
      }
    }
    if (!slot) slot = &sessions[0];
    makeToken(slot->token);
    slot->expires = millis() + 8UL * 3600UL * 1000UL;
    server.sendHeader("Set-Cookie", String("sid=") + slot->token + "; Path=/; HttpOnly; SameSite=Strict; Max-Age=28800");
    redirectTo("/");
    return;
  }
  delay(500);
  redirectTo("/login?err=1");
}

static void handleLogout() {
  Session *s = findSession(cookieSid());
  if (s) s->token[0] = 0;
  server.sendHeader("Set-Cookie", "sid=; Path=/; HttpOnly; SameSite=Strict; Max-Age=0");
  redirectTo("/login");
}

// ---------- API ----------

static void appendRates(String &j, const char *name, const HistSample *h, int n, int which) {
  j += '"'; j += name; j += "\":[";
  for (int i = 0; i < n; i++) {
    if (i) j += ',';
    uint32_t v = which == 0 ? h[i].netRx : which == 1 ? h[i].netTx : which == 2 ? h[i].lineRx : h[i].lineTx;
    j += v;
  }
  j += ']';
}

static void handleStatus() {
  if (!requireAuth()) return;

  BridgeSnapshot b;
  bridgeSnapshot(b);
  static HistSample h[HIST_N];
  int hn = bridgeHistory(h, HIST_N);

  uint32_t ip = (uint32_t)ETH.localIP();
  uint32_t mask = (uint32_t)ETH.subnetMask();
  uint32_t gw = (uint32_t)ETH.gatewayIP();

  String j;
  j.reserve(4500);
  j += "{\"uptime\":"; j += String(millis() / 1000UL);
  j += ",\"ethLink\":"; j += ETH.linkUp() ? "true" : "false";
  j += ",\"linkSpeed\":"; j += String(ETH.linkUp() ? ETH.linkSpeed() : 0);
  j += ",\"ip\":\""; j += ip ? ipToString(ip) : ""; j += "\"";
  j += ",\"mask\":\""; j += ip ? ipToString(mask) : ""; j += "\"";
  j += ",\"gw\":\""; j += gw ? ipToString(gw) : ""; j += "\"";
  j += ",\"mac\":\""; j += ETH.macAddress(); j += "\"";
  j += ",\"ipMode\":\""; j += S.netMode == NET_STATIC ? "static" : "dhcp"; j += "\"";
  j += ",\"baud\":"; j += String(b.activeBaud);
  j += ",\"baudSet\":"; j += String(S.baud);
  j += ",\"pin\":"; j += String(CRSF_PIN);
  j += ",\"board\":\""; j += boardLetter(); j += "\"";
  j += ",\"invert\":"; j += String(bridgeGetInvert() ? 1 : 0);
  j += ",\"invertSet\":"; j += String((S.reserved & 2) ? 2 : ((S.reserved & 1) ? 1 : 0));
  j += ",\"idleLevel\":"; j += String(b.idleLevel);
  j += ",\"sniffAgeMs\":"; j += String(b.sniffAgeMs);
  j += ",\"sniff\":\""; j += b.sniff; j += "\"";
  j += ",\"txAgeUs\":"; j += String(b.txAgeUs);
  j += ",\"defers\":"; j += String(b.defers);
  j += ",\"periodUs\":"; j += String(b.periodUs);
  j += ",\"txPeriodUs\":"; j += String(b.txPeriodUs);
  j += ",\"netPeriodUs\":"; j += String(b.netPeriodUs);
  j += ",\"proto\":\""; j += S.linkProto == LINK_TCP ? "tcp" : "udp"; j += "\"";
  j += ",\"role\":\""; j += S.tcpServer ? "server" : "client"; j += "\"";
  j += ",\"lp\":"; j += String(S.localPort);
  j += ",\"pp\":"; j += String(S.peerPort);
  j += ",\"state\":\""; j += b.state; j += "\"";
  j += ",\"connected\":"; j += b.connected ? "true" : "false";
  j += ",\"peerIp\":\""; j += b.peerIp ? ipToString(b.peerIp) : ""; j += "\"";
  j += ",\"peerPort\":"; j += String(b.peerPort);
  j += ",\"netRx\":"; j += String(b.netRx);
  j += ",\"netTx\":"; j += String(b.netTx);
  j += ",\"netRxPkts\":"; j += String(b.netRxPkts);
  j += ",\"netTxPkts\":"; j += String(b.netTxPkts);
  j += ",\"lineRx\":"; j += String(b.lineRx);
  j += ",\"lineTx\":"; j += String(b.lineTx);
  j += ",\"drops\":"; j += String(b.drops);
  j += ","; appendRates(j, "rateNetRx", h, hn, 0);
  j += ","; appendRates(j, "rateNetTx", h, hn, 1);
  j += ","; appendRates(j, "rateLineRx", h, hn, 2);
  j += ","; appendRates(j, "rateLineTx", h, hn, 3);
  j += ",\"freeHeap\":"; j += String(ESP.getFreeHeap());
  j += "}";
  server.send(200, "application/json", j);
}

static void handleSettingsGet() {
  if (!requireAuth()) return;

  String j;
  j.reserve(700);
  j += "{\"ipMode\":\""; j += S.netMode == NET_STATIC ? "static" : "dhcp"; j += "\"";
  j += ",\"ip\":\""; j += S.ip ? ipToString(S.ip) : ""; j += "\"";
  j += ",\"mask\":\""; j += S.mask ? ipToString(S.mask) : ""; j += "\"";
  j += ",\"gw\":\""; j += S.gw ? ipToString(S.gw) : ""; j += "\"";
  bool customMac = false;
  for (int i = 0; i < 6; i++) customMac |= S.mac[i] != 0;
  j += ",\"mac\":\""; j += customMac ? macToString(S.mac) : ""; j += "\"";
  j += ",\"macCurrent\":\""; j += ETH.macAddress(); j += "\"";
  j += ",\"macFactory\":\""; j += gFactoryMac; j += "\"";
  j += ",\"theme\":\""; j += S.theme == THEME_LIGHT ? "light" : S.theme == THEME_AUTO ? "auto" : "dark"; j += "\"";
  j += ",\"proto\":\""; j += S.linkProto == LINK_TCP ? "tcp" : "udp"; j += "\"";
  j += ",\"role\":\""; j += S.tcpServer ? "server" : "client"; j += "\"";
  j += ",\"lp\":"; j += String(S.localPort);
  j += ",\"pp\":"; j += String(S.peerPort);
  j += ",\"peerIp\":\""; j += S.peerIp ? ipToString(S.peerIp) : "0.0.0.0"; j += "\"";
  j += ",\"baud\":"; j += String(S.baud);
  j += ",\"pin\":"; j += String(CRSF_PIN);
  j += ",\"board\":\""; j += boardLetter(); j += "\"";
  j += ",\"invert\":"; j += String((S.reserved & 2) ? 2 : ((S.reserved & 1) ? 1 : 0));
  j += "}";
  server.send(200, "application/json", j);
}

static void handlePolarityPost() {
  if (!requireAuth()) return;

  String v = server.arg("invert");
  if (v == "0" || v == "1") {
    bool inv = v == "1";
    S.reserved = (uint16_t)((S.reserved & ~3u) | (inv ? 1 : 0)); // fixed polarity, auto off
    settingsSave();
    bridgeSetInvert(inv);
  } else if (v == "2") {
    // auto polarity: keep the current polarity in bit 0, bit 1 = auto toggle on CRC failures
    S.reserved = (uint16_t)((S.reserved & ~3u) | (bridgeGetInvert() ? 1 : 0) | 2);
    settingsSave();
    bridgeAutoReset();
  } else {
    return sendErr(400, "invert: 0, 1 или 2");
  }
  server.send(200, "application/json", "{\"ok\":true}");
}

static void handleBaudPost() {
  if (!requireAuth()) return;

  uint32_t b = (uint32_t)server.arg("baud").toInt();
  bool ok = (b == 0); // 0 = auto (ExpressLRS-style cycling)
  for (uint32_t v : CRSF_BAUDS) ok |= (v == b);
  if (!ok) return sendErr(400, "Допустимые скорости: авто, 115200, 400000, 921600");

  S.baud = b;
  settingsSave();
  bridgeSetBaud(b);
  server.send(200, "application/json", "{\"ok\":true}");
}

static void handleNetworkPost() {
  if (!requireAuth()) return;

  String mode = server.arg("mode");
  String ipS = server.arg("ip"), maskS = server.arg("mask"), gwS = server.arg("gw"), macS = server.arg("mac");

  Settings n = S;
  if (mode == "static") {
    uint32_t ip, mask, gw;
    if (!parseIp(ipS, ip) || !parseIp(maskS, mask) || !parseIp(gwS, gw)) return sendErr(400, "Некорректный IP, маска или шлюз");
    if (ip == 0 || mask == 0) return sendErr(400, "IP и маска не могут быть 0.0.0.0");
    n.netMode = NET_STATIC;
    n.ip = ip;
    n.mask = mask;
    n.gw = gw;
  } else if (mode == "dhcp") {
    n.netMode = NET_DHCP;
  } else {
    return sendErr(400, "Неизвестный режим сети");
  }

  uint8_t mac[6];
  if (!parseMac(macS, mac)) return sendErr(400, "Некорректный MAC-адрес");
  memcpy(n.mac, mac, 6);

  S = n;
  settingsSave();
  server.send(200, "application/json", "{\"ok\":true,\"reboot\":true}");
  scheduleReboot(800);
}

static void handleLinkPost() {
  if (!requireAuth()) return;

  String proto = server.arg("proto");
  String role = server.arg("role");
  String pipS = server.arg("peerIp");
  long lp = server.arg("localPort").toInt();
  long pp = server.arg("peerPort").toInt();

  uint32_t pip = 0;
  if (!parseIp(pipS, pip)) return sendErr(400, "Некорректный IP партнёра");
  if (lp < 1 || lp > 65535) return sendErr(400, "Локальный порт: 1..65535");
  if (pp < 1 || pp > 65535) return sendErr(400, "Порт партнёра: 1..65535");
  if (pip == 0xFFFFFFFFUL) return sendErr(400, "Некорректный IP партнёра");

  Settings n = S;
  if (proto == "udp") {
    n.linkProto = LINK_UDP;
  } else if (proto == "tcp") {
    n.linkProto = LINK_TCP;
    n.tcpServer = (role == "server");
    if (!n.tcpServer && pip == 0) return sendErr(400, "Для TCP-клиента укажите IP сервера");
  } else {
    return sendErr(400, "Неизвестный протокол");
  }
  n.localPort = (uint16_t)lp;
  n.peerPort = (uint16_t)pp;
  n.peerIp = pip;

  S = n;
  settingsSave();
  bridgeReloadLink();
  server.send(200, "application/json", "{\"ok\":true}");
}

static void handlePasswordPost() {
  if (!requireAuth()) return;

  String cur = server.arg("current");
  String nw = server.arg("new");
  if (!passwordCheck(cur)) return sendErr(403, "Неверный текущий пароль");
  if (nw.length() < 4) return sendErr(400, "Пароль должен быть не короче 4 символов");
  if (nw.length() > 64) return sendErr(400, "Пароль слишком длинный");
  passwordSet(nw);
  settingsSave();
  server.send(200, "application/json", "{\"ok\":true}");
}

static void handleThemePost() {
  if (!requireAuth()) return;

  String t = server.arg("theme");
  uint8_t v;
  if (t == "dark") v = THEME_DARK;
  else if (t == "light") v = THEME_LIGHT;
  else if (t == "auto") v = THEME_AUTO;
  else return sendErr(400, "Неизвестная тема");
  S.theme = v;
  settingsSave();
  server.send(200, "application/json", "{\"ok\":true}");
}

static void handleFactoryReset() {
  if (!requireAuth()) return;

  settingsFactoryReset();
  server.send(200, "application/json", "{\"ok\":true}");
  scheduleReboot(800);
}

static void handleNotFound() {
  server.send(404, "text/plain", "not found");
}

// ---------- lifecycle ----------

void webStart() {
  // WebServer only keeps headers listed in collectHeaders(); without this the
  // Cookie header is always empty and every request after login looks unauthenticated.
  static const char *kHeaderKeys[] = {"Cookie"};
  server.collectHeaders(kHeaderKeys, 1);
  server.on("/", HTTP_GET, handleRoot);
  server.on("/login", HTTP_GET, handleLoginGet);
  server.on("/login", HTTP_POST, handleLoginPost);
  server.on("/logout", HTTP_POST, handleLogout);
  server.on("/api/status", HTTP_GET, handleStatus);
  server.on("/api/settings", HTTP_GET, handleSettingsGet);
  server.on("/api/network", HTTP_POST, handleNetworkPost);
  server.on("/api/link", HTTP_POST, handleLinkPost);
  server.on("/api/baud", HTTP_POST, handleBaudPost);
  server.on("/api/polarity", HTTP_POST, handlePolarityPost);
  server.on("/api/password", HTTP_POST, handlePasswordPost);
  server.on("/api/theme", HTTP_POST, handleThemePost);
  server.on("/api/factory-reset", HTTP_POST, handleFactoryReset);
  server.onNotFound(handleNotFound);
  server.begin();
}

void webLoop() {
  server.handleClient();
  if (rebootAt && (int32_t)(millis() - rebootAt) >= 0) ESP.restart();
}
