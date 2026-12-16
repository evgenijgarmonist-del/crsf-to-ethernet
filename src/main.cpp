// CRSF over Ethernet bridge for ESP32-ETH01.
//
// Same firmware runs on both boards: radio side (TX12 DATA + GND) and module
// side (Nomad DATA + GND). The CRSF pin is bridged to a UDP/TCP link, the web
// panel on port 80 is used for setup (login root / 1234 by default).

#include <Arduino.h>
#include <ETH.h>
#include <WiFi.h>
#include <esp_mac.h>

#include "config.h"
#include "settings.h"
#include "bridge.h"
#include "web.h"

static void ethEvent(WiFiEvent_t event) {
  switch (event) {
    case ARDUINO_EVENT_ETH_START:
      ETH.setHostname(BOARD_ROLE ? "crsf-b" : "crsf-a");
      break;
    case ARDUINO_EVENT_ETH_CONNECTED:
      Serial.println("[eth] link up");
      break;
    case ARDUINO_EVENT_ETH_GOT_IP:
      Serial.printf("[eth] ip %s\n", ETH.localIP().toString().c_str());
      break;
    case ARDUINO_EVENT_ETH_DISCONNECTED:
      Serial.println("[eth] link down");
      break;
    default:
      break;
  }
}

void setup() {
  Serial.begin(115200);
  delay(100);
  Serial.println("\ncrsf-to-eth bridge");

  settingsLoad();

  // Remember the factory Ethernet MAC for the web UI, then apply the custom one.
  uint8_t fm[6];
  if (esp_read_mac(fm, ESP_MAC_ETH) == ESP_OK) gFactoryMac = macToString(fm);
  bool customMac = false;
  for (int i = 0; i < 6; i++) customMac |= S.mac[i] != 0;
  if (customMac) esp_base_mac_addr_set(S.mac);

  WiFi.onEvent(ethEvent);
  ETH.begin(1, 16, 23, 18, ETH_PHY_LAN8720, ETH_CLOCK_GPIO0_IN);
  if (S.netMode == NET_STATIC) {
    ETH.config(IPAddress(S.ip), IPAddress(S.gw), IPAddress(S.mask), IPAddress(S.gw));
  }
  // Let the PHY/link settle before the bridge and the panel start (same as the working project).
  delay(3000);
  Serial.printf("[eth] linkUp=%d ip=%s\n", ETH.linkUp() ? 1 : 0, ETH.localIP().toString().c_str());

  bridgeStart();
  webStart();

  Serial.printf("[cfg] board %s, mac %s, net %s, link %s, local port %u\n",
                boardLetter(),
                ETH.macAddress().c_str(),
                S.netMode == NET_STATIC ? "static" : "dhcp",
                S.linkProto == LINK_TCP ? "tcp" : "udp",
                S.localPort);
}

void loop() {
  webLoop();
  delay(2);
}
