// CRSF line <-> UDP/TCP bridge for ESP32-ETH01.
//
// The CRSF pin is a single shared wire (half duplex). It is switched between
// UART RX and UART TX in software, and we only drive it after the wire has
// been idle for IDLE_GAP_US, so we never talk over the radio or the module.

#include <Arduino.h>
#include <ETH.h>
#include <driver/gpio.h>
#include <driver/uart.h>
#include <esp32-hal-matrix.h>
#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>
#include <freertos/stream_buffer.h>
#include <freertos/task.h>
#include <lwip/sockets.h>
#include <string.h>

#include "config.h"
#include "settings.h"
#include "bridge.h"

enum { ST_IDLE = 0, ST_LISTEN, ST_CONNECTING, ST_CONNECTED, ST_UDP };

static volatile uint32_t cLineRx, cLineTx, cNetRx, cNetTx, cNetRxPkts, cNetTxPkts, cDrops;
static volatile uint32_t localIp, bcastIp;
static volatile uint32_t lastRxUs;        // micros() of the last byte read from the CRSF pin
static volatile uint8_t netState = ST_IDLE;
static volatile uint32_t peerIp;          // network order
static volatile uint16_t peerPort;

static SemaphoreHandle_t sockMux;
static StreamBufferHandle_t toLine;
static TaskHandle_t txTaskH;
static int connFd = -1;                   // UDP / accepted TCP / connected TCP client
static int listenFd = -1;                 // TCP server listen socket
static volatile uint32_t linkGen = 1;
static volatile uint32_t nextConnectAt;   // millis() of the next TCP client attempt

// ---------- CRSF line ----------

static volatile bool lineInv = false; // false: idle high; true: idle low (inverted, S.Port style)
static uint8_t sniffBuf[16];
static volatile uint8_t sniffLen;
static volatile uint32_t sniffMs;

static inline void lineRx() {
  pinMatrixInAttach(CRSF_PIN, U2RXD_IN_IDX, lineInv);
  gpio_set_direction((gpio_num_t)CRSF_PIN, GPIO_MODE_INPUT);
  gpio_set_pull_mode((gpio_num_t)CRSF_PIN, lineInv ? GPIO_PULLDOWN_ONLY : GPIO_PULLUP_ONLY);
}

static inline void lineTx() {
  gpio_set_pull_mode((gpio_num_t)CRSF_PIN, GPIO_FLOATING);
  gpio_set_level((gpio_num_t)CRSF_PIN, lineInv ? 0 : 1);
  gpio_set_direction((gpio_num_t)CRSF_PIN, GPIO_MODE_OUTPUT);
  pinMatrixOutAttach(CRSF_PIN, U2TXD_OUT_IDX, lineInv, false);
  pinMatrixInDetach(U2RXD_IN_IDX, !lineInv, lineInv); // UART RX sees idle while we drive the pin
}

#define BURST_GAP_US   25    // a burst ends when the line is silent this long
#define TX_CONFIRM_US  15    // short continuous level check before driving the line
#define TX_GUARD_US    500   // keep clear of the next master (radio) frame

static volatile uint32_t masterPeriodUs;  // measured period of the radio frames (TDM window)
static volatile uint32_t lastBurstEndUs;  // time of the last byte of the last burst read from the line
static uint32_t prevBurstStartUs;
static volatile uint32_t tdDefers;        // times a module answer had to wait for the next window
static volatile uint32_t lastTxAgeUs;     // age of the last answer sent to the radio (TDM diagnostics)
static volatile uint32_t txPeriodUs;      // module side: measured period between our handset frames
static uint32_t lastTxStartUs;
static volatile uint32_t lastBurstLen;    // bytes in the last burst read from the line
static volatile uint32_t activeBaud = 400000; // CRSF line speed in use (auto-baud may change it)

// ---------- autobaud (ExpressLRS-style cycling) ----------
// When S.baud == 0 the radio side cycles 400000 -> 921600 -> 115200 every second
// until it sees CRC-valid CRSF frames (the same Good/Bad idea as the ELRS
// CRSFHandset UART watchdog). The module side uses 400000; the ELRS module
// auto-bauds to whatever we send.
static volatile uint32_t goodPkts, badPkts;
static uint32_t lastBaudCheckMs;
static uint8_t autoIdx = 1; // index into CRSF_BAUDS: 400000

