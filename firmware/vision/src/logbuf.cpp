#include "logbuf.h"

#include <cstdarg>
#include <cstdio>

#include "esp_heap_caps.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"

static const size_t LOGBUF_BYTES = 8 * 1024;

static char *s_buf;         // ring buffer in PSRAM
static size_t s_head;       // next write position
static bool s_wrapped;
static vprintf_like_t s_serial;  // the previous log output (UART)
static portMUX_TYPE s_mux = portMUX_INITIALIZER_UNLOCKED;

static int log_vprintf(const char *fmt, va_list args) {
  char line[160];  // longer lines are cut in the buffer, not on the serial port
  va_list copy;
  va_copy(copy, args);
  int n = vsnprintf(line, sizeof(line), fmt, copy);
  va_end(copy);
  if (n > 0) {
    if (n >= (int)sizeof(line)) n = sizeof(line) - 1;
    portENTER_CRITICAL(&s_mux);
    for (int i = 0; i < n; i++) {
      s_buf[s_head] = line[i];
      if (++s_head == LOGBUF_BYTES) {
        s_head = 0;
        s_wrapped = true;
      }
    }
    portEXIT_CRITICAL(&s_mux);
  }
  return s_serial(fmt, args);
}

void logbuf_start() {
  s_buf = (char *)heap_caps_malloc(LOGBUF_BYTES, MALLOC_CAP_SPIRAM);
  if (!s_buf) return;
  s_serial = esp_log_set_vprintf(log_vprintf);
}

std::string logbuf_text() {
  if (!s_buf) return "log buffer unavailable\n";
  std::string out;
  out.reserve(LOGBUF_BYTES);
  portENTER_CRITICAL(&s_mux);
  const size_t head = s_head;
  const bool wrapped = s_wrapped;
  portEXIT_CRITICAL(&s_mux);
  // Copied outside the lock: a line written meanwhile may appear cut, which is fine for a log view.
  if (wrapped) out.append(s_buf + head, LOGBUF_BYTES - head);
  out.append(s_buf, head);
  if (wrapped) {
    const size_t nl = out.find('\n');  // drop the partial first line
    if (nl != std::string::npos) out.erase(0, nl + 1);
  }
  return out;
}
