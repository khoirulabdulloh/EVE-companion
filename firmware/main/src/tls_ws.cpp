#include "tls_ws.h"

#include <esp_heap_caps.h>
#include <esp_random.h>
#include <mbedtls/base64.h>

namespace {
constexpr size_t kMaxMessage = 1024 * 1024;  // far above any OpenAI event; protects PSRAM from a bad length
constexpr size_t kReadPerPoll = 32 * 1024;   // then return, so the main loop keeps running
}  // namespace

bool TlsWebSocket::reserve(uint8_t*& buf, size_t& cap, size_t need) {
  if (need <= cap) return true;
  size_t next = max<size_t>(need, cap ? cap * 2 : 16 * 1024);
  void* grown = heap_caps_realloc(buf, next, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
  if (!grown) grown = realloc(buf, next);
  if (!grown) return false;
  buf = static_cast<uint8_t*>(grown);
  cap = next;
  return true;
}

bool TlsWebSocket::connect(const char* host, const String& path, const String& extraHeaders, const char* caPem,
                           uint32_t timeoutMs) {
  close();
  error_ = "";
  client_.setCACert(caPem);
  client_.setTimeout(timeoutMs / 1000);
  if (!client_.connect(host, 443, timeoutMs)) {
    char buf[96];
    const int code = client_.lastError(buf, sizeof(buf));
    error_ = String("TLS connect failed (") + code + " " + buf + ")";
    return false;
  }
  uint8_t key[16];
  esp_fill_random(key, sizeof(key));
  unsigned char keyB64[32];
  size_t keyLen = 0;
  mbedtls_base64_encode(keyB64, sizeof(keyB64), &keyLen, key, sizeof(key));
  keyB64[keyLen] = 0;
  String req = "GET " + path + " HTTP/1.1\r\nHost: " + host +
               "\r\nUpgrade: websocket\r\nConnection: Upgrade\r\nSec-WebSocket-Version: 13\r\nSec-WebSocket-Key: " +
               reinterpret_cast<char*>(keyB64) + "\r\n" + extraHeaders + "\r\n";
  client_.write(reinterpret_cast<const uint8_t*>(req.c_str()), req.length());
  // Status line and headers, up to the empty line.
  String status;
  const uint32_t start = millis();
  bool first = true;
  for (;;) {
    if (millis() - start > timeoutMs) {
      error_ = "no handshake answer";
      close();
      return false;
    }
    if (!client_.available()) {
      if (!client_.connected()) break;
      delay(5);
      continue;
    }
    String line = client_.readStringUntil('\n');
    line.trim();
    if (first) {
      status = line;
      first = false;
    } else if (line.isEmpty()) {
      break;
    }
  }
  if (!status.startsWith("HTTP/1.1 101")) {
    // OpenAI answers a bad key or model with an HTTP error; keep the status line for the log.
    error_ = status.isEmpty() ? String("connection closed during handshake") : status;
    close();
    return false;
  }
  open_ = true;
  rxLen_ = 0;
  msgLen_ = 0;
  return true;
}

void TlsWebSocket::close() {
  if (open_) sendFrame(0x8, nullptr, 0);
  open_ = false;
  client_.stop();
  rxLen_ = 0;
  msgLen_ = 0;
}

bool TlsWebSocket::connected() { return open_ && client_.connected(); }

bool TlsWebSocket::sendText(const char* data, size_t len) {
  return sendFrame(0x1, reinterpret_cast<const uint8_t*>(data), len);
}

bool TlsWebSocket::sendFrame(uint8_t opcode, const uint8_t* data, size_t len) {
  if (!client_.connected()) return false;
  if (!reserve(tx_, txCap_, len + 14)) return false;
  size_t n = 0;
  tx_[n++] = 0x80 | opcode;  // FIN
  if (len < 126) {
    tx_[n++] = 0x80 | len;  // client frames are masked
  } else if (len < 65536) {
    tx_[n++] = 0x80 | 126;
    tx_[n++] = len >> 8;
    tx_[n++] = len & 0xFF;
  } else {
    tx_[n++] = 0x80 | 127;
    for (int i = 7; i >= 0; i--) tx_[n++] = (i < 4) ? (static_cast<uint64_t>(len) >> (8 * i)) & 0xFF : 0;
  }
  uint8_t mask[4];
  esp_fill_random(mask, sizeof(mask));
  memcpy(tx_ + n, mask, 4);
  n += 4;
  for (size_t i = 0; i < len; i++) tx_[n + i] = data[i] ^ mask[i & 3];
  n += len;
  return client_.write(tx_, n) == n;
}

const char* TlsWebSocket::poll(size_t& len) {
  len = 0;
  if (!open_) return nullptr;
  size_t budget = kReadPerPoll;
  int avail;
  while (budget > 0 && (avail = client_.available()) > 0) {
    const size_t want = min<size_t>(min<size_t>(avail, budget), 4096);
    if (!reserve(rx_, rxCap_, rxLen_ + want)) {
      error_ = "out of memory";
      close();
      return nullptr;
    }
    const int got = client_.read(rx_ + rxLen_, want);
    if (got <= 0) break;
    rxLen_ += got;
    budget -= got;
  }
  if (rxLen_ == 0 && !client_.connected()) {
    if (error_.isEmpty()) error_ = "connection closed";
    open_ = false;
    return nullptr;
  }
  // One complete frame at a time from the front of rx_.
  while (rxLen_ >= 2) {
    const uint8_t opcode = rx_[0] & 0x0F;
    const bool fin = rx_[0] & 0x80;
    const bool masked = rx_[1] & 0x80;
    uint64_t plen = rx_[1] & 0x7F;
    size_t hlen = 2;
    if (plen == 126) {
      if (rxLen_ < 4) return nullptr;
      plen = (rx_[2] << 8) | rx_[3];
      hlen = 4;
    } else if (plen == 127) {
      if (rxLen_ < 10) return nullptr;
      plen = 0;
      for (int i = 0; i < 8; i++) plen = (plen << 8) | rx_[2 + i];
      hlen = 10;
    }
    if (plen > kMaxMessage) {
      error_ = "message too large";
      close();
      return nullptr;
    }
    const size_t maskAt = hlen;
    if (masked) hlen += 4;
    if (rxLen_ < hlen + plen) return nullptr;  // wait for the rest
    uint8_t* payload = rx_ + hlen;
    if (masked) {
      for (size_t i = 0; i < plen; i++) payload[i] ^= rx_[maskAt + (i & 3)];
    }
    bool complete = false;
    if (opcode == 0x1 || opcode == 0x0) {  // text, or a continuation of it
      if (opcode == 0x1) msgLen_ = 0;
      if (!reserve(msg_, msgCap_, msgLen_ + plen + 1)) {
        error_ = "out of memory";
        close();
        return nullptr;
      }
      memcpy(msg_ + msgLen_, payload, plen);
      msgLen_ += plen;
      complete = fin;
    } else if (opcode == 0x9) {  // ping
      sendFrame(0xA, payload, plen);
    } else if (opcode == 0x8) {  // close
      error_ = "closed by the server";
      if (plen >= 2) error_ += String(" (") + ((payload[0] << 8) | payload[1]) + ")";
      open_ = false;
      client_.stop();
      rxLen_ = 0;
      return nullptr;
    }
    const size_t used = hlen + plen;
    memmove(rx_, rx_ + used, rxLen_ - used);
    rxLen_ -= used;
    if (complete) {
      msg_[msgLen_] = 0;
      len = msgLen_;
      msgLen_ = 0;  // the next frame starts a new message; this one stays readable until then
      return reinterpret_cast<const char*>(msg_);
    }
  }
  return nullptr;
}