static uint8_t crsfCrc8(const uint8_t *p, int n) {
  uint8_t crc = 0;
  for (int i = 0; i < n; i++) {
    crc ^= p[i];
    for (int b = 0; b < 8; b++) crc = (crc & 0x80) ? (uint8_t)((crc << 1) ^ 0xD5) : (uint8_t)(crc << 1);
  }
  return crc;
}

// Any CRC-valid CRSF frame inside the burst?
static bool burstHasValidFrame(const uint8_t *b, int n) {
  for (int i = 0; i + 4 <= n; i++) {
    uint8_t addr = b[i];
    if (addr != 0xC8 && addr != 0xEE && addr != 0xEA && addr != 0xEC) continue;
    int len = b[i + 1];
    if (len < 2 || len > 62) continue;
    int total = len + 2;
    if (i + total > n) continue;
    if (crsfCrc8(&b[i + 2], len - 1) == b[i + total - 1]) return true;
  }
  return false;
}

static inline uint32_t bytesToUs(size_t n) {
  uint32_t baud = activeBaud ? activeBaud : 400000;
  return (uint32_t)((uint64_t)n * 10 * 1000000ULL / baud);
}

static inline size_t usToBytes(uint32_t us) {
  uint32_t baud = activeBaud ? activeBaud : 400000;
  return (size_t)((uint64_t)us * baud / 10000000ULL);
}

// True only if the pin stays at the idle level for the whole gapUs (sampled non-stop).
static bool lineQuietFor(uint32_t gapUs) {
  const int idle = lineInv ? 0 : 1;
  uint32_t t0 = (uint32_t)micros();
  while ((uint32_t)(micros() - t0) < gapUs) {
    if (gpio_get_level((gpio_num_t)CRSF_PIN) != idle) return false;
  }
  return true;
}

// Waits until the line has been silent for IDLE_GAP_US counted from the last
// byte we saw (not from the moment of calling), then confirms with a short
// continuous level check.
static void waitLineIdle() {
  uint32_t t0 = (uint32_t)micros();
  for (;;) {
    size_t buffered = 0;
    uart_get_buffered_data_len(UART_NUM_2, &buffered);
    if (!buffered && (uint32_t)(micros() - lastRxUs) >= IDLE_GAP_US && lineQuietFor(TX_CONFIRM_US)) return;
    delayMicroseconds(20);
    if ((uint32_t)(micros() - t0) > 5000) { // line held busy: let the system breathe
      vTaskDelay(1);
      t0 = (uint32_t)micros();
    }
  }
}

// Byte budget per CRSF window, taken from ExpressLRS CRSFHandset (the working
// "DATA straight into ESP, RX/TX switched in software" half-duplex handset):
//   maxPeriodBytes = baud / 10 / rate * 87% (leeway for switching/processing), cap 128
//   maxPacketBytes = min(maxPeriodBytes - max(maxPeriodBytes / 2, 26), 62)
//   per received handset packet: budget = maxPeriodBytes - (receivedBytes % maxPeriodBytes),
//   capped by maxPacketBytes, at least 10 bytes.
static void tdLimits(uint32_t &maxPeriodBytes, uint32_t &maxPacketBytes) {
  uint32_t T = masterPeriodUs;
  uint32_t baud = activeBaud ? activeBaud : 400000;
  uint32_t rate = T >= 400 ? (1000000UL / T) : 250; // frames per second
  maxPeriodBytes = (uint32_t)((uint64_t)baud / 10 * 87 / 100 / rate);
  if (maxPeriodBytes < 10) maxPeriodBytes = 10;
  if (maxPeriodBytes > 128) maxPeriodBytes = 128;   // HANDSET_TELEMETRY_FIFO_SIZE
  uint32_t half = maxPeriodBytes / 2;
  if (half < 26) half = 26;
  maxPacketBytes = (maxPeriodBytes > half) ? (maxPeriodBytes - half) : 0;
  if (maxPacketBytes > 62) maxPacketBytes = 62;     // CRSF_MAX_PACKET_LEN
}

