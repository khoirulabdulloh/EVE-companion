// Local dashboard (port 80, basic auth) and MJPEG preview (port 81, token).
#pragma once

void web_start();
void web_restart_soon();  // restarts the board about 1 s later, after an answer went out
