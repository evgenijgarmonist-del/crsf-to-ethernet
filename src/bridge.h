#pragma once
#include <Arduino.h>

#define HIST_N 120

// Bytes per second, sampled every 500 ms.
struct HistSample {
  uint32_t netRx, netTx, lineRx, lineTx;
};

struct BridgeSnapshot {
  uint32_t lineRx, lineTx;         // bytes
  uint32_t netRx, netTx;           // bytes
  uint32_t netRxPkts, netTxPkts;   // datagrams / chunks
  uint32_t drops;                  // network bytes dropped because the line queue was full
  bool connected;                  // a peer is reachable
  uint32_t peerIp;                 // network order, 0 = none
  uint16_t peerPort;
  const char *state;               // "udp" | "listening" | "connecting" | "connected" | "idle"
  uint32_t localIp;
  uint8_t idleLevel;               // level on the CRSF pin right now
  uint32_t sniffAgeMs;             // ms since the last bytes were read from the pin
  char sniff[33];                  // hex of the last bytes read (up to 16)
  uint32_t txAgeUs;                // TDM: age (since last radio frame) of the last answer sent to the radio
  uint32_t defers;                 // TDM: answers deferred to the next radio frame window
  uint32_t periodUs;               // TDM: measured radio frame period
  uint32_t txPeriodUs;             // TDM (module side): measured period between our handset frames
  uint32_t netPeriodUs;            // radio frame period measured from network arrivals (pacing source)
  uint32_t activeBaud;             // CRSF line speed in use (auto-baud may change it)
};

void bridgeStart();
void bridgeReloadLink();           // re-apply link settings from S without reboot
void bridgeSetBaud(uint32_t baud); // change CRSF line speed on the fly
void bridgeSetInvert(bool inv);    // line polarity: false = idle high, true = idle low (S.Port)
bool bridgeGetInvert();
void bridgeAutoReset();            // restart the 1 s autobaud/auto-polarity check window
void bridgeSnapshot(BridgeSnapshot &s);
int bridgeHistory(HistSample *out, int max); // oldest first