static uint32_t tdBudget() {
  uint32_t periodBytes, packetBytes;
  tdLimits(periodBytes, packetBytes);
  uint32_t len = lastBurstLen;
  uint32_t budget = periodBytes - (len % periodBytes);
  if (budget > packetBytes) budget = packetBytes;
  if (budget < 10) budget = 10;
  return budget;
}

// Radio side (board A): the radio is the master and sends one frame every
// masterPeriodUs; the module may answer only in the rest of that period and
// only within the ExpressLRS byte budget above.
// Returns how many bytes fit in the current window (0 = wait for the next radio frame).
static uint32_t windowTag;   // lastBurstEndUs value the counter below belongs to
static uint32_t windowSent;  // bytes already sent to the radio in that window
static volatile uint32_t lastBurstStartUs; // read time of the first byte of the last burst

// Pipeline delay between the real start of the radio frame and the time we read
// it: its transmission time + the UART push after 1 idle symbol.
static inline uint32_t framePipelineUs() {
  return bytesToUs(lastBurstLen) + (uint32_t)((uint64_t)11 * 1000000ULL / (activeBaud ? activeBaud : 400000));
}

static uint32_t txWindowFit() {
  uint32_t T = masterPeriodUs;
  uint32_t end = lastBurstEndUs;
  if (end != windowTag) { // new radio frame: fresh window
    windowTag = end;
    windowSent = 0;
  }
  if (T < 400) return 0xFFFFFFFFu;                 // cadence unknown: no limit
  uint32_t now = (uint32_t)micros();
  uint32_t sinceEnd = now - end;
  if (sinceEnd > 3 * T + 2000) return 0xFFFFFFFFu; // radio silent: no limit
  if (sinceEnd < IDLE_GAP_US) return 0;            // switching gap after the radio frame
  // The radio's next frame starts T after its previous start, but we see the
  // start only after framePipelineUs(); finish before that.
  int32_t remain = (int32_t)(lastBurstStartUs + T - framePipelineUs() - TX_GUARD_US - now);
  if (remain <= 20) return 0;                      // next radio frame is too close
  uint32_t fit = (uint32_t)usToBytes((uint32_t)remain);
  uint32_t budget = tdBudget();
  uint32_t room = windowSent >= budget ? 0 : budget - windowSent;
  if (fit > room) fit = room;
  return fit;
}

// Radio frame period measured from the network arrivals (what the other board
// actually forwards). Pacing the module side against this (and not against our
// own transmission times) cannot lock itself into a wrong period.
static volatile uint32_t netPeriodUs;
static volatile uint32_t lastNetPushUs;

static void pushToLine(const uint8_t *buf, size_t n) {
  uint32_t pnow = (uint32_t)micros();
  if (lastNetPushUs) {
    uint32_t pdt = pnow - lastNetPushUs;
    if (pdt >= 700 && pdt <= 12000) netPeriodUs = netPeriodUs ? (netPeriodUs * 3 + pdt) / 4 : pdt;
  }
  lastNetPushUs = pnow;
  size_t w = xStreamBufferSend(toLine, buf, n, 0);
  if (w < n) cDrops += (uint32_t)(n - w);
  xTaskNotifyGive(txTaskH);
}

