// Console bridge to the ESP32 (rev D DIY carrier): the C3's USB-C console <-> the ESP32's UART0
// (its console and ROM loader), plus the two recovery lines (ESP32 EN and GPIO0).
#pragma once

// UART1 115200 on TX GPIO5 (-> ESP32 GPIO3/U0RXD) and RX GPIO6 (<- ESP32 GPIO1/U0TXD);
// GPIO3 (-> ESP32 EN) and GPIO4 (-> ESP32 GPIO0) open-drain, released.
void esp_bridge_start(void);
