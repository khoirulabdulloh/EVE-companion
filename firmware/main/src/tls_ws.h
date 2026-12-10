// Minimal WebSocket client over TLS, for the direct OpenAI Realtime link (backend.cpp).
// The WebSockets library caps a message at 15 KB, and OpenAI audio messages can be larger, so this one
// keeps whole text messages of any size in PSRAM. Text frames only (plus ping/pong and close).
#pragma once

#include <Arduino.h>
#include <NetworkClientSecure.h>

class TlsWebSocket {
 public:
  // Opens wss://host:443/path. extraHeaders: complete header lines, each ending in "\r\n".
  // Blocks for the TLS and HTTP handshake (up to timeoutMs). False on failure; error() says why.
  bool connect(const char* host, const String& path, const String& extraHeaders, const char* caPem,
               uint32_t timeoutMs = 10000);
  void close();
  bool connected();
  bool sendText(const char* data, size_t len);
  // Reads what has arrived without blocking. Returns one complete text message (nul-terminated, valid until
  // the next poll) or nullptr when none is complete yet.
  const char* poll(size_t& len);
  const String& error() const { return error_; }

 private:
  bool sendFrame(uint8_t opcode, const uint8_t* data, size_t len);
  bool reserve(uint8_t*& buf, size_t& cap, size_t need);

  NetworkClientSecure client_;
  String error_;
  uint8_t* rx_ = nullptr;  // raw bytes received, not yet parsed
  size_t rxLen_ = 0, rxCap_ = 0;
  uint8_t* msg_ = nullptr;  // message being assembled from frames
  size_t msgLen_ = 0, msgCap_ = 0;
  uint8_t* tx_ = nullptr;  // masked frame being sent
  size_t txCap_ = 0;
  bool open_ = false;
};