// CRSF pin -> network: one burst (a CRSF frame or a few frames) per datagram.
static void rxTask(void *) {
  uint8_t buf[256];
  int streak = 0;
  for (;;) {
    // length = 1: uart_read_bytes returns as soon as the RX ring buffer has one byte.
    int n = uart_read_bytes(UART_NUM_2, buf, 1, pdMS_TO_TICKS(100));
    if (n <= 0) {
      streak = 0;
      continue;
    }
    uint32_t start = (uint32_t)micros();
    uint32_t last = start;
    int len = 1;
    // CRSF frames start with a known address byte; read the whole frame by its
    // declared length, so a byte pause inside a frame can never split it.
    // (Splitting a frame mid-way makes the ELRS module re-align on a 0xC8/0xEE
    // byte inside the payload and drop the frame as a CRC error.)
    bool framed = (buf[0] == 0xC8 || buf[0] == 0xEE || buf[0] == 0xEA || buf[0] == 0xEC);
    if (framed) {
      int k = uart_read_bytes(UART_NUM_2, buf + 1, 1, pdMS_TO_TICKS(2));
      if (k == 1) {
        len = 2;
        int total = (int)buf[1] + 2;
        if (total < 4 || total > 64) {
          framed = false;
        } else {
          while (len < total) {
            k = uart_read_bytes(UART_NUM_2, buf + len, 1, pdMS_TO_TICKS(5));
            if (k <= 0) break;
            len += k;
            last = (uint32_t)micros();
          }
        }
      } else {
        framed = false;
      }
    }
    if (!framed) {
      // Garbage / incomplete header: collect whatever follows within a short gap.
      while (len < (int)sizeof(buf)) {
        size_t avail = 0;
        uart_get_buffered_data_len(UART_NUM_2, &avail);
        if (avail) {
          if (avail > (size_t)(sizeof(buf) - len)) avail = (size_t)(sizeof(buf) - len);
          int k = uart_read_bytes(UART_NUM_2, buf + len, (uint32_t)avail, 0);
          if (k > 0) {
            len += k;
            last = (uint32_t)micros();
            continue;
          }
        }
        if ((uint32_t)micros() - last >= BURST_GAP_US) break;
        delayMicroseconds(8);
      }
    }
    lastRxUs = last;
    lastBurstEndUs = last;
    lastBurstStartUs = start;
    lastBurstLen = (uint32_t)len;

    // measured period of the master frames (radio sends every 2 or 4 ms)
    if (prevBurstStartUs && start > prevBurstStartUs) {
      uint32_t dt = start - prevBurstStartUs;
      if (dt >= 400 && dt <= 30000) masterPeriodUs = masterPeriodUs ? (masterPeriodUs * 3 + dt) / 4 : dt;
    }
    prevBurstStartUs = start;

    {
      int k = len < (int)sizeof(sniffBuf) ? len : (int)sizeof(sniffBuf);
      memcpy(sniffBuf, buf, k);
      sniffLen = (uint8_t)k;
      sniffMs = millis();
    }

    // A pin stuck at the non-idle level (undriven wire, radio off, wrong polarity)
    // makes the UART produce 0x00/0xFF forever. That is not CRSF: drop it
    // instead of flooding the network.
    uint8_t stuck = lineInv ? 0xFF : 0x00;
    bool same = true;
    for (int i = 0; i < len; i++) same &= (buf[i] == stuck);
    if (same && gpio_get_level((gpio_num_t)CRSF_PIN) != (lineInv ? 0 : 1)) {
      vTaskDelay(1);
      continue;
    }

    cLineRx += len;

    if (burstHasValidFrame(buf, len)) goodPkts++;
    else badPkts++;

    xSemaphoreTake(sockMux, portMAX_DELAY);
    int fd = connFd;
    if (fd >= 0 && S.linkProto == LINK_UDP) {
      if (localIp != 0) {
        struct sockaddr_in to = {};
        to.sin_family = AF_INET;
        to.sin_port = htons(S.peerPort ? S.peerPort : S.localPort);
        to.sin_addr.s_addr = S.peerIp ? S.peerIp : bcastIp;
        int sent = sendto(fd, buf, len, 0, (struct sockaddr *)&to, sizeof(to));
        if (sent > 0) {
          cNetTx += sent;
          cNetTxPkts++;
        }
      }
    } else if (fd >= 0 && netState == ST_CONNECTED) {
      int sent = 0;
      while (sent < len) {
        int w = send(fd, buf + sent, len - sent, 0);
        if (w <= 0) break;
        sent += w;
      }
      if (sent > 0) {
        cNetTx += sent;
        cNetTxPkts++;
      }
    }
    xSemaphoreGive(sockMux);

    // A noisy / wrong-baud line can stream non-stop: never hold the CPU 100%.
    if (len >= (int)sizeof(buf) || ++streak > 16) {
      streak = 0;
      vTaskDelay(1);
    }
  }
}

