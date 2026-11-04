// Keeps the newest log lines in PSRAM so the dashboard can show them without a USB cable.
#pragma once

#include <string>

void logbuf_start();      // call first in app_main; serial logging continues as before
std::string logbuf_text();  // oldest to newest, the last 8 KB
