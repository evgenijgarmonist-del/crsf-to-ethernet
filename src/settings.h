#pragma once
#include <Arduino.h>

// Board role, set by the PlatformIO environment: 0 = A (radio side), 1 = B (module side).
#ifndef BOARD_ROLE
#define BOARD_ROLE 0
#endif

enum { NET_DHCP = 0, NET_STATIC = 1 };
enum { LINK_UDP = 0, LINK_TCP = 1 };
enum { THEME_DARK = 0, THEME_LIGHT = 1, THEME_AUTO = 2 };

struct Settings {
  uint32_t magic;
  uint16_t version;
  uint16_t reserved;
  uint8_t  passHash[32];   // sha256("crsf-bridge:" + password)
  uint8_t  netMode;        // NET_DHCP / NET_STATIC
  uint8_t  linkProto;      // LINK_UDP / LINK_TCP
  uint8_t  tcpServer;      // 1 = listen, 0 = connect (TCP only)
  uint8_t  theme;          // THEME_*
  uint32_t ip, mask, gw;   // network order, used with NET_STATIC
  uint8_t  mac[6];         // custom MAC, all zero = factory MAC
  uint32_t baud;           // CRSF line speed: fixed list below
  uint16_t localPort;
  uint16_t peerPort;       // 0 = same as localPort
  uint32_t peerIp;         // network order, 0 = broadcast (UDP) / none (TCP client)
};

extern Settings S;

// Fixed CRSF line speeds offered by the web panel (921600 is EdgeTX/ELRS "921K").
static const uint32_t CRSF_BAUDS[] = {115200, 400000, 921600};

const char *boardLetter(); // "A" (radio) or "B" (module)
void settingsLoad();
void settingsSave();
void settingsDefaults();
void settingsFactoryReset();

bool passwordCheck(const String &pw);
void passwordSet(const String &pw);

String ipToString(uint32_t ip);
bool parseIp(const String &s, uint32_t &out);
String macToString(const uint8_t *m);
bool parseMac(const String &s, uint8_t *m);