// Network -> CRSF pin.
static void txTask(void *) {
  static uint8_t buf[512];
  for (;;) {
    if (xStreamBufferBytesAvailable(toLine) == 0) {
      ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(20));
      if (xStreamBufferBytesAvailable(toLine) == 0) continue;
    }
    size_t want = xStreamBufferBytesAvailable(toLine);
    if (want > sizeof(buf)) want = sizeof(buf);

    // Wait for a legal moment: the line must be quiet, and on the radio side
    // the TDM window (after a radio frame, before the next one) must be open.
    bool deferTd = false; // count a deferred burst once, not every 25 us poll
    for (;;) {
      waitLineIdle();
      if (BOARD_ROLE == 0) {
        uint32_t fit = txWindowFit();
        if (fit == 0) {           // window closed: wait for the next radio frame
          if (!deferTd) { tdDefers++; deferTd = true; }
          delayMicroseconds(25);
          continue;
        }
        uint32_t T = masterPeriodUs;
        uint32_t budget0 = tdBudget();
        uint32_t full = budget0;
        if (T >= 400) {
          uint32_t t = T;
          uint32_t pipe = framePipelineUs();
          if (t > pipe + TX_GUARD_US + IDLE_GAP_US) t -= pipe + TX_GUARD_US + IDLE_GAP_US;
          else t = 0;
          uint32_t tf = (uint32_t)usToBytes(t);
          if (tf < full) full = tf;
        }
        if (want > fit && fit < full) { // does not fit this window: try the next one whole
          if (!deferTd) { tdDefers++; deferTd = true; }
          delayMicroseconds(25);
          continue;
        }
        if (want > fit) want = fit;    // burst bigger than a whole window: send in parts
      }
      // Module side (role 1): send as soon as the line is quiet. The frames
      // already arrive paced by the radio (netPeriodUs), no extra pacing wait.
      break;
    }

    size_t n = xStreamBufferReceive(toLine, buf, want, 0);
    if (!n) continue;
    if (BOARD_ROLE == 0) {
      lastTxAgeUs = (uint32_t)micros() - lastBurstEndUs;
      windowSent += (uint32_t)n;
    }
    if (BOARD_ROLE == 1) {
      uint32_t txStart = (uint32_t)micros();
      if (lastTxStartUs) {
        uint32_t dt = txStart - lastTxStartUs;
        if (dt >= 700 && dt <= 12000) { // a stall (> 12 ms) must not poison the average
          txPeriodUs = txPeriodUs ? (txPeriodUs * 3 + dt) / 4 : dt;
        }
      }
      lastTxStartUs = txStart;
    }
    lineTx();
    uart_write_bytes(UART_NUM_2, buf, n);
    cLineTx += n;
    uart_wait_tx_done(UART_NUM_2, pdMS_TO_TICKS(100));
    lineRx();
    // no lastRxUs update here: it only marks received activity; the next
    // queued chunk (e.g. the second half of a split frame) can follow at once
  }
}

// ---------- Transport ----------

static void closeConn() {
  xSemaphoreTake(sockMux, portMAX_DELAY);
  if (connFd >= 0) {
    close(connFd);
    connFd = -1;
  }
  xSemaphoreGive(sockMux);
  peerIp = 0;
  peerPort = 0;
}

static void startClientConnect() {
  int fd = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
  if (fd < 0) {
    nextConnectAt = millis() + 1000;
    netState = ST_IDLE;
    return;
  }
  fcntl(fd, F_SETFL, O_NONBLOCK);
  struct sockaddr_in to = {};
  to.sin_family = AF_INET;
  to.sin_port = htons(S.peerPort ? S.peerPort : S.localPort);
  to.sin_addr.s_addr = S.peerIp;
  int r = connect(fd, (struct sockaddr *)&to, sizeof(to));
  if (r != 0 && errno != EINPROGRESS) {
    close(fd);
    nextConnectAt = millis() + 1000;
    netState = ST_IDLE;
    return;
  }
  xSemaphoreTake(sockMux, portMAX_DELAY);
  connFd = fd;
  xSemaphoreGive(sockMux);
  peerIp = S.peerIp;
  peerPort = ntohs(to.sin_port);
  netState = (r == 0) ? ST_CONNECTED : ST_CONNECTING;
}

