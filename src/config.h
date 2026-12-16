#pragma once

// CRSF DATA pin on the ESP32-ETH01 header.
// Do NOT pick an Ethernet pin: 0, 16, 18, 19, 21, 22, 23, 25, 26, 27.
// Also avoid 1/3 (UART0 log + flashing), 12/2/5/15 (strapping).
#define CRSF_PIN      4

// CRSF line speed is a fixed choice in the web panel: 115200, 400000 or 921600.
// It must match the baud rate selected in EdgeTX for the External RF module.

// The shared CRSF wire is half duplex: we start talking only after the line
// was silent for this long. 250 us is fine for 400k and 921k.
#define IDLE_GAP_US   40
