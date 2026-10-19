// USB webcam (UVC, 320x240 MJPEG) on the board's native USB-OTG port.
// Shows the same preview as the WiFi stream, so it only has frames while the
// preview is switched on.
#pragma once

void usb_cam_start();