static void setupTransport() {
  if (S.linkProto == LINK_UDP) {
    int fd = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    if (fd < 0) {
      netState = ST_IDLE;
      return;
    }
    int one = 1;
    setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, &one, sizeof(one));
    setsockopt(fd, SOL_SOCKET, SO_BROADCAST, &one, sizeof(one));
    struct sockaddr_in a = {};
    a.sin_family = AF_INET;
    a.sin_port = htons(S.localPort);
    a.sin_addr.s_addr = htonl(INADDR_ANY);
    if (bind(fd, (struct sockaddr *)&a, sizeof(a)) < 0) {
      close(fd);
      netState = ST_IDLE;
      return;
    }
    xSemaphoreTake(sockMux, portMAX_DELAY);
    connFd = fd;
    xSemaphoreGive(sockMux);
    netState = ST_UDP;
    return;
  }

  if (S.tcpServer) {
    int fd = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (fd < 0) {
      netState = ST_IDLE;
      return;
    }
    int one = 1;
    setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, &one, sizeof(one));
    fcntl(fd, F_SETFL, O_NONBLOCK);
    struct sockaddr_in a = {};
    a.sin_family = AF_INET;
    a.sin_port = htons(S.localPort);
    a.sin_addr.s_addr = htonl(INADDR_ANY);
    if (bind(fd, (struct sockaddr *)&a, sizeof(a)) < 0 || listen(fd, 1) < 0) {
      close(fd);
      netState = ST_IDLE;
      return;
    }
    listenFd = fd;
    netState = ST_LISTEN;
  } else if (S.peerIp != 0) {
    startClientConnect();
  } else {
    netState = ST_IDLE;
  }
}

static void netTask(void *) {
  uint32_t gen = 0;
  uint8_t buf[512];

  for (;;) {
    if (linkGen != gen) {
      gen = linkGen;
      closeConn();
      if (listenFd >= 0) {
        close(listenFd);
        listenFd = -1;
      }
      netState = ST_IDLE;
      setupTransport();
      if (netState == ST_IDLE) nextConnectAt = millis() + 1000;
    }

    if (S.linkProto == LINK_UDP) {
      int fd = connFd;
      if (fd < 0) { // bind failed: try again
        vTaskDelay(pdMS_TO_TICKS(1000));
        setupTransport();
        continue;
      }
      struct pollfd p = {fd, POLLIN, 0};
      if (poll(&p, 1, 100) > 0 && (p.revents & POLLIN)) {
        struct sockaddr_in from;
        socklen_t fl = sizeof(from);
        int n = recvfrom(fd, buf, sizeof(buf), MSG_DONTWAIT, (struct sockaddr *)&from, &fl);
        if (n > 0) {
          cNetRx += n;
          cNetRxPkts++;
          peerIp = from.sin_addr.s_addr;
          peerPort = ntohs(from.sin_port);
          pushToLine(buf, n);
        }
      }
      continue;
    }

    switch ((int)netState) {
      case ST_LISTEN: {
        struct pollfd p = {listenFd, POLLIN, 0};
        if (poll(&p, 1, 100) > 0 && (p.revents & POLLIN)) {
          struct sockaddr_in from;
          socklen_t fl = sizeof(from);
          int fd = accept(listenFd, (struct sockaddr *)&from, &fl);
          if (fd >= 0) {
            fcntl(fd, F_SETFL, O_NONBLOCK);
            xSemaphoreTake(sockMux, portMAX_DELAY);
            connFd = fd;
            xSemaphoreGive(sockMux);
            peerIp = from.sin_addr.s_addr;
            peerPort = ntohs(from.sin_port);
            netState = ST_CONNECTED;
          }
        }
        break;
      }
      case ST_CONNECTING: {
        int fd = connFd;
        if (fd < 0) {
          netState = ST_IDLE;
          nextConnectAt = millis() + 1000;
          break;
        }
        struct pollfd p = {fd, POLLOUT, 0};
        if (poll(&p, 1, 100) > 0) {
          int err = 0;
          socklen_t l = sizeof(err);
          getsockopt(fd, SOL_SOCKET, SO_ERROR, &err, &l);
          if (err == 0 && (p.revents & POLLOUT)) {
            netState = ST_CONNECTED;
          } else {
            closeConn();
            netState = ST_IDLE;
            nextConnectAt = millis() + 1000;
          }
        }
        break;
      }
      case ST_CONNECTED: {
        int fd = connFd;
        if (fd < 0) {
          netState = S.tcpServer ? ST_LISTEN : ST_IDLE;
          nextConnectAt = millis() + 1000;
          break;
        }
        struct pollfd p = {fd, POLLIN, 0};
        if (poll(&p, 1, 100) > 0) {
          int n = recv(fd, buf, sizeof(buf), MSG_DONTWAIT);
          if (n > 0) {
            cNetRx += n;
            cNetRxPkts++;
            pushToLine(buf, n);
          } else if (n == 0 || (errno != EAGAIN && errno != EWOULDBLOCK)) {
            closeConn();
            if (S.tcpServer) {
              netState = ST_LISTEN;
            } else {
              netState = ST_IDLE;
              nextConnectAt = millis() + 1000;
            }
          }
        }
        break;
      }
      default: {
        if (S.tcpServer) {
          netState = ST_LISTEN;
          break;
        }
        if ((int32_t)(millis() - nextConnectAt) >= 0) {
          startClientConnect();
        } else {
          vTaskDelay(pdMS_TO_TICKS(20));
        }
        break;
      }
    }
  }
}

