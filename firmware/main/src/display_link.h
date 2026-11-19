// Link to the display board (ESP32-WROOM + 2inch ST7789V LCD), see
// firmware/display/src/protocol.h for the commands.
//
// The C5 has only two hardware UARTs (UART0 = USB console, UART1 = Vision),
// so the link is transmit-only on one pin, generated with the RMT peripheral
// (the WS2812 ring uses the other RMT TX channel): 115200 baud 8N1 on
// PIN_DISPLAY_TX. The display needs no reply; it shows a red dot when Main's
// lines stop.
#pragma once
#include <stdint.h>

namespace display {

void begin();
bool ready();
// Called every loop: sends the face state when it changes, and all of it
// again every second (heartbeat; a display that restarts catches up).
// face: one of the expression names; talking: EVE's reply is playing.
void update(uint32_t now, const char *face, bool asleep, bool talking);
void text(const char *caption);        // TEXT:<caption>, "" clears
// Raw protocol line, without '\n' (#lcd). Pauses update() for 10 s so a test is not overwritten.
void sendLine(const char *line);
uint32_t linesSent();

}  // namespace display