// ---------- Stats ----------

static HistSample hist[HIST_N];
static volatile int histCount, histPos;
static uint32_t prevLineRx, prevLineTx, prevNetRx, prevNetTx;

static void statTask(void *) {
  TickType_t last = xTaskGetTickCount();
  for (;;) {
    vTaskDelayUntil(&last, pdMS_TO_TICKS(500));

    localIp = ETH.linkUp() ? (uint32_t)ETH.localIP() : 0;
    if (localIp) bcastIp = localIp | ~(uint32_t)ETH.subnetMask();

    uint32_t lr = cLineRx, lt = cLineTx, nr = cNetRx, nt = cNetTx;
    HistSample s;
    s.lineRx = (lr - prevLineRx) * 2;
    s.lineTx = (lt - prevLineTx) * 2;
    s.netRx = (nr - prevNetRx) * 2;
    s.netTx = (nt - prevNetTx) * 2;
    prevLineRx = lr;
    prevLineTx = lt;
    prevNetRx = nr;
    prevNetTx = nt;
    hist[histPos] = s;
    histPos = (histPos + 1) % HIST_N;
    if (histCount < HIST_N) histCount++;

    // ---------- auto baud / auto polarity, ExpressLRS-style cycling ----------
    // S.baud == 0             -> auto baud (radio side cycles 400000 -> 921600 -> 115200)
    // S.reserved bit 1 (2)    -> auto polarity (toggle inverted/not on CRC failures)
    {
      bool autoBaud = (S.baud == 0);
      bool autoPol = (S.reserved & 2) != 0;
      if ((autoBaud || autoPol) && (uint32_t)(millis() - lastBaudCheckMs) >= 1000) {
        lastBaudCheckMs = millis();
        uint32_t g = goodPkts, b = badPkts;
        goodPkts = 0;
        badPkts = 0;
        if (g == 0 || b >= g) { // no CRC-valid frames (or more bad than good): next combination
          if (autoBaud && BOARD_ROLE == 0) {
            autoIdx = (autoIdx + 1) % (uint8_t)(sizeof(CRSF_BAUDS) / sizeof(CRSF_BAUDS[0]));
            activeBaud = CRSF_BAUDS[autoIdx];
            uart_set_baudrate(UART_NUM_2, activeBaud);
            if (autoIdx == 1 && autoPol) { // full pass over the baud list: try the other polarity
              lineInv = !lineInv;
              lineRx();
            }
          } else if (autoPol) {
            // fixed baud (or module side, which stays at 400000): flip polarity each try
            lineInv = !lineInv;
            lineRx();
          }
        }
      }
    }
  }
}

void bridgeReloadLink() {
  linkGen++;
}

void bridgeSetBaud(uint32_t baud) {
  if (baud == 0) { // auto
    if (BOARD_ROLE == 1) { // module side stays at 400000; the ELRS module auto-bauds to us
      activeBaud = 400000;
      uart_set_baudrate(UART_NUM_2, activeBaud);
    }
    goodPkts = badPkts = 0;
    lastBaudCheckMs = millis();
    return;
  }
  activeBaud = baud;
  uart_set_baudrate(UART_NUM_2, activeBaud);
  goodPkts = badPkts = 0;
  lastBaudCheckMs = millis();
}

void bridgeSetInvert(bool inv) {
  lineInv = inv;
  lineRx();
}

bool bridgeGetInvert() {
  return lineInv;
}

void bridgeAutoReset() {
  goodPkts = badPkts = 0;
  lastBaudCheckMs = millis();
}

void bridgeSnapshot(BridgeSnapshot &s) {
  s.lineRx = cLineRx;
  s.lineTx = cLineTx;
  s.netRx = cNetRx;
  s.netTx = cNetTx;
  s.netRxPkts = cNetRxPkts;
  s.netTxPkts = cNetTxPkts;
  s.drops = cDrops;
  s.peerIp = peerIp;
  s.peerPort = peerPort;
  s.localIp = localIp;
  s.idleLevel = (uint8_t)gpio_get_level((gpio_num_t)CRSF_PIN);
  s.txAgeUs = lastTxAgeUs;
  s.defers = tdDefers;
  s.periodUs = masterPeriodUs;
  s.txPeriodUs = txPeriodUs;
  s.netPeriodUs = netPeriodUs;
  s.activeBaud = activeBaud;
  s.sniffAgeMs = millis() - sniffMs;
  {
    static const char hex[] = "0123456789ABCDEF";
    int k = sniffLen;
    if (k > (int)sizeof(sniffBuf)) k = sizeof(sniffBuf);
    for (int i = 0; i < k; i++) {
      s.sniff[i * 2] = hex[sniffBuf[i] >> 4];
      s.sniff[i * 2 + 1] = hex[sniffBuf[i] & 15];
    }
    s.sniff[k * 2] = 0;
  }
  uint8_t st = netState;
  if (S.linkProto == LINK_UDP) {
    s.connected = localIp != 0 && st == ST_UDP;
    s.state = "udp";
  } else {
    s.connected = st == ST_CONNECTED;
    s.state = st == ST_LISTEN ? "listening" : st == ST_CONNECTING ? "connecting" : st == ST_CONNECTED ? "connected" : "idle";
  }
}

int bridgeHistory(HistSample *out, int max) {
  int n = histCount;
  if (n > max) n = max;
  int pos = histPos;
  for (int i = 0; i < n; i++) out[i] = hist[(pos - n + i + HIST_N * 2) % HIST_N];
  return n;
}

void bridgeStart() {
  sockMux = xSemaphoreCreateMutex();
  toLine = xStreamBufferCreate(4096, 1);

  lineInv = (S.reserved & 1) != 0; // bit 0 of the reserved field = inverted line
  lineRx();

  uart_config_t cfg = {};
  cfg.data_bits = UART_DATA_8_BITS;
  cfg.parity = UART_PARITY_DISABLE;
  cfg.stop_bits = UART_STOP_BITS_1;
  cfg.flow_ctrl = UART_HW_FLOWCTRL_DISABLE;
  cfg.source_clk = UART_SCLK_APB;
  activeBaud = S.baud ? S.baud : 400000; // auto starts at 400000, same as ELRS
  cfg.baud_rate = activeBaud;
  uart_param_config(UART_NUM_2, &cfg);
  uart_set_pin(UART_NUM_2, UART_PIN_NO_CHANGE, CRSF_PIN, UART_PIN_NO_CHANGE, UART_PIN_NO_CHANGE);
  uart_driver_install(UART_NUM_2, 2048, 0, 0, NULL, 0);
  uart_set_rx_timeout(UART_NUM_2, 1); // push a burst to the ring buffer after 1 idle symbol
  lineRx();

  // All bridge work on core 0 (like the working fixed project); core 1 stays free for loopTask/web.
  xTaskCreatePinnedToCore(txTask, "crsf_tx", 4096, NULL, 5, &txTaskH, 0);
  xTaskCreatePinnedToCore(rxTask, "crsf_rx", 4096, NULL, 10, NULL, 0);
  xTaskCreatePinnedToCore(netTask, "crsf_net", 4096, NULL, 6, NULL, 0);
  xTaskCreatePinnedToCore(statTask, "crsf_stat", 3072, NULL, 2, NULL, 0);
}
